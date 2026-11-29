#include <llvm-c/Core.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <llvm-c/Types.h>

#include "../../../source.h"
#include "../../../parser/parser_utils.h"
#include "../../utils/llvm_extension.h"
#include "native_caller.h"
#include "../expression/expression_generator.h"
#include "../../../utils/cutils.h"
#include "../../llvm.h"
#include "native_functions.h"
#include "../../../lexer/lexer.h"
#include "../../types.h"
#include "../../var_manager.h"
#include "../../../parser/parser.h"
#include "functions.h"
#include "arrays.h"
#include "objects.h"
#include "source_location.h"

static LLVMValueRef generateNumber(const NumberNode *node) {
    switch (node->base.dataType->kind) {
        case TYPE_I32: return LLVMConstInt(cg->i32Type, node->i32, 0);
        case TYPE_I64: return LLVMConstInt(cg->i64Type, node->i64, 0);
        case TYPE_F32: return LLVMConstReal(cg->f32Type, node->f32);
        case TYPE_F64: return LLVMConstReal(cg->f64Type, node->f64);
        default: exitWithError("Unknown number datatype %s", typeName(node->base.dataType));
    }
}

static LLVMValueRef generateString(const StringNode *node) {
    size_t len = strlen(node->value);

    LLVMValueRef data = LLVMBuildGlobalStringPtr(cg->builder, node->value, "str.data");
    LLVMValueRef length = LLVMConstInt(cg->i64Type, len, 0);
    LLVMValueRef references = LLVMConstInt(cg->i64Type, 0, 0);
    LLVMValueRef fields[] = {length, data, references};

    LLVMValueRef stringStruct = LLVMConstNamedStruct(cg->stringType, fields, 3);
    LLVMValueRef global = LLVMAddGlobal(cg->module, cg->stringType, "str");
    LLVMSetInitializer(global, stringStruct);
    LLVMSetLinkage(global, LLVMPrivateLinkage);
    LLVMSetGlobalConstant(global, true);
    LLVMSetUnnamedAddress(global, LLVMGlobalUnnamedAddr);

    return global;
}

static LLVMValueRef generateBool(const BooleanNode *node) {
    return LLVMConstInt(cg->boolType, node->value, 0);
}

static LLVMValueRef castNumeric(LLVMValueRef value, Type *from, Type *to) {
    if (from == to) return value;

    switch (from->kind) {
        case TYPE_I32:
            if (to == longType) return LLVMBuildSExt(cg->builder, value, cg->i64Type, "int_to_long");
            if (to == floatType) return LLVMBuildSIToFP(cg->builder, value, cg->f32Type, "int_to_float");
            if (to == doubleType) return LLVMBuildSIToFP(cg->builder, value, cg->f64Type, "int_to_double");
            break;

        case TYPE_I64:
            if (to == floatType) return LLVMBuildSIToFP(cg->builder, value, cg->f32Type, "long_to_float");
            if (to == doubleType) return LLVMBuildSIToFP(cg->builder, value, cg->f64Type, "long_to_double");
            break;

        case TYPE_F32:
            if (to == doubleType) return LLVMBuildFPExt(cg->builder, value, cg->f64Type, "float_to_double");
            break;

        default: break;
    }

    exitWithError("Invalid numeric cast %s -> %s", typeName(from), typeName(to));
}

