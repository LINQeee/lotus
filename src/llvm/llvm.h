#ifndef LLVM_H
#define LLVM_H
#include <stdbool.h>
#include <llvm-c/Types.h>

#include "../parser/parser.h"
#include "../source.h"
#include "generator/expression/functions.h"
#include "generator/expression/native_functions.h"
#include "var_manager.h"
#include "source_location.h"

typedef struct {
    LLVMBasicBlockRef continueBlock;
    LLVMBasicBlockRef breakBlock;
    int varsStart;
} LoopContext;

typedef struct {
    LLVMContextRef context;
    LLVMModuleRef module;
    LLVMBuilderRef builder;
    LLVMBuilderRef allocaBuilder;
    LLVMBasicBlockRef currentAllocaBlock;
    LLVMBasicBlockRef currentBlock;

    SourceFile *source;
    LLVMValueRef currentFn;
    const Node *functionBody;

    LLVMValueRef mainFunction;

    LLVMVariable *vars;
    int varsCapacity;
    int varsCount;
    int functionVarsStart;

    LoopContext *loops;
    int loopsCapacity;
    int loopCount;

    LLVMNativeFunction *natives;
    int nativesCapacity;
    int nativeCount;

    LLVMUserFunction *functions;
    int functionsCapacity;
    int functionCount;

    LLVMTypeRef i64Type;
    LLVMTypeRef i32Type;
    LLVMTypeRef boolType;
    LLVMTypeRef f32Type;
    LLVMTypeRef f64Type;
    LLVMTypeRef voidType;
    LLVMTypeRef i8Type;
    LLVMTypeRef stringType;
} Codegen;

extern Codegen *cg;

int codegenProject(const CompilationContext *compilation, bool debug, const char *irPath, const char *outputBuildPath);

void initCodegen();
void freeCodegenTables();
#endif
