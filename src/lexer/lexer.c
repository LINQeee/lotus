#include "lexer.h"

#include <ctype.h>
#include <stdbool.h>
#include <string.h>

#include "../source.h"
#include "../type_checker/diagnostics.h"
#include "../utils/cutils.h"
#include "source_location.h"

static const char *source;
static size_t position;
static size_t line = 1;
static size_t column = 1;
static SourceFile *currentSource;

typedef struct {
    const char *word;
    TokenKind type;
} Keyword;

static const Keyword KEYWORDS[] = {
    {"import", TOKEN_IMPORT},
    {"export", TOKEN_EXPORT},
    {"from", TOKEN_FROM},
    {"as", TOKEN_AS},
    {"class", TOKEN_CLASS},
    {"this", TOKEN_THIS},
    {"if", TOKEN_IF},
    {"else", TOKEN_ELSE},
    {"while", TOKEN_WHILE},
    {"fn", TOKEN_FUNCTION},
    {"return", TOKEN_RETURN},
    {"continue", TOKEN_CONTINUE},
    {"next", TOKEN_CONTINUE},
    {"break", TOKEN_BREAK},
    {"int", TOKEN_TYPE_INT},
    {"long", TOKEN_TYPE_LONG},
    {"float", TOKEN_TYPE_FLOAT},
    {"double", TOKEN_TYPE_DOUBLE},
    {"bool", TOKEN_TYPE_BOOL},
    {"string", TOKEN_TYPE_STRING},
    {"true", TOKEN_TRUE},
    {"false", TOKEN_FALSE},
    {"for", TOKEN_FOR},
    {"in", TOKEN_IN},
    {"step", TOKEN_STEP},
    {"new", TOKEN_NEW},
};

static char currentChar() {
    return source[position];
}
static char advanceChar() {
    char c = source[position++];

    if (c == '\n') {
        line++;
        column = 1;
    } else {
        column++;
    }

    return c;
}
static bool match(const char *text) {
    const size_t length = strlen(text);
    return strncmp(source + position, text, length) == 0;
}
static void skipWhitespaceAndComments() {
    for (;;) {
        while (isspace((unsigned char)currentChar())) advanceChar();
        if (match("//")) {
            while (currentChar() && currentChar() != '\n') advanceChar();
        } else if (match("/*")) {
            advanceChar();
            advanceChar();
            while (currentChar() && !match("*/")) advanceChar();
            if (!currentChar())
                diagnosticError((SourceLocation){currentSource, line, column, 0}, "Unterminated block comment");
            advanceChar();
            advanceChar();
        } else return;
    }
}

static char *copySource(size_t start, size_t length) {
    char *value = mallocSafe(length + 1);

    memcpy(value, source + start, length);
    value[length] = '\0';

    return value;
}
static Token makeToken(TokenKind type, int length) {
    Token token = {type, copySource(position, length)};

    for (size_t i = 0; i < length; i++) advanceChar();

    return token;
}

