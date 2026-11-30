#include <stdlib.h>
#include <llvm-c/Core.h>
#include <llvm-c/Types.h>

#include "../../../utils/cutils.h"
#include "native_caller.h"
#include "functions.h"
#include "../../../parser/parser.h"
#include "../../llvm.h"
#include "native_functions.h"
#include "../../utils/llvm_extension.h"
#include "../generator.h"
#include "expression_generator.h"
#include "../../var_manager.h"
#include "../../types.h"
#include "source_location.h"

void declareUserFunctions(const ProgramNode *program) {
    for (size_t i = 0; i < program->count; i++) {
        const Node *statement = program->statements[i];
        if (statement->type != NODE_FUNCTION) continue;
        const FunctionNode *fn = (const FunctionNode *)statement;

        if (cg->functionCount == cg->functionsCapacity) {
            cg->functionsCapacity = cg->functionsCapacity ? cg->functionsCapacity * 2 : 16;
            cg->functions = reallocSafe(cg->functions, cg->functionsCapacity * sizeof(LLVMUserFunction));
        }
        LLVMUserFunction *function = &cg->functions[cg->functionCount++];
        function->declaration = fn;
        LLVMTypeRef *params = fn->paramCount ? mallocSafe(fn->paramCount * sizeof(LLVMTypeRef)) : NULL;
        for (int j = 0; j < fn->paramCount; j++) params[j] = convertType(fn->params[j]->base.dataType);
        function->fnType = LLVMFunctionType(convertType(fn->base.dataType), params, fn->paramCount, 0);
        free(params);

        char *symbol = llvmSymbolName(fn->base.location.source, "fn", fn->name);
        function->llvmFunction = LLVMAddFunction(cg->module, symbol, function->fnType);
        LLVMSetLinkage(function->llvmFunction, LLVMInternalLinkage);
        free(symbol);
    }
}

LLVMUserFunction *findFunction(const FunctionNode *declaration) {
    for (int i = 0; i < cg->functionCount; i++) {
        if (cg->functions[i].declaration == declaration) return &cg->functions[i];
    }

    return NULL;
}

void generateFunction(const FunctionNode *node) {
    LLVMUserFunction *fn = findFunction(node);

    LLVMBasicBlockRef prevCurBlock = cg->currentBlock;
    LLVMValueRef prevFunc = cg->currentFn;
    SourceFile *previousSource = cg->source;
    cg->source = node->base.location.source;
    const Node *previousBody = cg->functionBody;
    cg->functionBody = node->body;
    int previousVarsCount = cg->varsCount;
    int previousFunctionVarsStart = cg->functionVarsStart;
    cg->functionVarsStart = previousVarsCount;

    cg->currentFn = fn->llvmFunction;

    LLVMBasicBlockRef entry = LLVMAppendBlock("entry");

    LLVMMoveBuilderToEnd(entry);

    for (int i = 0; i < node->paramCount; i++) {
        LLVMValueRef arg = LLVMGetParam(fn->llvmFunction, i);
        LLVMVariable *var =
            createVar(node->params[i]->name,
                      createEntryAlloca(convertType(node->params[i]->base.dataType), node->params[i]->name),
                      node->params[i]->base.dataType);

        retainIfNeeded(var->type, arg);
        LLVMBuildStore(cg->builder, arg, var->storage);
    }

    generateNode(node->body);

    if (!LLVMGetBasicBlockTerminator(cg->currentBlock)) {
        if (node->base.dataType == voidType) {
            releaseVariables(previousVarsCount);
            LLVMBuildRetVoid(cg->builder);
        } else {
            // Type checking proved that a value-returning function can't reach this block.
            LLVMBuildUnreachable(cg->builder);
        }
    }

    cg->varsCount = previousVarsCount;
    cg->functionVarsStart = previousFunctionVarsStart;
    cg->currentFn = prevFunc;
    cg->source = previousSource;
    cg->functionBody = previousBody;
    LLVMMoveBuilderToEnd(prevCurBlock);
}

LLVMValueRef generateCall(const CallNode *node) {
    if (!node->function) return generateNativeCall(node);
    LLVMUserFunction *fn = findFunction(node->function);

    LLVMValueRef *args = node->argumentCount ? mallocSafe(node->argumentCount * sizeof(LLVMValueRef)) : NULL;

    for (int i = 0; i < node->argumentCount; i++) {
        args[i] = generateExpression(node->arguments[i]);
    }
    LLVMValueRef result = LLVMBuildCall2(cg->builder, fn->fnType, fn->llvmFunction, args, node->argumentCount,
                                         node->base.dataType == voidType ? "" : "calltmp");
    for (int i = 0; i < node->argumentCount; i++) {
        releaseIfNeeded(node->arguments[i]->dataType, args[i]);
    }
    free(args);
    return result;
}
