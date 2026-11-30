#include "source.h"
#include "source_location.h"
#include "type_checker/type_checker.h"
#include "type_checker/diagnostics.h"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "parser/parser.h"
#include "utils/cutils.h"
#include <string.h>

int main(int argc, char **argv) {
    assert(argc == 4);
    CompilationContext context = {0};
    if (!strcmp(argv[3], "modules")) {
        SourceFile *entry = compilationLoadModule(&context, argv[1]);
        assert(context.count == (size_t)strtoul(argv[2], NULL, 10));
        assert(compilationLoadModule(&context, argv[1]) == entry);
        printf("files %zu\n", context.count);
        for (size_t i = 0; i < context.count; i++) {
            SourceFile *file = context.files[i];
            assert(file->moduleState == MODULE_LOADED);
            printf("module %s\n", file->path);
            for (size_t j = 0; j < file->program->count; j++) {
                Node *node = file->program->statements[j];
                if (node->type != NODE_IMPORT) continue;
                ImportNode *import = (ImportNode *)node;
                assert(import->module->moduleState == MODULE_LOADED);
                for (size_t k = 0; k < import->nameCount; k++) {
                    assert(import->names[k].declaration->location.source == import->module);
                    printf("import %s as %s\n", import->names[k].name, import->names[k].alias);
                }
            }
            for (size_t j = 0; j < i; j++) assert(strcmp(file->path, context.files[j]->path));
        }
        compilationDestroy(&context);
        return 0;
    }
    SourceFile *first = compilationLoadModule(&context, argv[1]);
    SourceLocation saved = first->tokens[3].location;
    SourceFile *second = compilationLoadModule(&context, argv[2]);
    size_t capacity = strlen(argv[2]) + 32;
    char *path = mallocSafe(capacity);
    for (int i = 0; i < 20; i++) {
        snprintf(path, capacity, "%s.%d.lt", argv[2], i);
        compilationLoadModule(&context, path);
    }
    free(path);
    assert(context.count == 22);
    assert(saved.source == first);
    assert(first->program->base.location.source == first);
    assert(second->program->base.location.source == second);
    assert(compilationLoadModule(&context, argv[1]) == first);
    assert(first->tokens[0].location.line == 1);
    assert(second->tokens[0].location.line == 1);
    if (!strcmp(argv[3], "diagnostic-first")) diagnosticError(saved, "first file marker");
    if (!strcmp(argv[3], "diagnostic-second")) diagnosticError(second->tokens[3].location, "second file marker");
    if (!strcmp(argv[3], "check-first")) {
        TypeChecker *checker = typeCheckerCreate();
        typeCheckerCheckProgram(checker, first->program);
        typeCheckerDestroy(checker);
    } else {
        for (size_t i = 0; i < context.count; i++) {
            TypeChecker *checker = typeCheckerCreate();
            typeCheckerCheckProgram(checker, context.files[i]->program);
            typeCheckerDestroy(checker);
        }
    }
    compilationDestroy(&context);
    assert(context.files == NULL && context.count == 0);
    compilationLoadModule(&context, argv[1]);
    compilationDestroy(&context);
    puts("ok");
    return 0;
}