static void generateArithmeticError(SourceLocation location, const char *message) {
    size_t capacity = strlen(location.source->path) + strlen(message) + 128;
    char *text = mallocSafe(capacity);
    snprintf(text, capacity, "error: %s\n --> %s:%zu:%zu\n", message, location.source->path, location.line,
             location.column);
    LLVMTypeRef pointer = LLVMPointerType(cg->i8Type, 0);
#ifdef _WIN32
    const char *writeName = "_write";
    LLVMTypeRef sizeType = cg->i32Type;
    LLVMTypeRef resultType = cg->i32Type;
#else
    const char *writeName = "write";
    LLVMTypeRef sizeType = cg->i64Type;
    LLVMTypeRef resultType = cg->i64Type;
#endif
    LLVMTypeRef args[] = {cg->i32Type, pointer, sizeType};
    LLVMTypeRef writeType = LLVMFunctionType(resultType, args, 3, false);
    LLVMValueRef writeFn = LLVMGetNamedFunction(cg->module, writeName);
    if (!writeFn) writeFn = LLVMAddFunction(cg->module, writeName, writeType);
    LLVMValueRef values[] = {LLVMConstInt(cg->i32Type, 2, false),
                             LLVMBuildGlobalStringPtr(cg->builder, text, "arithmetic.error"),
                             LLVMConstInt(sizeType, strlen(text), false)};
    LLVMBuildCall2(cg->builder, writeType, writeFn, values, 3, "");
    free(text);
    LLVMTypeRef exitType = LLVMFunctionType(cg->voidType, &cg->i32Type, 1, false);
    LLVMValueRef exitFn = LLVMGetNamedFunction(cg->module, "exit");
    if (!exitFn) exitFn = LLVMAddFunction(cg->module, "exit", exitType);
    LLVMValueRef status = LLVMConstInt(cg->i32Type, 1, false);
    LLVMBuildCall2(cg->builder, exitType, exitFn, &status, 1, "");
    LLVMBuildUnreachable(cg->builder);
}

static LLVMValueRef generateIntegerDivision(const BinaryNode *node, LLVMValueRef left, LLVMValueRef right) {
    LLVMTypeRef type = convertType(node->base.dataType);
    LLVMBasicBlockRef zero = LLVMAppendBlock("division.zero");
    LLVMBasicBlockRef nonzero = LLVMAppendBlock("division.nonzero");
    LLVMBuildCondBr(cg->builder, LLVMBuildIsNull(cg->builder, right, "zero.divisor"), zero, nonzero);
    LLVMMoveBuilderToEnd(zero);
    generateArithmeticError(node->base.location, "integer division or remainder by zero");
    LLVMMoveBuilderToEnd(nonzero);
    uint64_t min = node->base.dataType == intType ? (UINT64_C(1) << 31) : (UINT64_C(1) << 63);
    LLVMValueRef isMin = LLVMBuildICmp(cg->builder, LLVMIntEQ, left, LLVMConstInt(type, min, false), "is.min");
    LLVMValueRef isMinusOne = LLVMBuildICmp(cg->builder, LLVMIntEQ, right, LLVMConstAllOnes(type), "is.minus.one");
    LLVMValueRef overflow = LLVMBuildAnd(cg->builder, isMin, isMinusOne, "division.overflow");
    if (node->op == TOKEN_PERCENT) {
        // MIN % -1 is zero; replacing the divisor avoids LLVM's undefined signed remainder
        LLVMValueRef divisor =
            LLVMBuildSelect(cg->builder, overflow, LLVMConstInt(type, 1, false), right, "remainder.divisor");
        return LLVMBuildSRem(cg->builder, left, divisor, "rem_tmp");
    }
    LLVMBasicBlockRef failed = LLVMAppendBlock("division.overflow");
    LLVMBasicBlockRef ready = LLVMAppendBlock("division.ready");
    LLVMBuildCondBr(cg->builder, overflow, failed, ready);
    LLVMMoveBuilderToEnd(failed);
    generateArithmeticError(node->base.location, "integer division overflow");
    LLVMMoveBuilderToEnd(ready);
    return LLVMBuildSDiv(cg->builder, left, right, "div_tmp");
}

static LLVMValueRef buildArithmetic(const BinaryNode *bNode, LLVMValueRef left, LLVMValueRef right) {
    if (bNode->op == TOKEN_DOUBLE_STAR) {
        unsigned int intrinsicId = LLVMLookupIntrinsicID("llvm.pow", 8);

        LLVMTypeRef paramTypes[] = {convertType(bNode->base.dataType)};
        LLVMValueRef func = LLVMGetIntrinsicDeclaration(cg->module, intrinsicId, paramTypes, 1);

        LLVMValueRef args[] = {left, right};
        return LLVMBuildCall2(cg->builder, LLVMGlobalGetValueType(func), func, args, 2, "pow_call");
    }

    switch (bNode->base.dataType->kind) {
        case TYPE_I32:
        case TYPE_I64:
            switch (bNode->op) {
                case TOKEN_PLUS: return LLVMBuildAdd(cg->builder, left, right, "add_tmp");
                case TOKEN_MINUS: return LLVMBuildSub(cg->builder, left, right, "sub_tmp");
                case TOKEN_STAR: return LLVMBuildMul(cg->builder, left, right, "mul_tmp");
                case TOKEN_SLASH:
                case TOKEN_PERCENT: return generateIntegerDivision(bNode, left, right);
                default: break;
            }
            break;

        case TYPE_F32:
        case TYPE_F64:
            switch (bNode->op) {
                case TOKEN_PLUS: return LLVMBuildFAdd(cg->builder, left, right, "add_tmp");
                case TOKEN_MINUS: return LLVMBuildFSub(cg->builder, left, right, "sub_tmp");
                case TOKEN_STAR: return LLVMBuildFMul(cg->builder, left, right, "mul_tmp");
                case TOKEN_SLASH: return LLVMBuildFDiv(cg->builder, left, right, "div_tmp");
                default: break;
            }
            break;

        default: break;
    }

    return NULL;
}

