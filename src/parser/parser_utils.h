#ifndef UTILS_H
#define UTILS_H
#include <stdbool.h>

#include "../lexer/lexer.h"
#include "../llvm/types.h"
#include "parser.h"
#include "source_location.h"

bool isComparison(TokenKind type);

bool isAssignmentOp(TokenKind type);
TokenKind assignmentOperator(TokenKind type);

bool isOperator(TokenKind type);

bool isDataType(TokenKind type);

Type *tokenTypeToType(TokenKind type);

FunctionNode *newFunctionNode(const char *name, Type *returnType, SourceLocation location);

ReturnNode *newReturnNode(Node *value, SourceLocation location);

BreakNode *newBreakNode(SourceLocation location);

ContinueNode *newContinueNode(SourceLocation location);

IdentifierNode *newIdentifierNode(const char *name, Type *type, SourceLocation location);

AssignmentNode *newAssignmentNode(IdentifierNode *target, Node *value, SourceLocation location);

DeclarationNode *newDeclarationNode(IdentifierNode *target, Node *value, SourceLocation location);

ProgramNode *newProgramNode(SourceLocation location);
void freeNode(Node *node);
ImportNode *newImportNode(SourceLocation location);

IfNode *newIfNode(Node *condition, Node *thenBranch, SourceLocation location);

CallNode *newCallNode(IdentifierNode *callee, int argCount, Node **args, SourceLocation location);

StringNode *newStringNode(const char *value, SourceLocation location);

NumberNode *newNumberNode(const char *value, SourceLocation location);

BinaryNode *newBinaryNode(TokenKind operator, Node * left, Node *right, SourceLocation location);

ForNode *newForNode(SourceLocation location);

WhileNode *newWhileNode(Node *condition, Node *body, SourceLocation location);

BooleanNode *newBooleanNode(bool value, SourceLocation location);

Type *parseType();
ArrayNode *newArrayNode(SourceLocation location);
IndexNode *newIndexNode(Node *array, Node *index, SourceLocation location);
LengthNode *newLengthNode(Node *array, SourceLocation location);

CastNode *newCastNode(Type *type, Node *operand, SourceLocation location);

UnaryNode *newUnaryNode(TokenKind op, Node *operand, SourceLocation location);

ClassNode *newClassNode(char *name, SourceLocation location);
ObjectNode *newObjectNode(Type *type, SourceLocation location);
MemberNode *newMemberNode(Node *object, char *name, SourceLocation location);
MethodCallNode *newMethodCallNode(MemberNode *member, int argumentCount, Node **arguments, SourceLocation location);

void programAddStatement(ProgramNode *program, Node *statement);
#endif
