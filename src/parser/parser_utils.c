#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdint.h>

#include "../source.h"
#include "../type_checker/diagnostics.h"
#include "objects.h"
#include "../lexer/lexer.h"
#include "../utils/cutils.h"
#include "parser.h"
#include "../llvm/types.h"
#include "source_location.h"

static void *newNode(size_t size, SourceLocation location) {
    SourceFile *file = location.source;
    if (file->nodeCount == file->nodeCapacity) {
        file->nodeCapacity = file->nodeCapacity ? file->nodeCapacity * 2 : 32;
        file->nodes = reallocSafe(file->nodes, file->nodeCapacity * sizeof(Node *));
    }
    Node *node = mallocSafe(size);
    file->nodes[file->nodeCount++] = node;
    return node;
}

bool isComparison(TokenKind type) {
    return type == TOKEN_GT || type == TOKEN_LT || type == TOKEN_GE || type == TOKEN_LE || type == TOKEN_EQ ||
           type == TOKEN_NEQ;
}

TokenKind assignmentOperator(TokenKind type) {
    switch (type) {
        case TOKEN_EQ_PLUS: return TOKEN_PLUS;
        case TOKEN_EQ_MINUS: return TOKEN_MINUS;
        case TOKEN_EQ_STAR: return TOKEN_STAR;
        case TOKEN_EQ_SLASH: return TOKEN_SLASH;
        case TOKEN_EQ_PERCENT: return TOKEN_PERCENT;
        default: return TOKEN_EOF;
    }
}

bool isAssignmentOp(TokenKind type) {
    return type == TOKEN_EQUAL || type == TOKEN_EQ_PLUS || type == TOKEN_EQ_MINUS || type == TOKEN_EQ_PERCENT ||
           type == TOKEN_EQ_STAR || type == TOKEN_EQ_SLASH;
}

Type *tokenTypeToType(TokenKind type) {
    switch (type) {
        case TOKEN_TYPE_INT: return intType;
        case TOKEN_TYPE_FLOAT: return floatType;
        case TOKEN_TYPE_BOOL: return boolType;
        case TOKEN_TYPE_LONG: return longType;
        case TOKEN_TYPE_DOUBLE: return doubleType;
        case TOKEN_TYPE_STRING: return stringType;
        default: printf("Unknown LOTUS DATATYPE %d\n", type); exit(EXIT_FAILURE);
    }
}

bool isDataType(TokenKind type) {
    return type == TOKEN_TYPE_INT || type == TOKEN_TYPE_STRING || type == TOKEN_TYPE_BOOL || type == TOKEN_TYPE_FLOAT ||
           type == TOKEN_TYPE_DOUBLE || type == TOKEN_TYPE_LONG;
}

bool isOperator(const TokenKind type) {
    return type == TOKEN_PLUS || type == TOKEN_MINUS || type == TOKEN_PERCENT || type == TOKEN_STAR ||
           type == TOKEN_SLASH || type == TOKEN_DOUBLE_STAR || isComparison(type) || type == TOKEN_AND ||
           type == TOKEN_OR;
}

FunctionNode *newFunctionNode(const char *name, Type *returnType, SourceLocation location) {
    FunctionNode *func = newNode(sizeof(FunctionNode), location);
    func->base.type = NODE_FUNCTION;
    func->base.location = location;
    func->base.dataType = returnType;
    func->exported = false;
    func->name = mallocSafe(strlen(name) + 1);
    strcpy(func->name, name);
    return func;
}

ReturnNode *newReturnNode(Node *value, SourceLocation location) {
    ReturnNode *node = newNode(sizeof(ReturnNode), location);
    node->base.type = NODE_RETURN;
    node->base.location = location;
    node->value = value;
    return node;
}

BreakNode *newBreakNode(SourceLocation location) {
    BreakNode *node = newNode(sizeof(BreakNode), location);
    node->base.type = NODE_BREAK;
    node->base.location = location;
    node->level = 1;
    return node;
}

ContinueNode *newContinueNode(SourceLocation location) {
    ContinueNode *node = newNode(sizeof(ContinueNode), location);
    node->base.type = NODE_CONTINUE;
    node->base.location = location;
    node->level = 1;
    return node;
}

IdentifierNode *newIdentifierNode(const char *name, Type *type, SourceLocation location) {
    IdentifierNode *node = newNode(sizeof(IdentifierNode), location);
    node->base.type = NODE_IDENTIFIER;
    node->base.location = location;
    node->base.dataType = type;
    node->name = mallocSafe(strlen(name) + 1);
    strcpy(node->name, name);
    return node;
}

