#include "source.h"

#include <stdlib.h>
#include <string.h>
#include <llvm-c/Core.h>
#include "utils/cutils.h"
#include "parser/objects.h"
#include "parser/parser_utils.h"

SourceFile *compilationLoadSource(CompilationContext *context, const char *path) {
    SourceFile *file = mallocSafe(sizeof(SourceFile));
    *file = (SourceFile){0};
    file->path = mallocSafe(strlen(path) + 1);
    strcpy(file->path, path);
    char *error = NULL;
    if (LLVMCreateMemoryBufferWithContentsOfFile(path, &file->buffer, &error))
        exitWithError("Cannot read '%s': %s", path, error);
    file->text = LLVMGetBufferStart(file->buffer);
    if (memchr(file->text, '\0', LLVMGetBufferSize(file->buffer)))
        exitWithError("Source '%s' contains a null byte", path);
    if (context->count == context->capacity) {
        context->capacity = context->capacity ? context->capacity * 2 : 8;
        context->files = reallocSafe(context->files, context->capacity * sizeof(SourceFile *));
    }
    context->files[context->count++] = file;
    file->tokens = tokenize(file);
    file->program = buildAST(file);
    return file;
}

void compilationDestroy(CompilationContext *context) {
    for (size_t i = 0; i < context->count; i++) {
        SourceFile *file = context->files[i];
        // Nodes can be shared by several AST edges; each allocation is freed exactly once
        for (size_t j = 0; j < file->nodeCount; j++) freeNode(file->nodes[j]);
        free(file->nodes);
        if (classes == file->classes) {
            classes = NULL;
            classCount = 0;
        }
        free(file->classes);
        for (size_t j = 0; file->tokens[j].type != TOKEN_EOF; j++) free(file->tokens[j].value);
        free(file->tokens);
        LLVMDisposeMemoryBuffer(file->buffer);
        free(file->path);
        free(file);
    }
    free(context->files);
    *context = (CompilationContext){0};
}