static LLVMValueRef buildComparison(const BinaryNode *bNode, LLVMValueRef left, LLVMValueRef right) {
    Type *commonType = bNode->left->dataType;
    if (commonType == stringType) {
        LLVMValueRef equal = callStringEquals(left, right);
        releaseIfNeeded(stringType, left);
        releaseIfNeeded(stringType, right);
        return bNode->op == TOKEN_EQ ? equal : LLVMBuildNot(cg->builder, equal, "str.not_equal");
    }

    bool isFloat = commonType == floatType || commonType == doubleType;

    if (isFloat) {
        LLVMRealPredicate predicate;

        switch (bNode->op) {
            case TOKEN_LT: predicate = LLVMRealOLT; break;
            case TOKEN_GT: predicate = LLVMRealOGT; break;
            case TOKEN_LE: predicate = LLVMRealOLE; break;
            case TOKEN_GE: predicate = LLVMRealOGE; break;
            case TOKEN_EQ: predicate = LLVMRealOEQ; break;
            case TOKEN_NEQ: predicate = LLVMRealUNE; break;

            default: return NULL;
        }

        return LLVMBuildFCmp(cg->builder, predicate, left, right, "cmp_tmp");
    }

    LLVMIntPredicate predicate;

    switch (bNode->op) {
        case TOKEN_LT: predicate = LLVMIntSLT; break;
        case TOKEN_GT: predicate = LLVMIntSGT; break;
        case TOKEN_LE: predicate = LLVMIntSLE; break;
        case TOKEN_GE: predicate = LLVMIntSGE; break;
        case TOKEN_EQ: predicate = LLVMIntEQ; break;
        case TOKEN_NEQ: predicate = LLVMIntNE; break;

        default: return NULL;
    }

    return LLVMBuildICmp(cg->builder, predicate, left, right, "cmp_tmp");
}

LLVMValueRef generateBinaryValues(const BinaryNode *node, LLVMValueRef left, LLVMValueRef right) {
    switch (node->op) {
        case TOKEN_PLUS:
            if (node->base.dataType == stringType) {
                return callStringConcat(left, right);
            }

            return buildArithmetic(node, left, right);

        case TOKEN_MINUS:
        case TOKEN_STAR:
        case TOKEN_SLASH:
        case TOKEN_DOUBLE_STAR:
        case TOKEN_PERCENT: return buildArithmetic(node, left, right);

        case TOKEN_LT:
        case TOKEN_GT:
        case TOKEN_LE:
        case TOKEN_GE:
        case TOKEN_EQ:
        case TOKEN_NEQ: return buildComparison(node, left, right);

        case TOKEN_AND: return LLVMBuildAnd(cg->builder, left, right, "andtmp");

        case TOKEN_OR: return LLVMBuildOr(cg->builder, left, right, "ortmp");
    }

    return NULL;
}

