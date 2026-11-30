#include <string.h>
#include <stdlib.h>
#include <llvm-c/Core.h>
#include <llvm-c/Types.h>

#include "utils/llvm_extension.h"
#include "../utils/cutils.h"
#include "var_manager.h"
#include "llvm.h"
#include "generator/expression/native_caller.h"
#include "generator/expression/native_functions.h"
#include "types.h"
#include "parser/parser.h"

LLVMVariable *createVar(const char *name, const LLVMValueRef storage, Type *type) {
    if (cg->varsCount == cg->varsCapacity) {
        cg->varsCapacity = cg->varsCapacity ? cg->varsCapacity * 2 : 16;
        cg->vars = reallocSafe(cg->vars, cg->varsCapacity * sizeof(LLVMVariable));
    }
    LLVMVariable *var = &cg->vars[cg->varsCount++];
    var->name = name;
    var->storage = storage;
    var->type = type;
    var->relatedFn = cg->currentFn;
    var->source = cg->source;
    var->declaration = NULL;
    return var;
}

void createGlobal(const DeclarationNode *node) {
    LLVMTypeRef type = convertType(node->base.dataType);
    char *symbol = llvmSymbolName(node->base.location.source, "global", node->target->name);
    LLVMValueRef storage = LLVMAddGlobal(cg->module, type, symbol);
    free(symbol);
    LLVMSetLinkage(storage, LLVMInternalLinkage);
    LLVMSetInitializer(storage, LLVMConstNull(type));
    createVar(node->target->name, storage, node->base.dataType)->declaration = node;
}

LLVMValueRef getGlobalStorage(const DeclarationNode *node) {
    for (int i = 0; i < cg->varsCount; i++)
        if (cg->vars[i].declaration == node) return cg->vars[i].storage;
    return NULL;
}

LLVMVariable *getVar(const char *name) {
    LLVMVariable *globalFoundVar = NULL;
    for (int i = cg->varsCount - 1; i >= 0; i--) {
        if (cg->vars[i].source == cg->source && strcmp(cg->vars[i].name, name) == 0) {
            if (cg->vars[i].relatedFn == cg->currentFn) return &cg->vars[i];
            if (!globalFoundVar && cg->vars[i].relatedFn == cg->mainFunction) globalFoundVar = &cg->vars[i];
        }
    }
    return globalFoundVar;
}

void releaseVariables(int start) {
    for (int i = cg->varsCount - 1; i >= start; i--) {
        LLVMVariable *var = &cg->vars[i];
        if (!isMemoryType(var->type)) continue;
        LLVMValueRef value = LLVMBuildLoad2(cg->builder, convertType(var->type), var->storage, "ref.cleanup");
        releaseIfNeeded(var->type, value);
    }
}
