#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <llvm-c/Types.h>
#include <llvm-c/Core.h>
#include <stdbool.h>

#include "../../../utils/cutils.h"
#include "internal/array_runtime.h"
#include "lotus.h"
#include "../../utils/llvm_extension.h"
#include "native_caller.h"
#include "objects.h"
#include "native_functions.h"
#include "expression_generator.h"
#include "../../llvm.h"
#include "../../types.h"
#include "../../../parser/parser.h"
#include "../../../parser/objects.h"

static LLVMNativeFunction *findNative(const char *name) {
    for (int i = 0; i < cg->nativeCount; i++) {
        if (strcmp(cg->natives[i].name, name) == 0) return &cg->natives[i];
    }

    exitWithError("Native function %s is unavailable; load a compatible runtime library", name);
}

static LLVMValueRef nativeCall(const char *name, LLVMValueRef *args, unsigned count) {
    LLVMNativeFunction *fn = findNative(name);
    return LLVMBuildCall2(cg->builder, fn->fnType, fn->llvmFunction, args, count, "");
}

LLVMValueRef callArrayCreate(LLVMValueRef size, Type *elementType) {
    LLVMValueRef args[] = {size, LLVMConstInt(cg->i32Type, toNativeType(elementType), 0)};
    LLVMValueRef array = nativeCall("_arrayCreate", args, 2);
    // The runtime returns exactly the requested length or terminates
    LLVMValueRef length = callArrayLength(array);
    LLVMValueRef matches = LLVMBuildICmp(cg->builder, LLVMIntEQ, length, size, "array.size");
    unsigned id = LLVMLookupIntrinsicID("llvm.assume", 11);
    LLVMValueRef assume = LLVMGetIntrinsicDeclaration(cg->module, id, NULL, 0);
    LLVMBuildCall2(cg->builder, LLVMGlobalGetValueType(assume), assume, &matches, 1, "");
    return array;
}

static LLVMValueRef byteOffset(LLVMValueRef value, size_t offset) {
    LLVMValueRef index = LLVMConstInt(cg->i64Type, offset, false);
    return LLVMBuildInBoundsGEP2(cg->builder, cg->i8Type, value, &index, 1, "address");
}

LLVMValueRef callArrayLength(LLVMValueRef array) {
    LLVMValueRef address = byteOffset(array, offsetof(LotusArray, length));
    LLVMValueRef length = LLVMBuildLoad2(cg->builder, cg->i32Type, address, "array.length");
    LLVMMetadataRef bounds[] = {LLVMValueAsMetadata(LLVMConstInt(cg->i32Type, 0, false)),
                                LLVMValueAsMetadata(LLVMConstInt(cg->i32Type, 2147483648ULL, false))};
    LLVMSetMetadata(length, LLVMGetMDKindIDInContext(cg->context, "range", 5),
                    LLVMMetadataAsValue(cg->context, LLVMMDNodeInContext2(cg->context, bounds, 2)));
    return length;
}

LLVMValueRef callArrayAt(LLVMValueRef array, LLVMValueRef index, Type *elementType) {
    LLVMValueRef length = callArrayLength(array);
    LLVMValueRef valid = LLVMBuildICmp(cg->builder, LLVMIntULT, index, length, "index.valid");
    LLVMBasicBlockRef failed = LLVMAppendBlock("index.failed");
    LLVMBasicBlockRef ready = LLVMAppendBlock("index.ready");
    LLVMBuildCondBr(cg->builder, valid, ready, failed);
    LLVMMoveBuilderToEnd(failed);
    LLVMValueRef args[] = {array, index};
    nativeCall("_arrayAt", args, 2);
    LLVMBuildUnreachable(cg->builder);
    LLVMMoveBuilderToEnd(ready);
    LLVMValueRef data = byteOffset(array, offsetof(LotusArray, data));
    LLVMValueRef wideIndex = LLVMBuildZExt(cg->builder, index, cg->i64Type, "index");
    return LLVMBuildInBoundsGEP2(cg->builder, convertType(elementType), data, &wideIndex, 1, "array.address");
}