AssignmentNode *newAssignmentNode(IdentifierNode *target, Node *value, SourceLocation location) {
    AssignmentNode *node = newNode(sizeof(AssignmentNode), location);
    node->base.type = NODE_ASSIGN;
    node->base.location = location;
    node->target = target;
    node->value = value;
    return node;
}

DeclarationNode *newDeclarationNode(IdentifierNode *target, Node *value, SourceLocation location) {
    DeclarationNode *node = newNode(sizeof(DeclarationNode), location);
    node->base.type = NODE_DECLARATION;
    node->base.location = location;
    node->target = target;
    node->value = value;
    return node;
}

ProgramNode *newProgramNode(SourceLocation location) {
    ProgramNode *node = newNode(sizeof(ProgramNode), location);
    node->base.type = NODE_PROGRAM;
    node->base.location = location;
    node->base.dataType = voidType;
    node->count = 0;
    node->capacity = 8;
    node->statements = malloc(sizeof(Node *) * node->capacity);
    return node;
}

void programAddStatement(ProgramNode *program, Node *statement) {
    if (program->count >= program->capacity) {
        program->capacity *= 2;

        program->statements = reallocSafe(program->statements, sizeof(Node *) * program->capacity);
    }

    program->statements[program->count++] = statement;
}

IfNode *newIfNode(Node *condition, Node *thenBranch, SourceLocation location) {
    IfNode *node = newNode(sizeof(IfNode), location);
    node->base.type = NODE_IF;
    node->base.location = location;
    node->condition = condition;
    node->thenBranch = thenBranch;
    node->elseBranch = NULL;
    return node;
}

CallNode *newCallNode(IdentifierNode *callee, const int argCount, Node **args, SourceLocation location) {
    CallNode *node = newNode(sizeof(CallNode), location);
    node->base.type = NODE_CALL;
    node->base.location = location;
    node->callee = callee;
    node->function = NULL;
    node->argumentCount = argCount;
    node->arguments = args;
    return node;
}

BooleanNode *newBooleanNode(bool value, SourceLocation location) {
    BooleanNode *node = newNode(sizeof(BooleanNode), location);
    node->base.type = NODE_BOOLEAN;
    node->base.location = location;
    node->base.dataType = boolType;
    node->value = value;
    return node;
}

StringNode *newStringNode(const char *value, SourceLocation location) {
    StringNode *node = newNode(sizeof(StringNode), location);
    node->base.type = NODE_STRING;
    node->base.location = location;
    node->base.dataType = stringType;
    node->value = strdup(value);
    return node;
}

NumberNode *newNumberNode(const char *value, SourceLocation location) {
    NumberNode *node = newNode(sizeof(NumberNode), location);
    node->base.type = NODE_NUMBER;
    node->base.location = location;

    size_t length = strlen(value);
    char suffix = value[length - 1];

    errno = 0;
    switch (suffix) {
        case 'L':
        case 'l':
            node->base.dataType = longType;
            node->i64 = strtoll(value, NULL, 10);
            if (errno == ERANGE) diagnosticError(location, "long literal is out of range");
            break;

        case 'F':
        case 'f':
            node->base.dataType = floatType;
            node->f32 = strtof(value, NULL);
            break;

        case 'D':
        case 'd':
            node->base.dataType = doubleType;
            node->f64 = strtod(value, NULL);
            break;

        default:
            if (strchr(value, '.') != NULL) {
                node->base.dataType = doubleType;
                node->f64 = strtod(value, NULL);
            } else {
                node->base.dataType = intType;
                int64_t integer = strtoll(value, NULL, 10);
                if (errno == ERANGE || integer < INT32_MIN || integer > INT32_MAX)
                    diagnosticError(location, "int literal is out of range; use L for a long literal");
                node->i32 = (int32_t)integer;
            }
            break;
    }

    return node;
}

BinaryNode *newBinaryNode(const TokenKind operator, Node *left, Node *right, SourceLocation location) {
    BinaryNode *node = newNode(sizeof(BinaryNode), location);
    node->base.type = NODE_BINARY;
    node->base.location = location;
    node->op = operator;
    node->left = left;
    node->right = right;
    return node;
}

ForNode *newForNode(SourceLocation location) {
    ForNode *node = newNode(sizeof(ForNode), location);
    *node = (ForNode){.base = {NODE_FOR, voidType, location}};
    return node;
}

WhileNode *newWhileNode(Node *condition, Node *body, SourceLocation location) {
    WhileNode *node = newNode(sizeof(WhileNode), location);
    node->base.type = NODE_WHILE;
    node->base.location = location;
    node->condition = condition;
    node->body = body;
    return node;
}

