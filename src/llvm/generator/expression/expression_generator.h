#ifndef EXPRESSION_GENERATOR_H
#define EXPRESSION_GENERATOR_H
#include <llvm-c/Types.h>
#include <stdbool.h>

#include "../../../parser/parser.h"
#include "../../../lexer/lexer.h"

LLVMValueRef generateBinaryValues(const BinaryNode *node, LLVMValueRef left, LLVMValueRef right);
LLVMValueRef generateStore(const Node *target, const Node *value, TokenKind op);
bool isPureExpression(const Node *node);
LLVMValueRef generateBorrowedExpression(const Node *node, bool *owned);
LLVMValueRef generateExpression(const Node *node);
#endif