static TokenKind getKeywordType(const char *word) {
    for (size_t i = 0; i < sizeof(KEYWORDS) / sizeof(KEYWORDS[0]); i++) {
        if (strcmp(word, KEYWORDS[i].word) == 0) return KEYWORDS[i].type;
    }

    return TOKEN_IDENTIFIER;
}
static Token readIdentifier() {
    size_t start = position;

    while (isalnum((unsigned char)currentChar()) || currentChar() == '_') advanceChar();

    size_t length = position - start;

    char *value = copySource(start, length);

    Token token = {getKeywordType(value), value};
    return token;
}
static Token readNumber() {
    size_t start = position;

    while (isdigit((unsigned char)currentChar())) advanceChar();

    if (currentChar() == '.' && !match("..")) {
        advanceChar();

        while (isdigit((unsigned char)currentChar())) advanceChar();
    }

    if (currentChar() == 'L' || currentChar() == 'l' || currentChar() == 'F' || currentChar() == 'f' ||
        currentChar() == 'D' || currentChar() == 'd') {
        advanceChar();
    }

    size_t length = position - start;

    return (Token){TOKEN_NUMBER, copySource(start, length)};
}
static Token readString(char endSymbol) {
    advanceChar();

    size_t capacity = 16;
    size_t length = 0;

    char *value = mallocSafe(capacity);

    while (currentChar() != endSymbol && currentChar() != '\0') {
        char c = advanceChar();

        if (c == '\\') {
            switch (currentChar()) {
                case 'n':
                    advanceChar();
                    c = '\n';
                    break;
                case 't':
                    advanceChar();
                    c = '\t';
                    break;
                case '\\':
                    advanceChar();
                    c = '\\';
                    break;
                case '\'':
                    if (endSymbol != '\'') break;
                    advanceChar();
                    c = '\'';
                    break;
                case '"':
                    if (endSymbol != '"') break;
                    advanceChar();
                    c = '"';
                    break;
                default: break;
            }
        }

        if (length + 1 >= capacity) {
            capacity *= 2;
            value = reallocSafe(value, capacity);
        }

        value[length++] = c;
    }

    if (currentChar() != endSymbol)
        diagnosticError((SourceLocation){currentSource, line, column, 0}, "Unterminated string literal");
    advanceChar();

    value[length] = '\0';

    return (Token){TOKEN_STRING, value};
}
static Token readSymbol() {
    if (match("..")) return makeToken(TOKEN_RANGE, 2);
    if (match("==")) return makeToken(TOKEN_EQ, 2);
    if (match("!=")) return makeToken(TOKEN_NEQ, 2);
    if (match("<=")) return makeToken(TOKEN_LE, 2);
    if (match(">=")) return makeToken(TOKEN_GE, 2);
    if (match("+=")) return makeToken(TOKEN_EQ_PLUS, 2);
    if (match("-=")) return makeToken(TOKEN_EQ_MINUS, 2);
    if (match("*=")) return makeToken(TOKEN_EQ_STAR, 2);
    if (match("/=")) return makeToken(TOKEN_EQ_SLASH, 2);
    if (match("%=")) return makeToken(TOKEN_EQ_PERCENT, 2);
    if (match("++")) return makeToken(TOKEN_INCREMENT, 2);
    if (match("--")) return makeToken(TOKEN_DECREMENT, 2);
    if (match("**")) return makeToken(TOKEN_DOUBLE_STAR, 2);

    if (match("&&")) return makeToken(TOKEN_AND, 2);
    if (match("||")) return makeToken(TOKEN_OR, 2);

    switch (currentChar()) {
        case '.': return makeToken(TOKEN_DOT, 1);
        case '!': return makeToken(TOKEN_EXCLAMATION, 1);
        case '-': return makeToken(TOKEN_MINUS, 1);
        case '+': return makeToken(TOKEN_PLUS, 1);
        case '*': return makeToken(TOKEN_STAR, 1);
        case '/': return makeToken(TOKEN_SLASH, 1);
        case '%': return makeToken(TOKEN_PERCENT, 1);

        case '(': return makeToken(TOKEN_LPAREN, 1);
        case ')': return makeToken(TOKEN_RPAREN, 1);

        case '{': return makeToken(TOKEN_LBRACE, 1);
        case '}': return makeToken(TOKEN_RBRACE, 1);
        case '[': return makeToken(TOKEN_LBRACKET, 1);
        case ']': return makeToken(TOKEN_RBRACKET, 1);

        case '@': return makeToken(TOKEN_AT, 1);
        case ',': return makeToken(TOKEN_COMMA, 1);
        case '=': return makeToken(TOKEN_EQUAL, 1);
        case '>': return makeToken(TOKEN_GT, 1);
        case '<': return makeToken(TOKEN_LT, 1);
        case ':': return makeToken(TOKEN_COLON, 1);
    }
    diagnosticError((SourceLocation){currentSource, line, column, 1}, "Unknown symbol: %c", currentChar());
}

