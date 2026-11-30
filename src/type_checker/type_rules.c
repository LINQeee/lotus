#include "type_rules.h"

#include <stddef.h>

#include "../lexer/lexer.h"
#include "../llvm/types.h"

bool isAssignable(Type *target, Type *source) {
    return typesEqual(target, source) || target == anyType;
}

bool isValidCast(Type *target, Type *source) {
    if (!isNumericType(target) || !isNumericType(source)) return false;
    if (typesEqual(target, source)) return true;
    switch (source->kind) {
        case TYPE_I32: return target == longType || target == floatType || target == doubleType;
        case TYPE_I64: return target == floatType || target == doubleType;
        case TYPE_F32: return target == doubleType;
        default: return false;
    }
}

Type *binaryResultType(TokenKind operator, Type *left, Type *right) {
    if (!typesEqual(left, right)) return NULL;
    switch (operator) {
        case TOKEN_PLUS: return isNumericType(left) || left == stringType ? left : NULL;
        case TOKEN_MINUS:
        case TOKEN_STAR:
        case TOKEN_SLASH: return isNumericType(left) ? left : NULL;
        case TOKEN_DOUBLE_STAR: return left == floatType || left == doubleType ? left : NULL;
        case TOKEN_PERCENT: return isIntegerType(left) ? left : NULL;
        case TOKEN_GT:
        case TOKEN_LT:
        case TOKEN_GE:
        case TOKEN_LE: return isNumericType(left) ? boolType : NULL;
        case TOKEN_EQ:
        case TOKEN_NEQ: return isNumericType(left) || left == boolType || left == stringType ? boolType : NULL;
        case TOKEN_AND:
        case TOKEN_OR: return left == boolType ? boolType : NULL;
        default: return NULL;
    }
}
