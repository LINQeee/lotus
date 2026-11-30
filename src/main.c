#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#include "source.h"
#include "type_checker/diagnostics.h"
#include "native_loader/native_loader.h"
#include "parser/parser.h"
#include "type_checker/type_checker.h"
#include "utils/utils.h"
#include "utils/cutils.h"
#include "llvm/llvm.h"
#include "cli/project.h"
#include "source_location.h"

#ifdef _WIN32
#define EXECUTABLE_SUFFIX ".exe"
#else
#define EXECUTABLE_SUFFIX ".out"
#endif

typedef struct {
    const char *file, *libs, *irPath;
    const char *projectName, *projectPath;
    bool check, debug, build, help;
} Options;

static void printHelp() {
    puts("Usage: lotus [run|build|check] [options] FILE\n"
         "       lotus new NAME PATH\n"
         "\n"
         "  run              Execute through JIT (default)\n"
         "  build            Build FILE" EXECUTABLE_SUFFIX " without executing\n"
         "  check            Parse and type-check without execution\n"
         "  new NAME PATH    Create PATH/NAME with a starter main.lt\n"
         "  --libs DIR       Native library directory (overrides LOTUS_LIBS)\n"
         "  --debug          Print AST, IR and execution timing\n"
         "  --emit-ir FILE   Save optimized LLVM IR\n"
         "  -h, --help       Show this help");
}

static Options parseArgs(int argc, char **argv) {
    Options options = {.libs = getenv("LOTUS_LIBS")};
    if (argc > 1 && !strcmp(argv[1], "new")) {
        if (argc == 3 && (!strcmp(argv[2], "--help") || !strcmp(argv[2], "-h"))) {
            options.help = true;
            return options;
        }
        if (argc != 4) exitWithError("Usage: lotus new NAME PATH");
        options.projectName = argv[2];
        options.projectPath = argv[3];
        return options;
    }
    int first = 1;
    if (argc > 1 && (!strcmp(argv[1], "run") || !strcmp(argv[1], "build") || !strcmp(argv[1], "check"))) {
        options.check = !strcmp(argv[1], "check");
        options.build = !strcmp(argv[1], "build");
        first++;
    }
    for (int i = first; i < argc; i++) {
        const char *arg = argv[i];
        if (!strcmp(arg, "--help") || !strcmp(arg, "-h")) {
            options.help = true;
            return options;
        }
        if (!strcmp(arg, "--debug")) options.debug = true;
        else if (!strcmp(arg, "--libs") || !strcmp(arg, "--emit-ir")) {
            if (++i == argc) exitWithError("Missing value for %s", arg);
            if (!strcmp(arg, "--libs")) options.libs = argv[i];
            else options.irPath = argv[i];
        } else if (arg[0] == '-') exitWithError("Unknown option: %s", arg);
        else if (options.file) exitWithError("Expected one source file, got '%s'", arg);
        else options.file = arg;
    }
    if (options.check && options.irPath) exitWithError("--emit-ir requires run or build");
    return options;
}

int main(int argc, char **argv) {
    Options options = parseArgs(argc, argv);
    if (options.projectName) {
        createProject(options.projectName, options.projectPath);
        return 0;
    }
    if (options.help || !options.file) {
        printHelp();
        return options.help ? 0 : 1;
    }
    CompilationContext compilation = {0};
    SourceFile *source = compilationLoadModule(&compilation, options.file);
    ProgramNode *program = source->program;
    initCodegen();
    loadNativeLibraries(options.libs ? options.libs : LOTUS_RUNTIME_DIR);
    typeCheckerCheckCompilation(&compilation);
    if (!options.check && source->importCount)
        diagnosticError(source->imports[0]->base.location, "Module execution is not implemented yet");
    if (options.debug) printAST(program);
    char *outputBuildPath = NULL;
    if (options.build) {
        outputBuildPath = mallocSafe(strlen(options.file) + sizeof(EXECUTABLE_SUFFIX));
        sprintf(outputBuildPath, "%s%s", options.file, EXECUTABLE_SUFFIX);
    }
    int result = options.check ? 0 : codegenProgram(program, options.debug, options.irPath, outputBuildPath);
    freeCodegenTables();
    free(outputBuildPath);
    compilationDestroy(&compilation);
    return result;
}