static Token nextToken() {
    skipWhitespaceAndComments();

    size_t start = position;
    SourceLocation location = {currentSource, line, column, 0};

    char c = currentChar();

    if (c == '\0') return (Token){TOKEN_EOF, .location = location};

    Token token;

    if (isalpha((unsigned char)c) || c == '_') token = readIdentifier();
    else if (isdigit((unsigned char)c)) token = readNumber();
    else if (c == '"' || c == '\'') token = readString(c);
    else token = readSymbol();

    location.length = position - start;
    token.location = location;
    return token;
}

Token *tokenize(SourceFile *file) {
    size_t capacity = 64;
    Token *tokens = mallocSafe(sizeof(Token) * capacity);

    source = file->text;
    position = 0;
    line = 1;
    column = 1;
    currentSource = file;

    Token t;
    size_t pos = 0;
    while ((t = nextToken()).type != TOKEN_EOF) {
        if (pos + 1 >= capacity) {
            capacity *= 2;
            Token *tmp = reallocSafe(tokens, sizeof(Token) * capacity);
            tokens = tmp;
        }

        tokens[pos++] = t;
    }
    tokens[pos] = t;
    return tokens;
}

const char *tokenName(TokenKind type) {
    switch (type) {
        case TOKEN_IMPORT: return "import";
        case TOKEN_EXPORT: return "export";
        case TOKEN_FROM: return "from";
        case TOKEN_AS: return "as";
        case TOKEN_CLASS: return "class";
        case TOKEN_THIS: return "this";
        case TOKEN_IDENTIFIER: return "identifier";
        case TOKEN_NUMBER: return "number";
        case TOKEN_PLUS: return "+";
        case TOKEN_MINUS: return "-";
        case TOKEN_INCREMENT: return "++";
        case TOKEN_DECREMENT: return "--";
        case TOKEN_STAR: return "*";
        case TOKEN_SLASH: return "/";
        case TOKEN_EQUAL: return "=";
        case TOKEN_LPAREN: return "(";
        case TOKEN_RPAREN: return ")";
        case TOKEN_EOF: return "end of file";
        case TOKEN_IF: return "if";
        case TOKEN_ELSE: return "else";
        case TOKEN_GT: return ">";
        case TOKEN_LT: return "<";
        case TOKEN_GE: return ">=";
        case TOKEN_LE: return "<=";
        case TOKEN_EQ: return "==";
        case TOKEN_NEQ: return "!=";
        case TOKEN_AND: return "&&";
        case TOKEN_OR: return "||";
        case TOKEN_LBRACE: return "{";
        case TOKEN_RBRACE: return "}";
        case TOKEN_WHILE: return "while";
        case TOKEN_FOR: return "for";
        case TOKEN_IN: return "in";
        case TOKEN_RANGE: return "..";
        case TOKEN_EXCLAMATION: return "!";
        case TOKEN_STEP: return "step";
        case TOKEN_BREAK: return "break";
        case TOKEN_FUNCTION: return "fn";
        case TOKEN_AT: return "@";
        case TOKEN_CONTINUE: return "continue";
        case TOKEN_RETURN: return "return";
        case TOKEN_STRING: return "string literal";
        case TOKEN_COMMA: return ",";
        case TOKEN_PERCENT: return "%";
        case TOKEN_TYPE_INT: return "int";
        case TOKEN_TYPE_LONG: return "long";
        case TOKEN_TYPE_BOOL: return "bool";
        case TOKEN_TYPE_STRING: return "string";
        case TOKEN_TYPE_FLOAT: return "float";
        case TOKEN_TYPE_DOUBLE: return "double";
        case TOKEN_TRUE: return "true";
        case TOKEN_FALSE: return "false";
        case TOKEN_COLON: return ":";
        case TOKEN_EQ_PLUS: return "+=";
        case TOKEN_EQ_MINUS: return "-=";
        case TOKEN_EQ_STAR: return "*=";
        case TOKEN_EQ_SLASH: return "/=";
        case TOKEN_EQ_PERCENT: return "%=";
        case TOKEN_LBRACKET: return "[";
        case TOKEN_RBRACKET: return "]";
        case TOKEN_DOUBLE_STAR: return "**";
        case TOKEN_NEW: return "new";
        case TOKEN_DOT: return ".";
    }
    return "token";
}
