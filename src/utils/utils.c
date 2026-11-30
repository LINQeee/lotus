#include "cutils.h"
#include <stdlib.h>
#include <string.h>
// AI  ALERT THIS ENTIRE FILE GENERATES AI, I'm too lazy to change log formatting
#include <stdio.h>
#include <stdbool.h>

#include "../parser/parser.h"
#include "utils.h"
#include "../lexer/lexer.h"
#include "../llvm/types.h"

static void printNode(const Node *node, const char *prefix, bool isLast);

static void printPrefix(const char *prefix, bool isLast) {
    printf("%s%s", prefix, isLast ? "└── " : "├── ");
}

static void makeChildPrefix(const char *prefix, bool isLast, char *result, size_t resultSize) {
    snprintf(result, resultSize, "%s%s", prefix, isLast ? "    " : "│   ");
}

static void printNode(const Node *node, const char *prefix, bool isLast) {
    if (!node) {
        printPrefix(prefix, isLast);
        printf("NULL\n");
        return;
    }

    size_t capacity = strlen(prefix) + 16;
    char *childPrefix = mallocSafe(capacity);
    makeChildPrefix(prefix, isLast, childPrefix, capacity);

    switch (node->type) {
        case NODE_IMPORT: {
            const ImportNode *import = (const ImportNode *)node;
            printPrefix(prefix, isLast);
            printf("Import %s\n", import->path);
            for (size_t i = 0; i < import->nameCount; i++)
                printf("%s  %s as %s\n", childPrefix, import->names[i].name, import->names[i].alias);
            break;
        }
        case NODE_CLASS: {
            const ClassNode *type = (const ClassNode *)node;
            printf("%sClass %s\n", type->exported ? "Export " : "", type->name);
            for (size_t i = 0; i < type->fieldCount; i++) {
                printf("%s  %s: %s\n", childPrefix, type->fields[i].name, typeName(type->fields[i].type));
                if (type->fields[i].defaultValue) printNode(type->fields[i].defaultValue, childPrefix, true);
            }
            break;
        }
        case NODE_OBJECT: {
            const ObjectNode *object = (const ObjectNode *)node;
            printf("Object %s\n", typeName(node->dataType));
            for (size_t i = 0; i < object->count; i++) {
                printf("%s  %s\n", childPrefix, object->names[i]);
                printNode(object->values[i], childPrefix, i + 1 == object->count);
            }
            break;
        }
        case NODE_MEMBER: {
            const MemberNode *member = (const MemberNode *)node;
            printf("Member %s\n", member->name);
            printNode(member->object, childPrefix, !member->value);
            if (member->value) printNode(member->value, childPrefix, true);
            break;
        }
        case NODE_METHOD_CALL:
            printf("Method call\n");
            printNode((Node *)((const MethodCallNode *)node)->call, childPrefix, true);
            break;
        case NODE_ARRAY: {
            const ArrayNode *array = (const ArrayNode *)node;
            printPrefix(prefix, isLast);
            printf("Array (%s)\n", typeName(node->dataType));
            if (array->size) printNode(array->size, childPrefix, true);
            for (size_t i = 0; i < array->itemsCount; i++)
                printNode(array->items[i], childPrefix, i + 1 == array->itemsCount);
            break;
        }
        case NODE_LENGTH: {
            const LengthNode *length = (const LengthNode *)node;
            printPrefix(prefix, isLast);
            printf("Length\n");
            printNode(length->array, childPrefix, true);
            break;
        }
        case NODE_INDEX:
        case NODE_INDEX_ASSIGN: {
            const IndexNode *index = (const IndexNode *)node;
            printPrefix(prefix, isLast);
            if (node->type == NODE_INDEX) printf("Index\n");
            else printf("Index assignment %s\n", tokenName(index->op));
            printNode(index->array, childPrefix, false);
            printNode(index->index, childPrefix, !index->value);
            if (index->value) printNode(index->value, childPrefix, true);
            break;
        }

        case NODE_PROGRAM: {
            const ProgramNode *program = (const ProgramNode *)node;

            printPrefix(prefix, isLast);
            printf("Program [%zu %s]\n", program->count, program->count == 1 ? "statement" : "statements");

            for (size_t i = 0; i < program->count; i++) {
                printNode(program->statements[i], childPrefix, i == program->count - 1);
            }

            break;
        }

        case NODE_DECLARATION: {
            const DeclarationNode *declaration = (const DeclarationNode *)node;

            printPrefix(prefix, isLast);
            printf("Declaration : %s\n", typeName(node->dataType));

            printPrefix(childPrefix, false);
            printf("target:\n");

            printNode((Node *)declaration->target, childPrefix, false);

            printPrefix(childPrefix, true);
            printf("value:\n");

            printNode(declaration->value, childPrefix, true);

            break;
        }

        case NODE_ASSIGN: {
            const AssignmentNode *assignment = (const AssignmentNode *)node;

            printPrefix(prefix, isLast);
            printf("Assignment\n");

            printPrefix(childPrefix, false);
            printf("target:\n");

            printNode((Node *)assignment->target, childPrefix, false);

            printPrefix(childPrefix, true);
            printf("value:\n");

            printNode(assignment->value, childPrefix, true);

            break;
        }

        case NODE_IDENTIFIER: {
            const IdentifierNode *identifier = (const IdentifierNode *)node;

            printPrefix(prefix, isLast);
            printf("Identifier \"%s\" : %s\n", identifier->name, typeName(node->dataType));

            break;
        }

        case NODE_NUMBER: {
            const NumberNode *number = (const NumberNode *)node;

            printPrefix(prefix, isLast);

            switch (node->dataType->kind) {
                case TYPE_I32: printf("Number %d : int\n", number->i32); break;

                case TYPE_I64: printf("Number %lld : long\n", (long long)number->i64); break;

                case TYPE_F32: printf("Number %g : float\n", number->f32); break;

                case TYPE_F64: printf("Number %g : double\n", number->f64); break;

                default: printf("Number : %s\n", typeName(node->dataType)); break;
            }

            break;
        }

        case NODE_STRING: {
            const StringNode *string = (const StringNode *)node;

            printPrefix(prefix, isLast);
            printf("String \"%s\" : string\n", string->value);

            break;
        }

        case NODE_BOOLEAN: {
            const BooleanNode *boolean = (const BooleanNode *)node;

            printPrefix(prefix, isLast);
            printf("Bool \"%s\" : bool\n", boolean->value == 1 ? "true" : "false");

            break;
        }

        case NODE_UNARY: {
            const UnaryNode *unary = (const UnaryNode *)node;
            printPrefix(prefix, isLast);
            printf("%s \"%s\" : %s\n", unary->postfix ? "Postfix" : "Unary", tokenName(unary->op),
                   typeName(node->dataType));
            printNode(unary->operand, childPrefix, true);
            break;
        }

        case NODE_CAST: {
            const CastNode *cast = (const CastNode *)node;
            printPrefix(prefix, isLast);
            printf("Cast : %s\n", typeName(node->dataType));
            printNode(cast->operand, childPrefix, true);
            break;
        }

        case NODE_BINARY: {
            const BinaryNode *binary = (const BinaryNode *)node;

            printPrefix(prefix, isLast);
            printf("Binary \"%s\" : %s\n", tokenName(binary->op), typeName(node->dataType));

            printNode(binary->left, childPrefix, false);
            printNode(binary->right, childPrefix, true);

            break;
        }

        case NODE_IF: {
            const IfNode *ifNode = (const IfNode *)node;

            printPrefix(prefix, isLast);
            printf("If\n");

            printPrefix(childPrefix, ifNode->elseBranch != NULL);
            printf("condition:\n");
            printNode(ifNode->condition, childPrefix, true);

            printPrefix(childPrefix, ifNode->elseBranch != NULL);
            printf("then:\n");
            printNode(ifNode->thenBranch, childPrefix, ifNode->elseBranch == NULL);

            if (ifNode->elseBranch) {
                printPrefix(childPrefix, true);
                printf("else:\n");
                printNode(ifNode->elseBranch, childPrefix, true);
            }

            break;
        }

        case NODE_FOR: {
            const ForNode *cycle = (const ForNode *)node;
            printPrefix(prefix, isLast);
            printf("For %s (%s..%s)\n", cycle->variable->name, cycle->excludeStart ? "!" : "",
                   cycle->excludeEnd ? "!" : "");
            printNode(cycle->start, childPrefix, false);
            if (cycle->end) printNode(cycle->end, childPrefix, false);
            if (cycle->step) printNode(cycle->step, childPrefix, false);
            printNode(cycle->body, childPrefix, true);
            break;
        }

        case NODE_WHILE: {
            const WhileNode *whileNode = (const WhileNode *)node;

            printPrefix(prefix, isLast);
            printf("While\n");

            printPrefix(childPrefix, false);
            printf("condition:\n");
            printNode(whileNode->condition, childPrefix, false);

            printPrefix(childPrefix, true);
            printf("body:\n");
            printNode(whileNode->body, childPrefix, true);

            break;
        }

        case NODE_CALL: {
            const CallNode *call = (const CallNode *)node;

            printPrefix(prefix, isLast);
            printf("Call \"%s\" [%d %s]\n", call->callee->name, call->argumentCount,
                   call->argumentCount == 1 ? "arg" : "args");

            for (int i = 0; i < call->argumentCount; i++) {
                printNode(call->arguments[i], childPrefix, i == call->argumentCount - 1);
            }

            break;
        }

        case NODE_FUNCTION: {
            const FunctionNode *function = (const FunctionNode *)node;

            printPrefix(prefix, isLast);
            printf("%sFunction \"%s\" : %s\n", function->exported ? "Export " : "", function->name,
                   typeName(function->base.dataType));

            if (function->paramCount > 0) {
                printPrefix(childPrefix, false);
                printf("parameters:\n");

                for (int i = 0; i < function->paramCount; i++) {
                    printNode((Node *)function->params[i], childPrefix, i == function->paramCount - 1);
                }
            }

            printPrefix(childPrefix, true);
            printf("body:\n");

            printNode(function->body, childPrefix, true);

            break;
        }

        case NODE_RETURN: {
            const ReturnNode *returnNode = (const ReturnNode *)node;

            printPrefix(prefix, isLast);
            printf("Return\n");

            if (returnNode->value) {
                printNode(returnNode->value, childPrefix, true);
            }

            break;
        }

        case NODE_BREAK: {
            const BreakNode *breakNode = (const BreakNode *)node;

            printPrefix(prefix, isLast);
            printf("Break @%d\n", breakNode->level);

            break;
        }

        case NODE_CONTINUE: {
            const ContinueNode *continueNode = (const ContinueNode *)node;

            printPrefix(prefix, isLast);
            printf("Continue @%d\n", continueNode->level);

            break;
        }

        default:
            printPrefix(prefix, isLast);
            printf("Unknown node type: %d\n", node->type);
            break;
    }
    free(childPrefix);
}

void printAST(const ProgramNode *node) {
    if (!node) {
        printf("AST: NULL\n");
        return;
    }

    printf("AST\n");
    printNode((Node *)node, "", true);
}
