#include <string.h>
#include <llvm-c/Core.h>
#include <llvm-c/Types.h>

#include "../utils/cutils.h"
#include "var_manager.h"
#include "llvm.h"
#include "generator/expression/native_caller.h"
#include "generator/expression/native_functions.h"
#include "types.h"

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
    return var;
}

LLVMVariable *getVar(const char *name) {
    LLVMVariable *globalFoundVar = NULL;
    for (int i = cg->varsCount - 1; i >= 0; i--) {
        if (strcmp(cg->vars[i].name, name) == 0) {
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
