#include <stdio.h>
#include <stdlib.h>
#include <llvm-c/Analysis.h>
#include <llvm-c/Core.h>
#include <llvm-c/TargetMachine.h>
#include <llvm-c/Transforms/PassBuilder.h>
#include <string.h>
#include <llvm-c/Error.h>
#include <llvm-c/Target.h>
#include <llvm-c/Types.h>
#include <stdbool.h>

#include "../generator/expression/objects.h"
#include "../generator/expression/native_caller.h"
#include "../llvm.h"
#include "../var_manager.h"
#include "../generator/generator.h"
#include "llvm_extension.h"
#include "../generator/expression/functions.h"
#include "../../parser/parser.h"
#include "../../source.h"
#include "../../utils/cutils.h"

void LLVMMoveBuilderToEnd(const LLVMBasicBlockRef block) {
    LLVMPositionBuilderAtEnd(cg->builder, block);
    cg->currentBlock = block;
    const char *blockName = LLVMGetBasicBlockName(block);
    if (strstr(blockName, "while.body") == NULL && strstr(blockName, "while.cond") == NULL)
        cg->currentAllocaBlock = block;
}

LLVMBasicBlockRef LLVMAppendBlock(const char *name) {
    return LLVMAppendBasicBlockInContext(cg->context, cg->currentFn, name);
}

LLVMValueRef createEntryAlloca(LLVMTypeRef type, const char *name) {
    LLVMBasicBlockRef entry = LLVMGetEntryBasicBlock(cg->currentFn);
    LLVMValueRef first = LLVMGetFirstInstruction(entry);
    if (first) LLVMPositionBuilderBefore(cg->allocaBuilder, first);
    else LLVMPositionBuilderAtEnd(cg->allocaBuilder, entry);
    return LLVMBuildAlloca(cg->allocaBuilder, type, name);
}

char *llvmSymbolName(const SourceFile *source, const char *kind, const char *name) {
    size_t length = snprintf(NULL, 0, "$lotus.%zu.%s.%s", source->moduleId, kind, name) + 1;
    char *symbol = mallocSafe(length);
    snprintf(symbol, length, "$lotus.%zu.%s.%s", source->moduleId, kind, name);
    return symbol;
}

static void orderModules(SourceFile *file, bool *visited, SourceFile **order, size_t *count) {
    if (visited[file->moduleId]) return;
    visited[file->moduleId] = true;
    for (size_t i = 0; i < file->importCount; i++) orderModules(file->imports[i]->module, visited, order, count);
    order[(*count)++] = file;
}

void createMainFunctionAndGenerateCode(const CompilationContext *compilation) {
    bool *visited = mallocSafe(compilation->count * sizeof(bool));
    memset(visited, 0, compilation->count * sizeof(bool));
    SourceFile **order = mallocSafe(compilation->count * sizeof(SourceFile *));
    size_t count = 0;
    orderModules(compilation->files[0], visited, order, &count);
    free(visited);

    prepareMemoryCodegen();
    prepareObjectCodegen(compilation);
    for (size_t i = 0; i < count; i++) collectFunctions((Node *)order[i]->program);

    LLVMTypeRef returnType = LLVMInt32TypeInContext(cg->context);
    LLVMTypeRef functionType = LLVMFunctionType(returnType, NULL, 0, 0);
    LLVMValueRef mainFunction = LLVMAddFunction(cg->module, "main", functionType);
    cg->currentFn = mainFunction;
    cg->mainFunction = mainFunction;
    LLVMBasicBlockRef entry = LLVMAppendBlock("entry");
    LLVMMoveBuilderToEnd(entry);

    // Reserve all global storage before generating calls or function bodies
    for (size_t i = 0; i < count; i++) {
        cg->source = order[i];
        ProgramNode *program = order[i]->program;
        for (size_t j = 0; j < program->count; j++)
            if (program->statements[j]->type == NODE_DECLARATION)
                createGlobal((DeclarationNode *)program->statements[j]);
    }
    for (size_t i = 0; i < count; i++) {
        cg->source = order[i];
        ProgramNode *program = order[i]->program;
        for (size_t j = 0; j < program->count; j++) {
            if (LLVMGetBasicBlockTerminator(cg->currentBlock)) break;
            if (program->statements[j]->type != NODE_FUNCTION) generateNode(program->statements[j]);
        }
    }
    for (size_t i = 0; i < count; i++) {
        ProgramNode *program = order[i]->program;
        for (size_t j = 0; j < program->count; j++)
            if (program->statements[j]->type == NODE_FUNCTION) generateFunction((FunctionNode *)program->statements[j]);
    }
    free(order);

    if (!LLVMGetBasicBlockTerminator(cg->currentBlock)) {
        releaseVariables(0);
        LLVMBuildRet(cg->builder, LLVMConstInt(LLVMInt32TypeInContext(cg->context), 0, 0));
    }
}

void verifyCode() {
    char *error = NULL;
    if (LLVMVerifyModule(cg->module, LLVMReturnStatusAction, &error)) {
        fprintf(stderr, "%s\n", error);
        LLVMDisposeMessage(error);
        exit(EXIT_FAILURE);
    }
    LLVMDisposeMessage(error);
}

LLVMTargetMachineRef getTargetMachine() {
    char *triple = LLVMGetDefaultTargetTriple();
    LLVMTargetRef target;
    char *error = NULL;

    if (LLVMGetTargetFromTriple(triple, &target, &error)) {
        fprintf(stderr, "Target error: %s\n", error);
        LLVMDisposeMessage(error);
        LLVMDisposeMessage(triple);
        return NULL;
    }

    LLVMTargetMachineRef targetMachine =
        LLVMCreateTargetMachine(target, triple, "", "", LLVMCodeGenLevelAggressive, LLVMRelocPIC, LLVMCodeModelDefault);

    LLVMTargetDataRef dataLayout = LLVMCreateTargetDataLayout(targetMachine);
    LLVMSetModuleDataLayout(cg->module, dataLayout);
    LLVMSetTarget(cg->module, triple);

    LLVMDisposeTargetData(dataLayout);
    LLVMDisposeMessage(triple);

    if (!targetMachine) {
        fprintf(stderr, "Failed to create TargetMachine\n");
        return NULL;
    }
    return targetMachine;
}

void optimizeCode() {
    LLVMTargetMachineRef targetMachine = getTargetMachine();

    LLVMPassBuilderOptionsRef options = LLVMCreatePassBuilderOptions();
    LLVMPassBuilderOptionsSetLoopVectorization(options, 1);
    LLVMPassBuilderOptionsSetSLPVectorization(options, 1);

    LLVMErrorRef error = LLVMRunPasses(cg->module, "default<O3>", targetMachine, options);
    if (error) {
        char *msg = LLVMGetErrorMessage(error);
        fprintf(stderr, "Pipeline Error: %s\n", msg);
        LLVMDisposeErrorMessage(msg);
    }

    LLVMDisposePassBuilderOptions(options);
    LLVMDisposeTargetMachine(targetMachine);
}