static LLVMValueRef generateBinary(const BinaryNode *node) {
    LLVMValueRef left = generateExpression(node->left);
    if (node->op == TOKEN_AND || node->op == TOKEN_OR) {
        LLVMBasicBlockRef leftBlock = LLVMGetInsertBlock(cg->builder);
        LLVMBasicBlockRef rightBlock = LLVMAppendBlock("logic.right");
        LLVMBasicBlockRef done = LLVMAppendBlock("logic.done");
        if (node->op == TOKEN_AND) LLVMBuildCondBr(cg->builder, left, rightBlock, done);
        else LLVMBuildCondBr(cg->builder, left, done, rightBlock);
        LLVMMoveBuilderToEnd(rightBlock);
        LLVMValueRef right = generateExpression(node->right);
        rightBlock = LLVMGetInsertBlock(cg->builder);
        LLVMBuildBr(cg->builder, done);
        LLVMMoveBuilderToEnd(done);
        LLVMValueRef result = LLVMBuildPhi(cg->builder, cg->boolType, "logic.result");
        LLVMValueRef values[] = {left, right};
        LLVMBasicBlockRef blocks[] = {leftBlock, rightBlock};
        LLVMAddIncoming(result, values, blocks, 2);
        return result;
    }
    LLVMValueRef right = generateExpression(node->right);
    return generateBinaryValues(node, left, right);
}

static LLVMValueRef generateIdentifier(const char *name) {
    LLVMVariable *var = getVar(name);
    LLVMValueRef value = LLVMBuildLoad2(cg->builder, convertType(var->type), var->storage, name);
    retainIfNeeded(var->type, value);
    return value;
}

bool isPureExpression(const Node *node) {
    switch (node->type) {
        case NODE_NUMBER:
        case NODE_BOOLEAN:
        case NODE_STRING:
        case NODE_IDENTIFIER: return true;
        case NODE_BINARY: {
            const BinaryNode *binary = (const BinaryNode *)node;
            return isPureExpression(binary->left) && isPureExpression(binary->right);
        }
        case NODE_CAST: return isPureExpression(((const CastNode *)node)->operand);
        case NODE_UNARY: {
            const UnaryNode *unary = (const UnaryNode *)node;
            return unary->op != TOKEN_INCREMENT && unary->op != TOKEN_DECREMENT && isPureExpression(unary->operand);
        }
        case NODE_MEMBER: {
            const MemberNode *member = (const MemberNode *)node;
            return !member->value && isPureExpression(member->object);
        }
        case NODE_INDEX: {
            const IndexNode *index = (const IndexNode *)node;
            return isPureExpression(index->array) && isPureExpression(index->index);
        }
        case NODE_LENGTH: return isPureExpression(((const LengthNode *)node)->array);
        default: return false;
    }
}

LLVMValueRef generateBorrowedExpression(const Node *node, bool *owned) {
    *owned = node->type != NODE_IDENTIFIER && node->type != NODE_STRING;
    if (node->type == NODE_IDENTIFIER) {
        LLVMVariable *var = getVar(((const IdentifierNode *)node)->name);
        return LLVMBuildLoad2(cg->builder, convertType(var->type), var->storage, "borrowed");
    }
    return generateExpression(node);
}

typedef struct {
    LLVMValueRef address;
    LLVMValueRef owner;
    Type *ownerType;
} WriteTarget;

static WriteTarget generateWriteTarget(const Node *node) {
    WriteTarget target = {0};
    if (node->type == NODE_IDENTIFIER) {
        target.address = getVar(((const IdentifierNode *)node)->name)->storage;
    } else if (node->type == NODE_MEMBER) {
        const MemberNode *member = (const MemberNode *)node;
        target.ownerType = member->object->dataType;
        target.owner = generateExpression(member->object);
        target.address = generateFieldAddress(member, target.owner);
    } else {
        const IndexNode *index = (const IndexNode *)node;
        target.ownerType = index->array->dataType;
        target.owner = generateExpression(index->array);
        LLVMValueRef offset = generateExpression(index->index);
        target.address = callArrayAt(target.owner, offset, node->dataType);
    }
    return target;
}

