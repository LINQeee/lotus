#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <stdbool.h>

#include "objects.h"
#include "../type_checker/diagnostics.h"
#include "../utils/cutils.h"
#include "./parser.h"
#include "./parser_utils.h"
#include "parser_expressions.h"
#include "../lexer/lexer.h"
#include "../llvm/types.h"
#include "source_location.h"

Node *parseStatement();

static Node *parseBlock() {
    if (!isCurrent(TOKEN_LBRACE)) return parseStatement();
    expect(TOKEN_LBRACE);

    ProgramNode *program = newProgramNode(current().location);

    while (!isCurrent(TOKEN_RBRACE) && !isCurrent(TOKEN_EOF)) programAddStatement(program, parseStatement());

    expect(TOKEN_RBRACE);
    return (Node *)program;
}
static Node *parseReturn() {
    SourceLocation returnLoc = expect(TOKEN_RETURN).location;
    if (isCurrent(TOKEN_RBRACE) || isCurrent(TOKEN_EOF) || isCurrent(TOKEN_ELSE) ||
        current().location.line > returnLoc.line)
        return (Node *)newReturnNode(NULL, returnLoc);
    return (Node *)newReturnNode(parseExpression(), returnLoc);
}
static int parseLoopLevel() {
    if (!matchCurrent(TOKEN_AT)) return 1;
    Token token = expect(TOKEN_NUMBER);
    char *end;
    errno = 0;
    long level = strtol(token.value, &end, 10);
    if (*end == 'l' || *end == 'L') end++;
    if (*end) diagnosticError(token.location, "loop level must be an integer");
    if (errno == ERANGE || level > INT_MAX) diagnosticError(token.location, "loop level is out of range");
    return (int)level;
}

static Node *parseFor() {
    ForNode *node = newForNode(expect(TOKEN_FOR).location);
    bool parenthesized = matchCurrent(TOKEN_LPAREN);
    Token name = expect(TOKEN_IDENTIFIER);
    node->variable = newIdentifierNode(name.value, unknownType, name.location);
    expect(TOKEN_IN);
    node->start = parseExpression();
    if (!isCurrent(TOKEN_RANGE) && !isCurrent(TOKEN_EXCLAMATION)) {
        if (parenthesized) expect(TOKEN_RPAREN);
        node->body = parseBlock();
        return (Node *)node;
    }
    node->excludeStart = matchCurrent(TOKEN_EXCLAMATION);
    expect(TOKEN_RANGE);
    node->excludeEnd = matchCurrent(TOKEN_EXCLAMATION);
    node->end = parseExpression();
    if (matchCurrent(TOKEN_STEP)) node->step = parseExpression();
    if (parenthesized) expect(TOKEN_RPAREN);
    node->body = parseBlock();
    return (Node *)node;
}

static Node *parseWhile() {
    SourceLocation whileLoc = expect(TOKEN_WHILE).location;
    Node *condition = parseExpression();
    return (Node *)newWhileNode(condition, parseBlock(), whileLoc);
}
static Node *parseIf() {
    SourceLocation ifLoc = expect(TOKEN_IF).location;
    Node *condition = parseExpression();
    IfNode *node = newIfNode(condition, parseBlock(), ifLoc);
    if (matchCurrent(TOKEN_ELSE)) node->elseBranch = parseBlock();

    return (Node *)node;
}
static Node *parseDeclaration() {
    Type *type = parseType();

    Token varName = expect(TOKEN_IDENTIFIER);
    expect(TOKEN_EQUAL);

    Node *value = parseExpression();

    IdentifierNode *identifier = newIdentifierNode(varName.value, type, varName.location);

    return (Node *)newDeclarationNode(identifier, value, varName.location);
}
static IdentifierNode *parseParameter() {
    Token varName = expect(TOKEN_IDENTIFIER);
    expect(TOKEN_COLON);

    Type *type = parseType();

    return newIdentifierNode(varName.value, type, varName.location);
}

static Node *parseFunction() {
    expect(TOKEN_FUNCTION);

    Token funcName = expect(TOKEN_IDENTIFIER);
    expect(TOKEN_LPAREN);

    IdentifierNode **params = NULL;
    int paramCount = 0;
    int capacity = 0;
    if (!isCurrent(TOKEN_RPAREN)) {
        do {
            if (paramCount == capacity) {
                capacity = capacity ? capacity * 2 : 8;
                params = reallocSafe(params, capacity * sizeof(IdentifierNode *));
            }

            params[paramCount++] = parseParameter();
        } while (matchCurrent(TOKEN_COMMA));
    }
    expect(TOKEN_RPAREN);

    Type *returnType = voidType;

    if (matchCurrent(TOKEN_COLON)) returnType = parseType();

    FunctionNode *func = newFunctionNode(funcName.value, returnType, funcName.location);

    func->paramCount = paramCount;
    func->params = params;
    func->body = parseBlock();
    return (Node *)func;
}

Node *parseStatement() {
    switch (current().type) {
        case TOKEN_EXPORT: diagnosticError(current().location, "Exports are only allowed at top level");
        case TOKEN_IMPORT: diagnosticError(current().location, "Imports are only allowed at top level");
        case TOKEN_CLASS: return parseClassDeclaration();
        case TOKEN_FUNCTION: return parseFunction();

        case TOKEN_RETURN: return parseReturn();

        case TOKEN_BREAK: {
            BreakNode *node = newBreakNode(advance().location);
            node->level = parseLoopLevel();
            return (Node *)node;
        }
        case TOKEN_CONTINUE: {
            ContinueNode *node = newContinueNode(advance().location);
            node->level = parseLoopLevel();
            return (Node *)node;
        }

        case TOKEN_IF: return parseIf();

        case TOKEN_WHILE: return parseWhile();
        case TOKEN_FOR: return parseFor();

        case TOKEN_TYPE_INT:
        case TOKEN_TYPE_LONG:
        case TOKEN_TYPE_FLOAT:
        case TOKEN_TYPE_DOUBLE:
        case TOKEN_TYPE_BOOL:
        case TOKEN_TYPE_STRING: return parseDeclaration();

        default: {
            if (isCurrent(TOKEN_IDENTIFIER) && peekNext().type == TOKEN_IDENTIFIER) return parseDeclaration();
            Node *target = parseExpression();
            if (isAssignmentOp(current().type)) {
                Token op = advance();
                if (target->type != NODE_IDENTIFIER && target->type != NODE_MEMBER && target->type != NODE_INDEX)
                    diagnosticError(target->location, "Expected an assignable variable, field or array element");
                Node *value = parseExpression();
                if (target->type == NODE_IDENTIFIER) {
                    if (op.type != TOKEN_EQUAL)
                        value = (Node *)newBinaryNode(assignmentOperator(op.type), target, value, op.location);
                    return (Node *)newAssignmentNode((IdentifierNode *)target, value, target->location);
                }
                if (target->type == NODE_MEMBER) {
                    MemberNode *member = (MemberNode *)target;
                    member->op = op.type;
                    member->value = value;
                } else {
                    IndexNode *index = (IndexNode *)target;
                    index->base.type = NODE_INDEX_ASSIGN;
                    index->op = op.type;
                    index->value = value;
                }
            }
            return target;
        }
    }
}
