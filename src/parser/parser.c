#include "parser.h"
#include "objects.h"
#include "../lexer/lexer.h"
#include "parser_utils.h"

#include "../type_checker/diagnostics.h"
#include "./parser_statements.h"

const char *parserSource;
static const Token *tokens;
static size_t pos = 0;

Token current() {
    return tokens[pos];
}
Token advance() {
    return tokens[pos++];
}
Token previous() {
    return tokens[pos - 1];
}
Token peekNext() {
    return tokens[pos + 1];
}
bool isCurrent(TokenKind type) {
    return current().type == type;
}
bool matchCurrent(TokenKind type) {
    if (!isCurrent(type)) return false;

    advance();
    return true;
}
Token expect(TokenKind type) {
    if (!isCurrent(type)) {
        Token token = current();
        const char *quote = type == TOKEN_IDENTIFIER || type == TOKEN_EOF ? "" : "'";
        if (token.type == TOKEN_EOF)
            diagnosticError(parserSource, token.location, "Expected %s%s%s, got end of file", quote, tokenName(type),
                            quote);
        if (token.type == TOKEN_IDENTIFIER || token.type == TOKEN_NUMBER || token.type == TOKEN_STRING)
            diagnosticError(parserSource, token.location, "Expected %s%s%s, got %s (%s)", quote, tokenName(type), quote,
                            tokenName(token.type), token.value);
        diagnosticError(parserSource, token.location, "Expected %s%s%s, got '%s'", quote, tokenName(type), quote,
                        tokenName(token.type));
    }
    return advance();
}

static ProgramNode *parseProgram() {
    ProgramNode *program = newProgramNode();
    while (!isCurrent(TOKEN_EOF)) programAddStatement(program, parseStatement());
    return program;
}

ProgramNode *buildAST(const Token *tokensToParse, const char *source) {
    parserSource = source;
    pos = 0;
    tokens = tokensToParse;
    collectClasses(tokens);
    ProgramNode *program = parseProgram();
    appendClassFunctions(program);
    return program;
}
