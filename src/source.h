#ifndef SOURCE_H
#define SOURCE_H

#include <stddef.h>
#include <llvm-c/Types.h>
#include <stdbool.h>

#include "source_location.h"
#include "parser/parser.h"
#include "lexer/lexer.h"
#include "llvm/types.h"

typedef enum {
    MODULE_UNVISITED,
    MODULE_LOADING,
    MODULE_LOADED
} ModuleState;

typedef struct {
    const char *name;
    Node *declaration;
    bool exported;
} ModuleSymbol;

struct SourceFile {
    size_t moduleId;
    char *path;
    const char *text;
    LLVMMemoryBufferRef buffer;
    Token *tokens;
    ProgramNode *program;
    ClassNode **classes;
    size_t classCount;
    Node **nodes;
    size_t nodeCount;
    size_t nodeCapacity;
    ModuleState moduleState;
    ImportNode **imports;
    size_t importCount;
    ModuleSymbol *symbols;
    size_t symbolCount;
};

typedef struct {
    SourceFile **files;
    size_t count;
    size_t capacity;
} CompilationContext;

SourceFile *compilationLoadSource(CompilationContext *context, const char *path);
SourceFile *compilationLoadModule(CompilationContext *context, const char *path);
void compilationDestroy(CompilationContext *context);

#endif
