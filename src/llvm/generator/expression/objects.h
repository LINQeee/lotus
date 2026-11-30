#ifndef OBJECT_GENERATOR_H
#define OBJECT_GENERATOR_H
#include <llvm-c/Types.h>
#include <stdbool.h>

#include "../../types.h"
#include "../../../parser/parser.h"
#include "../../../source.h"

void prepareObjectCodegen(const CompilationContext *compilation);
void freeObjectCodegen();
void retainObject(Type *type, LLVMValueRef value);
void releaseObject(Type *type, LLVMValueRef value);
bool canStackAllocateObject(const DeclarationNode *node, const Node *body);
LLVMValueRef generateObject(const ObjectNode *node, bool local);
LLVMValueRef generateFieldAddress(const MemberNode *node, LLVMValueRef object);
LLVMValueRef generateMember(const MemberNode *node);
#endif
