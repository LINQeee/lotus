#include "parser.h"

#include "../utils/cutils.h"
#include "../source.h"
#include "objects.h"
#include "../lexer/lexer.h"
#include "parser_utils.h"
#include "../type_checker/diagnostics.h"
#include "./parser_statements.h"
#include "llvm/types.h"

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

static ImportNode *parseImport() {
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
        node->names[node->nameCount++] =
            (ImportName){.name = name.value, .alias = alias.value, .location = alias.location};
    } while (matchCurrent(TOKEN_COMMA) && !isCurrent(TOKEN_RBRACE));
    expect(TOKEN_RBRACE);
    expect(TOKEN_FROM);
    Token path = expect(TOKEN_STRING);
    node->path = path.value;
    node->pathLocation = path.location;
    node->tokenEnd = pos;
    return node;
}

void collectImports(SourceFile *file) {
    tokens = file->tokens;
    pos = 0;
    size_t depth = 0;
    while (!isCurrent(TOKEN_EOF)) {
        if (!depth && isCurrent(TOKEN_EXPORT) && peekNext().type != TOKEN_FUNCTION && peekNext().type != TOKEN_CLASS)
            diagnosticError(current().location, "Only functions and classes can be exported");
        if (!depth && isCurrent(TOKEN_IMPORT)) {
            ImportNode *import = parseImport();
            file->imports = reallocSafe(file->imports, (file->importCount + 1) * sizeof(ImportNode *));
            file->imports[file->importCount++] = import;
            continue;
        }
        TokenKind kind = advance().type;
        if (kind == TOKEN_LBRACE || kind == TOKEN_LPAREN || kind == TOKEN_LBRACKET) depth++;
        else if (depth && (kind == TOKEN_RBRACE || kind == TOKEN_RPAREN || kind == TOKEN_RBRACKET)) depth--;
    }
}

static ProgramNode *parseProgram(SourceFile *file) {
    ProgramNode *program = newProgramNode(current().location);
    size_t importIndex = 0;
    while (!isCurrent(TOKEN_EOF)) {
        Node *node;
        if (isCurrent(TOKEN_IMPORT)) {
            ImportNode *import = file->imports[importIndex++];
            pos = import->tokenEnd;
            node = (Node *)import;
        } else if (isCurrent(TOKEN_EXPORT)) {
            advance();
            node = parseStatement();
            if (node->type == NODE_FUNCTION) ((FunctionNode *)node)->exported = true;
            else ((ClassNode *)node)->exported = true;
        } else node = parseStatement();
        programAddStatement(program, node);
    }
    return program;
}

ProgramNode *buildAST(SourceFile *file) {
    pos = 0;
    tokens = file->tokens;
    classes = NULL;
    classCount = 0;
    collectClasses(tokens);
    ProgramNode *program = parseProgram(file);
    appendClassFunctions(program);
    file->classes = classes;
    file->classCount = classCount;
    return program;
}
