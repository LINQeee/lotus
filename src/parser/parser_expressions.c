#include "objects.h"
#include "../type_checker/diagnostics.h"
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#include "../utils/cutils.h"
#include "parser.h"
#include "parser_utils.h"
#include "../lexer/lexer.h"
#include "../llvm/types.h"

static Node *parsePrimary();
static Node *parseUnary();

static int getPrecedence(TokenKind type) {
    switch (type) {
        case TOKEN_OR: return 1;

        case TOKEN_AND: return 2;

        case TOKEN_EQ:
        case TOKEN_NEQ:
        case TOKEN_GT:
        case TOKEN_LT:
        case TOKEN_GE:
        case TOKEN_LE: return 3;

        case TOKEN_PLUS:
        case TOKEN_MINUS: return 4;

        case TOKEN_STAR:
        case TOKEN_SLASH:
        case TOKEN_PERCENT: return 5;
        case TOKEN_DOUBLE_STAR: return 6;

        default: return -1;
    }
}

static Node *parseExpressionPrec(const int minPrecedence) {
    Node *left = parseUnary();

    while (true) {
        TokenKind op = current().type;
        int precedence = getPrecedence(op);

        if (precedence < minPrecedence) break;

        advance(); // skip operator

        Node *right = parseExpressionPrec(precedence + 1);
        left = (Node *)newBinaryNode(op, left, right, left->location);
    }

    return left;
}

static Node *parsePostfix(Node *operand) {
    while (current().location.line == previous().location.line) {
        if (matchCurrent(TOKEN_LBRACKET)) {
            Node *index = parseExpressionPrec(0);
            expect(TOKEN_RBRACKET);
            operand = (Node *)newIndexNode(operand, index, operand->location);
        } else if (matchCurrent(TOKEN_DOT)) {
            Token member = expect(TOKEN_IDENTIFIER);
            MemberNode *field = newMemberNode(operand, member.value, member.location);
            operand = (Node *)field;
            if (matchCurrent(TOKEN_LPAREN)) {
                Node **args = mallocSafe(sizeof(Node *));
                int count = 1;
                int capacity = 1;
                args[0] = field->object;
                if (!isCurrent(TOKEN_RPAREN)) do {
                        if (count == capacity) {
                            capacity *= 2;
                            args = reallocSafe(args, capacity * sizeof(Node *));
                        }
                        args[count++] = parseExpressionPrec(0);
                    } while (matchCurrent(TOKEN_COMMA));
                expect(TOKEN_RPAREN);
                MethodCallNode *call = newMethodCallNode(field, count, args, member.location);
                operand = (Node *)call;
            }
        } else break;
    }
    while ((isCurrent(TOKEN_INCREMENT) || isCurrent(TOKEN_DECREMENT)) &&
           current().location.line == previous().location.line) {
        Token op = advance();
        UnaryNode *node = newUnaryNode(op.type, operand, op.location);
        node->postfix = true;
        operand = (Node *)node;
    }
    return operand;
}

static Node *parseUnary() {
    const Token primaryT = current();

    if (matchCurrent(TOKEN_EXCLAMATION) || matchCurrent(TOKEN_INCREMENT) || matchCurrent(TOKEN_DECREMENT))
        return (Node *)newUnaryNode(primaryT.type, parseUnary(), primaryT.location);

    if (isCurrent(TOKEN_MINUS)) {
        if (peekNext().type == TOKEN_NUMBER) {
            advance();
            Token num = advance();
            size_t numLen = strlen(num.value);
            char *newNum = mallocSafe(numLen + 2);
            newNum[0] = '-';
            memcpy(newNum + 1, num.value, numLen);
            newNum[numLen + 1] = '\0';
            Node *node = (Node *)newNumberNode(newNum, primaryT.location);
            free(newNum);
            return parsePostfix(node);
        }
        advance();
        return (Node *)newUnaryNode(TOKEN_MINUS, parseUnary(), primaryT.location);
    }
    return parsePostfix(parsePrimary());
}

static Node *parsePrimary() {
    const Token primaryT = current();

    if (isCurrent(TOKEN_LBRACE)) return parseObject(unknownType, primaryT.location);
    if (isCurrent(TOKEN_IDENTIFIER) && peekNext().type == TOKEN_LBRACE &&
        findClassType(primaryT.value, primaryT.location.source) != unknownType) {
        advance();
        return parseObject(findClassType(primaryT.value, primaryT.location.source), primaryT.location);
    }
    if (matchCurrent(TOKEN_THIS)) return (Node *)newIdentifierNode("this", unknownType, primaryT.location);
    if (matchCurrent(TOKEN_NEW)) {
        ArrayNode *node = newArrayNode(primaryT.location);
        Type *elementType = tokenTypeToType(advance().type);
        node->base.dataType = toArrayType(elementType);
        expect(TOKEN_LBRACKET);
        node->size = parseExpressionPrec(0);
        expect(TOKEN_RBRACKET);
        return (Node *)node;
    }
    if (matchCurrent(TOKEN_LBRACKET)) {
        ArrayNode *node = newArrayNode(primaryT.location);
        if (!isCurrent(TOKEN_RBRACKET)) do {
                node->items = reallocSafe(node->items, (node->itemsCount + 1) * sizeof(Node *));
                node->items[node->itemsCount++] = parseExpressionPrec(0);
            } while (matchCurrent(TOKEN_COMMA));
        expect(TOKEN_RBRACKET);
        return (Node *)node;
    }
    if (isCurrent(TOKEN_IDENTIFIER) && peekNext().type == TOKEN_LPAREN) {
        Token id = advance();
        IdentifierNode *idN = newIdentifierNode(id.value, functionType, id.location);
        advance(); // skip (

        Node **args = NULL;
        int argsCount = 0;
        int capacity = 0;
        if (!isCurrent(TOKEN_RPAREN)) {
            do {
                if (argsCount == capacity) {
                    capacity = capacity ? capacity * 2 : 8;
                    args = reallocSafe(args, capacity * sizeof(Node *));
                }
                args[argsCount++] = parseExpressionPrec(0);
            } while (matchCurrent(TOKEN_COMMA));
        }
        expect(TOKEN_RPAREN);
        return (Node *)newCallNode(idN, argsCount, args, id.location);
    }

    if (matchCurrent(TOKEN_TRUE)) return (Node *)newBooleanNode(true, primaryT.location);
    if (matchCurrent(TOKEN_FALSE)) return (Node *)newBooleanNode(false, primaryT.location);
    if (matchCurrent(TOKEN_STRING)) return (Node *)newStringNode(primaryT.value, primaryT.location);
    if (matchCurrent(TOKEN_NUMBER)) return (Node *)newNumberNode(primaryT.value, primaryT.location);

    if (isCurrent(TOKEN_LPAREN)) {
        advance(); // skip (
        if (isDataType(current().type)) {
            Type *type = tokenTypeToType(advance().type);
            expect(TOKEN_RPAREN);
            return (Node *)newCastNode(type, parseUnary(), primaryT.location);
        }
        Node *expr = parseExpressionPrec(0);
        expect(TOKEN_RPAREN);
        return expr;
    }

    if (isCurrent(TOKEN_IDENTIFIER)) {
        advance();

        return (Node *)newIdentifierNode(primaryT.value, unknownType, primaryT.location);
    }

    diagnosticError(primaryT.location, "Unexpected token %s: expected an expression", tokenName(primaryT.type));
}

Node *parseExpression() {
    return parseExpressionPrec(0);
}
