#ifndef FUNCTIONS_H
#define FUNCTIONS_H
#include <llvm-c/Types.h>

#include "../../types.h"
#include "../../../parser/parser.h"

typedef struct {
    const FunctionNode *declaration;
    int argc;
    Type **args;
    Type *returnType;
    LLVMTypeRef fnType;
    LLVMValueRef llvmFunction;
} LLVMUserFunction;

void collectFunctions(const Node *node);

LLVMValueRef generateCall(const CallNode *node);

LLVMUserFunction *findFunction(const FunctionNode *declaration);

void generateFunction(const FunctionNode *node);
#endif
