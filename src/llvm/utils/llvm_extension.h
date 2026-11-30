#ifndef LLVM_EXTENSION_H
#define LLVM_EXTENSION_H
#include <llvm-c/Types.h>
#include <llvm-c/TargetMachine.h>

#include "../../source.h"
#include "source_location.h"

char *llvmSymbolName(const SourceFile *source, const char *kind, const char *name);
void createMainFunctionAndGenerateCode(const CompilationContext *compilation);

void optimizeCode();
LLVMTargetMachineRef getTargetMachine();

void LLVMMoveBuilderToEnd(LLVMBasicBlockRef block);

LLVMBasicBlockRef LLVMAppendBlock(const char *name);

LLVMValueRef createEntryAlloca(LLVMTypeRef type, const char *name);

void verifyCode();
#endif