CastNode *newCastNode(Type *type, Node *operand, SourceLocation location) {
    CastNode *node = newNode(sizeof(CastNode), location);
    node->base = (Node){NODE_CAST, type, location};
    node->operand = operand;
    return node;
}

UnaryNode *newUnaryNode(TokenKind op, Node *operand, SourceLocation location) {
    UnaryNode *node = newNode(sizeof(UnaryNode), location);
    node->base = (Node){NODE_UNARY, unknownType, location};
    node->op = op;
    node->operand = operand;
    node->postfix = false;
    return node;
}

Type *parseType() {
    Token token = current();
    if (!isDataType(token.type) && token.type != TOKEN_IDENTIFIER)
        diagnosticError(token.location, "Expected a type, got '%s'", tokenName(token.type));
    advance();
    Type *type = token.type == TOKEN_IDENTIFIER ? findClassType(token.value, token.location.source)
                                                : tokenTypeToType(token.type);
    if (type == unknownType) diagnosticError(token.location, "Unknown type '%s'", token.value);
    if (matchCurrent(TOKEN_LBRACKET)) {
        expect(TOKEN_RBRACKET);
        type = toArrayType(type);
    }
    return type;
}

ArrayNode *newArrayNode(SourceLocation location) {
    ArrayNode *node = newNode(sizeof(ArrayNode), location);
    *node = (ArrayNode){.base = {NODE_ARRAY, unknownType, location}};
    return node;
}

IndexNode *newIndexNode(Node *array, Node *index, SourceLocation location) {
    IndexNode *node = newNode(sizeof(IndexNode), location);
    *node = (IndexNode){.base = {NODE_INDEX, unknownType, location}, .array = array, .index = index, .op = TOKEN_EQUAL};
    return node;
}

LengthNode *newLengthNode(Node *array, SourceLocation location) {
    LengthNode *node = newNode(sizeof(LengthNode), location);
    *node = (LengthNode){.base = {NODE_LENGTH, intType, location}, .array = array};
    return node;
}

ClassNode *newClassNode(char *name, SourceLocation location) {
    ClassNode *node = newNode(sizeof(ClassNode), location);
    *node = (ClassNode){.base = {NODE_CLASS, &node->type, location}, .name = name};
    node->type = (Type){.kind = TYPE_CLASS, .classNode = node};
    return node;
}

ObjectNode *newObjectNode(Type *type, SourceLocation location) {
    ObjectNode *node = newNode(sizeof(ObjectNode), location);
    *node = (ObjectNode){.base = {NODE_OBJECT, type, location}};
    return node;
}

MemberNode *newMemberNode(Node *object, char *name, SourceLocation location) {
    MemberNode *node = newNode(sizeof(MemberNode), location);
    *node = (MemberNode){.base = {NODE_MEMBER, unknownType, location}, .object = object, .name = name};
    return node;
}

MethodCallNode *newMethodCallNode(MemberNode *member, int argumentCount, Node **arguments, SourceLocation location) {
    MethodCallNode *node = newNode(sizeof(MethodCallNode), location);
    *node = (MethodCallNode){.base = {NODE_METHOD_CALL, unknownType, location},
                             .member = member,
                             .call = newCallNode(newIdentifierNode(member->name, functionType, location), argumentCount,
                                                 arguments, location)};
    return node;
}

ImportNode *newImportNode(SourceLocation location) {
    ImportNode *node = newNode(sizeof(ImportNode), location);
    *node = (ImportNode){.base = {NODE_IMPORT, voidType, location}};
    return node;
}

void freeNode(Node *node) {
    // Child nodes are owned by the source allocation list, not their AST parents
    switch (node->type) {
        case NODE_IMPORT: free(((ImportNode *)node)->names); break;
        case NODE_IDENTIFIER: free(((IdentifierNode *)node)->name); break;
        case NODE_STRING: free(((StringNode *)node)->value); break;
        case NODE_PROGRAM: free(((ProgramNode *)node)->statements); break;
        case NODE_FUNCTION: {
            FunctionNode *function = (FunctionNode *)node;
            free(function->name);
            free(function->params);
            break;
        }
        case NODE_CALL: free(((CallNode *)node)->arguments); break;
        case NODE_ARRAY: free(((ArrayNode *)node)->items); break;
        case NODE_CLASS: {
            ClassNode *type = (ClassNode *)node;
            free(type->fields);
            free(type->methods);
            break;
        }
        case NODE_OBJECT: {
            ObjectNode *object = (ObjectNode *)node;
            free(object->names);
            free(object->values);
            free(object->indices);
            break;
        }
        default: break;
    }
    free(node);
}
