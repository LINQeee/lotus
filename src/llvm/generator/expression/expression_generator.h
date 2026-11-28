#ifndef EXPRESSION_GENERATOR_H
#define EXPRESSION_GENERATOR_H
#include "../../../parser/parser.h"
#include <llvm-c/Types.h>
#include <stdbool.h>

LLVMValueRef generateBinaryValues(const BinaryNode *node, LLVMValueRef left, LLVMValueRef right);
bool isPureExpression(const Node *node);
LLVMValueRef generateBorrowedExpression(const Node *node, bool *owned);
LLVMValueRef generateExpression(const Node *node);
#endif
