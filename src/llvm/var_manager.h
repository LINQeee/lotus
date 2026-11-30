#ifndef VAR_MANAGER_H
#define VAR_MANAGER_H
#include <llvm-c/Types.h>

#include "./types.h"
#include "../parser/parser.h"
#include "source_location.h"

typedef struct {
    const char *name;
    LLVMValueRef storage;
    Type *type;
    LLVMValueRef relatedFn;
    SourceFile *source;
    const DeclarationNode *declaration;
} LLVMVariable;

LLVMVariable *createVar(const char *name, LLVMValueRef storage, Type *type);

void createGlobal(const DeclarationNode *node);
LLVMValueRef getGlobalStorage(const DeclarationNode *node);
LLVMVariable *getVar(const char *name);
void releaseVariables(int start);
#endif
