#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "../type_checker/diagnostics.h"
#include "objects.h"
#include "../source.h"
#include "parser_utils.h"
#include "parser_expressions.h"
#include "parser_statements.h"
#include "../utils/cutils.h"
#include "../lexer/lexer.h"
#include "../llvm/types.h"
#include "parser/parser.h"

ClassNode **classes;
size_t classCount;

bool isClassType(Type *type) {
    return type->kind == TYPE_CLASS;
}
ClassNode *getClass(Type *type) {
    return type->classNode;
}
Type *findClassType(const char *name, const SourceFile *file) {
    for (size_t i = 0; i < classCount; i++)
        if (!strcmp(classes[i]->name, name)) return &classes[i]->type;
    for (size_t i = 0; i < file->importCount; i++) {
        ImportNode *import = file->imports[i];
        for (size_t j = 0; j < import->nameCount; j++) {
            ImportName *binding = &import->names[j];
            if (!strcmp(binding->alias, name) && binding->declaration->type == NODE_CLASS)
                return &((ClassNode *)binding->declaration)->type;
        }
    }
    return unknownType;
}
void collectClasses(const Token *tokens) {
    for (size_t i = 0; tokens[i].type != TOKEN_EOF; i++) {
        if (tokens[i].type != TOKEN_CLASS || tokens[i + 1].type != TOKEN_IDENTIFIER) continue;
        bool found = false;
        for (size_t j = 0; j < classCount; j++)
            if (!strcmp(classes[j]->name, tokens[i + 1].value)) found = true;
        if (found) continue;
        ClassNode *type = newClassNode(tokens[i + 1].value, tokens[i].location);
        classes = reallocSafe(classes, (classCount + 1) * sizeof(ClassNode *));
        classes[classCount++] = type;
    }
}
Node *parseClassDeclaration() {
    expect(TOKEN_CLASS);
    Token name = expect(TOKEN_IDENTIFIER);
    ClassNode *type = getClass(findClassType(name.value, name.location.source));
    if (type->defined) diagnosticError(name.location, "Class '%s' is already declared", name.value);
    type->defined = true;
    expect(TOKEN_LBRACE);
    while (!isCurrent(TOKEN_RBRACE) && !isCurrent(TOKEN_EOF)) {
        if (isCurrent(TOKEN_FUNCTION)) {
            FunctionNode *method = (FunctionNode *)parseStatement();
            method->params = reallocSafe(method->params, (method->paramCount + 1) * sizeof(IdentifierNode *));
            memmove(method->params + 1, method->params, method->paramCount * sizeof(IdentifierNode *));
            method->params[0] = newIdentifierNode("this", type->base.dataType, method->base.location);
            method->paramCount++;
            type->methods = reallocSafe(type->methods, (type->methodCount + 1) * sizeof(FunctionNode *));
            type->methods[type->methodCount++] = method;
        } else {
            Type *fieldType = parseType();
            Token field = expect(TOKEN_IDENTIFIER);
            Node *value = matchCurrent(TOKEN_EQUAL) ? parseExpression() : NULL;
            type->fields = reallocSafe(type->fields, (type->fieldCount + 1) * sizeof(ClassField));
            type->fields[type->fieldCount++] = (ClassField){field.value, fieldType, value, NULL, field.location};
        }
    }
    expect(TOKEN_RBRACE);
    return (Node *)type;
}
Node *parseObject(Type *type, SourceLocation location) {
    expect(TOKEN_LBRACE);
    ObjectNode *node = newObjectNode(type, location);
    while (!isCurrent(TOKEN_RBRACE)) {
        Token field = expect(TOKEN_IDENTIFIER);
        expect(TOKEN_COLON);
        Node *value = parseExpression();
        node->names = reallocSafe(node->names, (node->count + 1) * sizeof(char *));
        node->values = reallocSafe(node->values, (node->count + 1) * sizeof(Node *));
        node->indices = reallocSafe(node->indices, (node->count + 1) * sizeof(size_t));
        node->names[node->count] = field.value;
        node->values[node->count++] = value;
        if (!matchCurrent(TOKEN_COMMA)) break;
    }
    expect(TOKEN_RBRACE);
    return (Node *)node;
}
void appendClassFunctions(ProgramNode *program) {
    for (size_t i = 0; i < classCount; i++) {
        ClassNode *type = classes[i];
        for (size_t j = 0; j < type->methodCount; j++) {
            FunctionNode *method = type->methods[j];
            size_t length = strlen(type->name) + strlen(method->name) + 2;
            char *name = mallocSafe(length);
            snprintf(name, length, "%s.%s", type->name, method->name);
            free(method->name);
            method->name = name;
            programAddStatement(program, (Node *)method);
        }
        for (size_t j = 0; j < type->fieldCount; j++) {
            ClassField *field = &type->fields[j];
            if (!field->defaultValue) continue;
            size_t length = snprintf(NULL, 0, "$default.%zu.%zu", i, j) + 1;
            char *name = mallocSafe(length);
            snprintf(name, length, "$default.%zu.%zu", i, j);
            field->initializer = newFunctionNode(name, field->type, field->location);
            free(name);
            field->initializer->paramCount = 0;
            field->initializer->params = NULL;
            field->initializer->body = (Node *)newReturnNode(field->defaultValue, field->location);
            programAddStatement(program, (Node *)field->initializer);
        }
    }
}