static LLVMValueRef memoryRetain[2];
static LLVMValueRef memoryRelease[2];
static LLVMTypeRef memoryFunctionType;

void prepareMemoryCodegen() {
    LLVMTypeRef pointer = LLVMPointerType(cg->i8Type, 0);
    memoryFunctionType = LLVMFunctionType(cg->voidType, &pointer, 1, false);
    for (int string = 0; string < 2; string++) {
        for (int release = 0; release < 2; release++) {
            const char *name = string ? (release ? "$string.release" : "$string.retain")
                                      : (release ? "$array.release" : "$array.retain");
            LLVMValueRef fn = LLVMAddFunction(cg->module, name, memoryFunctionType);
            LLVMSetLinkage(fn, LLVMInternalLinkage);
            unsigned kind = LLVMGetEnumAttributeKindForName("alwaysinline", 12);
            LLVMAddAttributeAtIndex(fn, LLVMAttributeFunctionIndex, LLVMCreateEnumAttribute(cg->context, kind, 0));
            (release ? memoryRelease : memoryRetain)[string] = fn;
            LLVMBasicBlockRef entry = LLVMAppendBasicBlockInContext(cg->context, fn, "entry");
            LLVMBasicBlockRef update = LLVMAppendBasicBlockInContext(cg->context, fn, "update");
            LLVMBasicBlockRef done = LLVMAppendBasicBlockInContext(cg->context, fn, "done");
            LLVMPositionBuilderAtEnd(cg->builder, entry);
            LLVMValueRef value = LLVMGetParam(fn, 0);
            LLVMValueRef address = byteOffset(value, string ? offsetof(LotusString, references) : 0);
            LLVMValueRef count = LLVMBuildLoad2(cg->builder, cg->i64Type, address, "references");
            LLVMValueRef one = LLVMConstInt(cg->i64Type, 1, false);
            if (string) {
                LLVMBasicBlockRef live = LLVMAppendBasicBlockInContext(cg->context, fn, "live");
                LLVMBuildCondBr(cg->builder, LLVMBuildIsNull(cg->builder, count, "static.string"), done, live);
                LLVMPositionBuilderAtEnd(cg->builder, live);
            }
            if (release) {
                LLVMBasicBlockRef destroy = LLVMAppendBasicBlockInContext(cg->context, fn, "destroy");
                LLVMBuildCondBr(cg->builder, LLVMBuildICmp(cg->builder, LLVMIntEQ, count, one, "last"), destroy,
                                update);
                LLVMPositionBuilderAtEnd(cg->builder, destroy);
                const char *destroyName = string ? "_stringRelease" : "_arrayRelease";
                LLVMValueRef destructor = LLVMGetNamedFunction(cg->module, destroyName);
                if (!destructor) destructor = LLVMAddFunction(cg->module, destroyName, memoryFunctionType);
                LLVMBuildCall2(cg->builder, memoryFunctionType, destructor, &value, 1, "");
                LLVMBuildBr(cg->builder, done);
            } else LLVMBuildBr(cg->builder, update);
            LLVMPositionBuilderAtEnd(cg->builder, update);
            LLVMValueRef next = release ? LLVMBuildSub(cg->builder, count, one, "remaining")
                                        : LLVMBuildAdd(cg->builder, count, one, "retained");
            LLVMBuildStore(cg->builder, next, address);
            LLVMBuildBr(cg->builder, done);
            LLVMPositionBuilderAtEnd(cg->builder, done);
            LLVMBuildRetVoid(cg->builder);
        }
    }
}

LLVMValueRef callStringEquals(LLVMValueRef left, LLVMValueRef right) {
    LLVMValueRef args[] = {left, right};
    return nativeCall("_stringEquals", args, 2);
}

