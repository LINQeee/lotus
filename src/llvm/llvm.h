#ifndef LLVM_H
#define LLVM_H
#include <stdbool.h>
// magic number to be honest TODO: dynamic var realloc
#define MAX_VARS 4096
#define MAX_LOOP_DEPTH 256
#define MAX_NATIVE 256

#include "../parser/parser.h"
#include "generator/expression/functions.h"
#include "generator/expression/native_functions.h"
#include "var_manager.h"
#include <llvm-c/Types.h>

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

    LLVMValueRef currentFn;
    const Node *functionBody;

    LLVMValueRef mainFunction;

    LLVMVariable vars[MAX_VARS];
    int varsCount;
    int functionVarsStart;

    LoopContext loops[MAX_LOOP_DEPTH];
    int loopCount;

    LLVMNativeFunction natives[MAX_NATIVE];
    int nativeCount;

    LLVMUserFunction functions[256];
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

int codegenProgram(const ProgramNode *program, bool debug, const char *irPath, const char *outputBuildPath);

void initCodegen();
#endif
