#include <stdbool.h>

#include "types.h"
#include "../utils/cutils.h"
#include "../parser/parser.h"

static Type intTypeValue = {.kind = TYPE_I32};
Type *intType = &intTypeValue;
static Type longTypeValue = {.kind = TYPE_I64};
Type *longType = &longTypeValue;
static Type floatTypeValue = {.kind = TYPE_F32};
Type *floatType = &floatTypeValue;
static Type doubleTypeValue = {.kind = TYPE_F64};
Type *doubleType = &doubleTypeValue;
static Type boolTypeValue = {.kind = TYPE_BOOL};
Type *boolType = &boolTypeValue;
static Type stringTypeValue = {.kind = TYPE_STRING};
Type *stringType = &stringTypeValue;
static Type voidTypeValue = {.kind = TYPE_VOID};
Type *voidType = &voidTypeValue;
static Type anyTypeValue = {.kind = TYPE_ANY};
Type *anyType = &anyTypeValue;
static Type functionTypeValue = {.kind = TYPE_FUNCTION};
Type *functionType = &functionTypeValue;
static Type unknownTypeValue = {.kind = TYPE_UNKNOWN};
Type *unknownType = &unknownTypeValue;
static Type anyArrayTypeValue = {.kind = TYPE_ANY_ARRAY};
Type *anyArrayType = &anyArrayTypeValue;

static Type arrays[] = {
    {.kind = TYPE_ARRAY, .elementType = &intTypeValue},   {.kind = TYPE_ARRAY, .elementType = &longTypeValue},
    {.kind = TYPE_ARRAY, .elementType = &floatTypeValue}, {.kind = TYPE_ARRAY, .elementType = &doubleTypeValue},
    {.kind = TYPE_ARRAY, .elementType = &boolTypeValue},  {.kind = TYPE_ARRAY, .elementType = &stringTypeValue},
};

bool typesEqual(Type *left, Type *right) {
    if (left == right) return true;
    if (left->kind != right->kind) return false;
    if (left->kind == TYPE_ARRAY) return typesEqual(left->elementType, right->elementType);
    if (left->kind == TYPE_CLASS) return left->classNode == right->classNode;
    return true;
}
const char *typeName(Type *type) {
    if (type->kind == TYPE_CLASS) return type->classNode->name;
    if (type->kind == TYPE_ARRAY) {
        switch (type->elementType->kind) {
            case TYPE_I32: return "int[]";
            case TYPE_I64: return "long[]";
            case TYPE_F32: return "float[]";
            case TYPE_F64: return "double[]";
            case TYPE_BOOL: return "bool[]";
            case TYPE_STRING: return "string[]";
            default: return "array";
        }
    }
    switch (type->kind) {
        case TYPE_I32: return "int";
        case TYPE_I64: return "long";
        case TYPE_F32: return "float";
        case TYPE_F64: return "double";
        case TYPE_BOOL: return "bool";
        case TYPE_STRING: return "string";
        case TYPE_VOID: return "void";
        case TYPE_ANY: return "any";
        case TYPE_FUNCTION: return "function";
        case TYPE_UNKNOWN: return "unknown";
        default: return "array";
    }
}
bool isNumericType(Type *type) {
    return type->kind == TYPE_I32 || type->kind == TYPE_I64 || type->kind == TYPE_F32 || type->kind == TYPE_F64;
}
bool isIntegerType(Type *type) {
    return type->kind == TYPE_I32 || type->kind == TYPE_I64;
}
bool isBooleanType(Type *type) {
    return type->kind == TYPE_BOOL;
}
bool isArrayType(Type *type) {
    return type->kind == TYPE_ARRAY;
}
bool isMemoryType(Type *type) {
    return type->kind == TYPE_STRING || type->kind == TYPE_ARRAY || type->kind == TYPE_ANY_ARRAY ||
           type->kind == TYPE_CLASS;
}
NumericKind getNumericKind(Type *type) {
    if (isIntegerType(type)) return NUMERIC_INTEGER;
    if (type->kind == TYPE_F32 || type->kind == TYPE_F64) return NUMERIC_FLOAT;
    exitWithError("Expected numeric type, got %s", typeName(type));
}
Type *fromArrayType(Type *type) {
    return type->elementType;
}
Type *toArrayType(Type *type) {
    for (unsigned i = 0; i < sizeof(arrays) / sizeof(arrays[0]); i++)
        if (typesEqual(arrays[i].elementType, type)) return &arrays[i];
    exitWithError("Expected array element type, got %s", typeName(type));
}
