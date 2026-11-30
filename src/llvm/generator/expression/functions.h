#ifndef FUNCTIONS_H
#define FUNCTIONS_H
#include <llvm-c/Types.h>

#include "../../../parser/parser.h"

typedef struct {
    const FunctionNode *declaration;
    LLVMTypeRef fnType;
    LLVMValueRef llvmFunction;
} LLVMUserFunction;

void declareUserFunctions(const ProgramNode *program);

LLVMValueRef generateCall(const CallNode *node);

LLVMUserFunction *findFunction(const FunctionNode *declaration);

void generateFunction(const FunctionNode *node);
#endif
