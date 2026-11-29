#include "parser.h"
#include "../utils/cutils.h"
#include "../source.h"
#include "objects.h"
#include "../lexer/lexer.h"
#include "parser_utils.h"

#include "../type_checker/diagnostics.h"
#include "./parser_statements.h"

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
            diagnosticError(token.location, "Expected %s%s%s, got end of file", quote, tokenName(type), quote);
        if (token.type == TOKEN_IDENTIFIER || token.type == TOKEN_NUMBER || token.type == TOKEN_STRING)
            diagnosticError(token.location, "Expected %s%s%s, got %s (%s)", quote, tokenName(type), quote,
                            tokenName(token.type), token.value);
        diagnosticError(token.location, "Expected %s%s%s, got '%s'", quote, tokenName(type), quote,
                        tokenName(token.type));
    }
    return advance();
}

static Node *parseImport() {
    ImportNode *node = newImportNode(expect(TOKEN_IMPORT).location);
    expect(TOKEN_LBRACE);
    size_t capacity = 0;
    do {
        Token name = expect(TOKEN_IDENTIFIER);
        Token alias = matchCurrent(TOKEN_AS) ? expect(TOKEN_IDENTIFIER) : name;
        if (node->nameCount == capacity) {
            capacity = capacity ? capacity * 2 : 4;
            node->names = reallocSafe(node->names, capacity * sizeof(ImportName));
        }
        node->names[node->nameCount++] = (ImportName){name.value, alias.value, name.location};
    } while (matchCurrent(TOKEN_COMMA) && !isCurrent(TOKEN_RBRACE));
    expect(TOKEN_RBRACE);
    expect(TOKEN_FROM);
    Token path = expect(TOKEN_STRING);
    node->path = path.value;
    node->pathLocation = path.location;
    return (Node *)node;
}

static ProgramNode *parseProgram() {
    ProgramNode *program = newProgramNode(current().location);
    while (!isCurrent(TOKEN_EOF))
        programAddStatement(program, isCurrent(TOKEN_IMPORT) ? parseImport() : parseStatement());
    return program;
}

ProgramNode *buildAST(SourceFile *file) {
    pos = 0;
    tokens = file->tokens;
    classes = NULL;
    classCount = 0;
    collectClasses(tokens);
    ProgramNode *program = parseProgram();
    appendClassFunctions(program);
    file->classes = classes;
    file->classCount = classCount;
    return program;
}