LLVMValueRef generateStore(const Node *node, const Node *right, TokenKind op) {
    WriteTarget target = generateWriteTarget(node);
    Type *type = node->dataType;
    LLVMTypeRef llvmType = convertType(type);
    LLVMValueRef old = NULL;
    if (op != TOKEN_EQUAL) {
        old = LLVMBuildLoad2(cg->builder, llvmType, target.address, "update.old");
        retainIfNeeded(type, old);
    }
    LLVMValueRef value;
    // Keep both operands alive before releasing the destination, so unique strings can grow in place
    if (type == stringType && op == TOKEN_EQUAL && right->type == NODE_BINARY &&
        ((const BinaryNode *)right)->op == TOKEN_PLUS) {
        const BinaryNode *binary = (const BinaryNode *)right;
        LLVMValueRef left = generateExpression(binary->left);
        LLVMValueRef rhs = generateExpression(binary->right);
        LLVMValueRef previous = LLVMBuildLoad2(cg->builder, llvmType, target.address, "store.previous");
        releaseIfNeeded(type, previous);
        value = callStringConcat(left, rhs);
    } else {
        value = generateExpression(right);
        LLVMValueRef previous = LLVMBuildLoad2(cg->builder, llvmType, target.address, "store.previous");
        releaseIfNeeded(type, previous);
        if (op != TOKEN_EQUAL) {
            Node operand = {.dataType = type};
            BinaryNode binary = {
                .base = {.dataType = type, .location = node->location}, .op = assignmentOperator(op), .left = &operand};
            value = generateBinaryValues(&binary, old, value);
        }
    }
    retainIfNeeded(type, value);
    LLVMBuildStore(cg->builder, value, target.address);
    if (target.owner) releaseIfNeeded(target.ownerType, target.owner);
    return value;
}

static LLVMValueRef generateUpdate(const UnaryNode *node) {
    WriteTarget target = generateWriteTarget(node->operand);
    Type *type = node->operand->dataType;
    LLVMTypeRef llvmType = convertType(type);
    LLVMValueRef value = LLVMBuildLoad2(cg->builder, llvmType, target.address, "update.old");
    bool increment = node->op == TOKEN_INCREMENT;
    LLVMValueRef updated;
    if (type == floatType || type == doubleType) {
        LLVMValueRef one = LLVMConstReal(llvmType, 1);
        updated =
            increment ? LLVMBuildFAdd(cg->builder, value, one, "inc") : LLVMBuildFSub(cg->builder, value, one, "dec");
    } else {
        LLVMValueRef one = LLVMConstInt(llvmType, 1, 0);
        updated =
            increment ? LLVMBuildAdd(cg->builder, value, one, "inc") : LLVMBuildSub(cg->builder, value, one, "dec");
    }
    LLVMBuildStore(cg->builder, updated, target.address);
    if (target.owner) releaseIfNeeded(target.ownerType, target.owner);
    return node->postfix ? value : updated;
}

LLVMValueRef generateExpression(const Node *node) {
    switch (node->type) {
        case NODE_OBJECT: return generateObject((const ObjectNode *)node, false);
        case NODE_MEMBER: return generateMember((const MemberNode *)node);
        case NODE_METHOD_CALL: return generateCall(((const MethodCallNode *)node)->call);
        case NODE_ARRAY: return generateArray((const ArrayNode *)node);
        case NODE_LENGTH: return generateLength((const LengthNode *)node);
        case NODE_INDEX:
        case NODE_INDEX_ASSIGN: return generateIndex((const IndexNode *)node);
        case NODE_UNARY: {
            const UnaryNode *unary = (const UnaryNode *)node;
            if (unary->op == TOKEN_INCREMENT || unary->op == TOKEN_DECREMENT) return generateUpdate(unary);
            LLVMValueRef value = generateExpression(unary->operand);
            if (unary->op == TOKEN_EXCLAMATION) return LLVMBuildNot(cg->builder, value, "not_tmp");
            if (node->dataType == floatType || node->dataType == doubleType)
                return LLVMBuildFNeg(cg->builder, value, "neg_tmp");
            return LLVMBuildNeg(cg->builder, value, "neg_tmp");
        }
        case NODE_CAST: {
            const CastNode *cast = (const CastNode *)node;
            return castNumeric(generateExpression(cast->operand), cast->operand->dataType, node->dataType);
        }
        case NODE_NUMBER: return generateNumber((NumberNode *)node);
        case NODE_BINARY: return generateBinary((BinaryNode *)node);
        case NODE_IDENTIFIER: return generateIdentifier(((IdentifierNode *)node)->name);
        case NODE_CALL: return generateCall((CallNode *)node);
        case NODE_STRING: return generateString((StringNode *)node);
        case NODE_BOOLEAN: return generateBool((BooleanNode *)node);
    }
    return NULL;
}
