#include "source.h"
#include "source_location.h"
#include "type_checker/type_checker.h"
#include "type_checker/diagnostics.h"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    assert(argc == 4);
    CompilationContext context = {0};
    SourceFile *first = compilationLoadSource(&context, argv[1]);
    SourceLocation saved = first->tokens[3].location;
    SourceFile *second = compilationLoadSource(&context, argv[2]);
    for (int i = 0; i < 20; i++) compilationLoadSource(&context, argv[2]);
    assert(saved.source == first);
    assert(first->program->base.location.source == first);
    assert(second->program->base.location.source == second);
    assert(strcmp(first->path, argv[1]) == 0);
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
    compilationLoadSource(&context, argv[1]);
    compilationDestroy(&context);
    puts("ok");
    return 0;
}
