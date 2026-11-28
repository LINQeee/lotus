#include <stddef.h>
#include <llvm-c/Types.h>
#include <llvm-c/Core.h>
#include <stdbool.h>

#include "native_caller.h"
#include "../../types.h"
#include "../../../parser/parser.h"
#include "arrays.h"
#include "expression_generator.h"
#include "native_functions.h"
#include "../../llvm.h"

LLVMValueRef generateArray(const ArrayNode *node) {
    Type *elementType = fromArrayType(node->base.dataType);
    LLVMValueRef size = node->size ? generateExpression(node->size) : LLVMConstInt(cg->i32Type, node->itemsCount, 0);
    LLVMValueRef array = callArrayCreate(size, elementType);
    for (size_t i = 0; i < node->itemsCount; i++) {
        LLVMValueRef value = generateExpression(node->items[i]);
        LLVMValueRef address = callArrayAt(array, LLVMConstInt(cg->i32Type, i, 0), elementType);
        LLVMBuildStore(cg->builder, value, address);
    }
    return array;
}

LLVMValueRef generateIndex(const IndexNode *node) {
    bool owned = true;
    bool borrow = isPureExpression(node->index) && (!node->value || isPureExpression(node->value));
    LLVMValueRef array = borrow ? generateBorrowedExpression(node->array, &owned) : generateExpression(node->array);
    LLVMValueRef index = generateExpression(node->index);
    Type *elementType = node->base.dataType;
    LLVMValueRef address = callArrayAt(array, index, elementType);
    LLVMTypeRef llvmElementType = convertType(elementType);
    LLVMValueRef value;
    if (node->value) {
        value = generateExpression(node->value);
        if (isMemoryType(elementType)) {
            LLVMValueRef old = LLVMBuildLoad2(cg->builder, llvmElementType, address, "array.old");
            releaseIfNeeded(elementType, old);
        }
        retainIfNeeded(elementType, value);
        LLVMBuildStore(cg->builder, value, address);
    } else {
        value = LLVMBuildLoad2(cg->builder, llvmElementType, address, "array.item");
        retainIfNeeded(elementType, value);
    }
    if (owned) releaseIfNeeded(node->array->dataType, array);
    return value;
}

LLVMValueRef generateLength(const LengthNode *node) {
    bool owned;
    LLVMValueRef array = generateBorrowedExpression(node->array, &owned);
    LLVMValueRef length = callArrayLength(array);
    if (owned) releaseIfNeeded(node->array->dataType, array);
    return length;
}