LLVMValueRef callStringConcat(LLVMValueRef left, LLVMValueRef right) {
    LLVMValueRef args[] = {left, right};
    return nativeCall("_concatOwned", args, 2);
}

void retainIfNeeded(Type *type, LLVMValueRef value) {
    if (isClassType(type)) retainObject(type, value);
    else if (isMemoryType(type))
        LLVMBuildCall2(cg->builder, memoryFunctionType, memoryRetain[type == stringType], &value, 1, "");
}

void releaseIfNeeded(Type *type, LLVMValueRef value) {
    if (isClassType(type)) releaseObject(type, value);
    else if (isMemoryType(type)) {
        findNative(type == stringType ? "_stringRelease" : "_arrayRelease");
        LLVMBuildCall2(cg->builder, memoryFunctionType, memoryRelease[type == stringType], &value, 1, "");
    }
}

static LLVMValueRef buildLotusValue(Type *type, LLVMValueRef value) {
    LLVMTypeRef valueType = lotusValueLLVMType();
    LLVMValueRef result = LLVMGetUndef(valueType);

    result = LLVMBuildInsertValue(cg->builder, result, LLVMConstInt(cg->i32Type, toNativeType(type), 0), 0, "");

    LLVMValueRef payload = NULL;

    switch (type->kind) {
        case TYPE_I32: payload = LLVMBuildSExt(cg->builder, value, cg->i64Type, ""); break;

        case TYPE_I64: payload = value; break;

        case TYPE_BOOL: payload = LLVMBuildZExt(cg->builder, value, cg->i64Type, ""); break;

        case TYPE_STRING: payload = LLVMBuildPtrToInt(cg->builder, value, cg->i64Type, ""); break;

        case TYPE_F32:
            payload = LLVMBuildFPExt(cg->builder, value, cg->f64Type, "");

            payload = LLVMBuildBitCast(cg->builder, payload, cg->i64Type, "");
            break;

        case TYPE_F64: payload = LLVMBuildBitCast(cg->builder, value, cg->i64Type, ""); break;

        default: payload = LLVMConstInt(cg->i64Type, 0, 0);
    }

    result = LLVMBuildInsertValue(cg->builder, result, payload, 1, "");

    LLVMValueRef storage = createEntryAlloca(valueType, "boxed.argument");
    LLVMBuildStore(cg->builder, result, storage);
    return storage;
}

LLVMValueRef generateNativeCall(const CallNode *node) {
    LLVMNativeFunction *native = findNative(node->callee->name);
    LLVMValueRef *values = node->argumentCount ? mallocSafe(node->argumentCount * sizeof(LLVMValueRef)) : NULL;
    LLVMValueRef *args = mallocSafe((node->argumentCount + 1) * sizeof(LLVMValueRef));
    unsigned count = 0;

    // Variadic native functions receive the argument count before their values
    if (native->variadicType) args[count++] = LLVMConstInt(cg->i32Type, node->argumentCount, 0);
    for (int i = 0; i < node->argumentCount; i++) {
        const Node *arg = node->arguments[i];
        bool variadic = i >= native->fixedCount;
        Type *expected = variadic ? native->variadicType : native->args[i];
        values[i] = generateExpression(arg);
        LLVMValueRef value = values[i];
        if (expected == anyType) value = buildLotusValue(arg->dataType, value);
        else if (variadic && expected == floatType)
            value = LLVMBuildFPExt(cg->builder, value, cg->f64Type, "vararg.float");
        else if (variadic && expected == boolType)
            value = LLVMBuildZExt(cg->builder, value, cg->i32Type, "vararg.bool");
        args[count++] = value;
    }

    LLVMValueRef result = LLVMBuildCall2(cg->builder, native->fnType, native->llvmFunction, args, count, "");
    for (int i = 0; i < node->argumentCount; i++) releaseIfNeeded(node->arguments[i]->dataType, values[i]);
    free(values);
    free(args);
    return result;
}
