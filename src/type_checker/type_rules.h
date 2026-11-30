#ifndef TYPE_RULES_H
#define TYPE_RULES_H

#include <stdbool.h>

#include "../lexer/lexer.h"
#include "../llvm/types.h"

bool isAssignable(Type *target, Type *source);

Type *binaryResultType(TokenKind operator, Type * left, Type *right);

bool isValidCast(Type *target, Type *source);
#endif
