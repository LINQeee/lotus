#include "source.h"

#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <stdbool.h>
#ifdef _WIN32
#include <windows.h>
#include <wchar.h>
#endif
#include <string.h>
#include <llvm-c/Core.h>

#include "type_checker/diagnostics.h"
#include "utils/cutils.h"
#include "parser/objects.h"
#include "parser/parser_utils.h"

static _Noreturn void pathError(const char *path, SourceLocation location) {
#ifdef _WIN32
    if (location.source) diagnosticError(location, "Cannot import '%s': Windows error %lu", path, GetLastError());
    exitWithError("Cannot read '%s': Windows error %lu", path, GetLastError());
#else
    if (location.source) diagnosticError(location, "Cannot import '%s': %s", path, strerror(errno));
    exitWithError("Cannot read '%s': %s", path, strerror(errno));
#endif
}

static char *canonicalPath(const char *path, SourceLocation location) {
#ifdef _WIN32
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (!length) pathError(path, location);
    wchar_t *wide = mallocSafe(length * sizeof(wchar_t));
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, length)) pathError(path, location);
    if (!wcsncmp(wide, L"\\\\?\\UNC\\", 8)) {
        memmove(wide + 2, wide + 8, (wcslen(wide + 8) + 1) * sizeof(wchar_t));
        wide[0] = wide[1] = L'\\';
    } else if (!wcsncmp(wide, L"\\\\?\\", 4)) memmove(wide, wide + 4, (wcslen(wide + 4) + 1) * sizeof(wchar_t));
    // Normalize separators and dot segments before using the extended path namespace
    DWORD fullLength = GetFullPathNameW(wide, 0, NULL, NULL);
    if (!fullLength) pathError(path, location);
    wchar_t *full = mallocSafe(fullLength * sizeof(wchar_t));
    DWORD fullWritten = GetFullPathNameW(wide, fullLength, full, NULL);
    if (!fullWritten || fullWritten >= fullLength) pathError(path, location);
    free(wide);
    bool unc = full[0] == L'\\' && full[1] == L'\\';
    wide = mallocSafe((fullLength + 6) * sizeof(wchar_t));
    wcscpy(wide, unc ? L"\\\\?\\UNC\\" : L"\\\\?\\");
    wcscat(wide, full + (unc ? 2 : 0));
    free(full);
    HANDLE file = CreateFileW(wide, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                              FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (file == INVALID_HANDLE_VALUE) pathError(path, location);
    free(wide);
    DWORD capacity = GetFinalPathNameByHandleW(file, NULL, 0, FILE_NAME_NORMALIZED);
    if (!capacity) pathError(path, location);
    wide = mallocSafe(capacity * sizeof(wchar_t));
    DWORD written = GetFinalPathNameByHandleW(file, wide, capacity, FILE_NAME_NORMALIZED);
    if (!written || written >= capacity) pathError(path, location);
    CloseHandle(file);
    length = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
    if (!length) pathError(path, location);
    char *result = mallocSafe(length);
    if (!WideCharToMultiByte(CP_UTF8, 0, wide, -1, result, length, NULL, NULL)) pathError(path, location);
    free(wide);
    // Keep ordinary absolute paths for diagnostics and subsequent relative imports
    if (!strncmp(result, "\\\\?\\UNC\\", 8)) {
        memmove(result + 2, result + 8, strlen(result + 8) + 1);
        result[0] = result[1] = '\\';
    } else if (!strncmp(result, "\\\\?\\", 4)) memmove(result, result + 4, strlen(result + 4) + 1);
    return result;
#else
    char *result = realpath(path, NULL);
    if (!result) pathError(path, location);
    return result;
#endif
}

static SourceFile *loadSource(CompilationContext *context, const char *path, SourceLocation location) {
    char *resolved = canonicalPath(path, location);
    for (size_t i = 0; i < context->count; i++) {
#ifdef _WIN32
        bool same = _stricmp(context->files[i]->path, resolved) == 0;
#else
        bool same = strcmp(context->files[i]->path, resolved) == 0;
#endif
        if (same) {
            free(resolved);
            return context->files[i];
        }
    }
    SourceFile *file = mallocSafe(sizeof(SourceFile));
    *file = (SourceFile){.moduleId = context->count, .path = resolved};
    char *error = NULL;
    if (LLVMCreateMemoryBufferWithContentsOfFile(resolved, &file->buffer, &error)) {
        if (location.source) diagnosticError(location, "Cannot import '%s': %s", path, error);
        exitWithError("Cannot read '%s': %s", path, error);
    }
    file->text = LLVMGetBufferStart(file->buffer);
    if (memchr(file->text, '\0', LLVMGetBufferSize(file->buffer))) {
        if (location.source) diagnosticError(location, "Source '%s' contains a null byte", resolved);
        exitWithError("Source '%s' contains a null byte", path);
    }
    if (context->count == context->capacity) {
        context->capacity = context->capacity ? context->capacity * 2 : 8;
        context->files = reallocSafe(context->files, context->capacity * sizeof(SourceFile *));
    }
    context->files[context->count++] = file;
    file->tokens = tokenize(file);
    collectImports(file);
    return file;
}

SourceFile *compilationLoadSource(CompilationContext *context, const char *path) {
    return loadSource(context, path, (SourceLocation){0});
}

typedef struct ModuleFrame {
    SourceFile *file;
    ImportNode *via;
    struct ModuleFrame *parent;
} ModuleFrame;

static size_t describeImport(char *buffer, size_t capacity, const ImportNode *import) {
    SourceLocation location = import->pathLocation;
    return snprintf(buffer, capacity, "  %s:%zu:%zu -> %s\n", location.source->path, location.line, location.column,
                    import->module->path);
}

static _Noreturn void importCycle(ImportNode *closing, ModuleFrame *frame) {
    size_t count = 1;
    for (ModuleFrame *current = frame; current->file != closing->module; current = current->parent) count++;
    ImportNode **chain = mallocSafe(count * sizeof(ImportNode *));
    chain[count - 1] = closing;
    for (size_t i = count - 1; i > 0; i--, frame = frame->parent) chain[i - 1] = frame->via;
    size_t capacity = 1;
    for (size_t i = 0; i < count; i++) capacity += describeImport(NULL, 0, chain[i]);
    char *description = mallocSafe(capacity);
    size_t length = 0;
    for (size_t i = 0; i < count; i++) length += describeImport(description + length, capacity - length, chain[i]);
    free(chain);
    diagnosticError(closing->pathLocation, "Import cycle:\n%s", description);
}

static char *importPath(const ImportNode *import) {
    const char *path = import->path;
    size_t length = strlen(path);
    if (strncmp(path, "./", 2) && strncmp(path, "../", 3))
        diagnosticError(import->pathLocation, "Import paths must start with './' or '../'");
    if (length < 3 || strcmp(path + length - 3, ".lt"))
        diagnosticError(import->pathLocation, "Import paths must name a .lt file");
    const char *parent = import->base.location.source->path;
    const char *separator = strrchr(parent, '/');
#ifdef _WIN32
    const char *backslash = strrchr(parent, '\\');
    if (backslash && (!separator || backslash > separator)) separator = backslash;
#endif
    size_t prefix = separator - parent + 1;
    char *result = mallocSafe(prefix + length + 1);
    memcpy(result, parent, prefix);
    memcpy(result + prefix, path, length + 1);
    return result;
}

static ModuleSymbol *findSymbol(const SourceFile *file, const char *name) {
    for (size_t i = 0; i < file->symbolCount; i++)
        if (!strcmp(file->symbols[i].name, name)) return &file->symbols[i];
    return NULL;
}

static void bindImports(SourceFile *file) {
    for (size_t i = 0; i < file->importCount; i++) {
        ImportNode *import = file->imports[i];
        for (size_t j = 0; j < import->nameCount; j++) {
            ImportName *binding = &import->names[j];
            for (size_t k = 0; k <= i; k++) {
                ImportNode *previous = file->imports[k];
                size_t count = k == i ? j : previous->nameCount;
                for (size_t n = 0; n < count; n++)
                    if (!strcmp(previous->names[n].alias, binding->alias))
                        diagnosticError(binding->location, "imported name '%s' is already declared", binding->alias);
            }
            ModuleSymbol *symbol = findSymbol(import->module, binding->name);
            if (!symbol)
                diagnosticError(binding->location, "module '%s' has no declaration '%s'", import->path, binding->name);
            if (!symbol->exported)
                diagnosticError(binding->location, "'%s' is not exported by '%s'", binding->name, import->path);
            binding->declaration = symbol->declaration;
        }
    }
}

static void registerDeclarations(SourceFile *file) {
    for (size_t i = 0; i < file->program->count; i++) {
        Node *node = file->program->statements[i];
        const char *name;
        bool exported = false;
        const char *kind;
        switch (node->type) {
            case NODE_FUNCTION: {
                FunctionNode *function = (FunctionNode *)node;
                name = function->name;
                if (strchr(name, '.')) continue; // Methods and default initializers are not module names
                exported = function->exported;
                kind = "function";
                break;
            }
            case NODE_CLASS:
                name = ((ClassNode *)node)->name;
                exported = ((ClassNode *)node)->exported;
                kind = "class";
                break;
            case NODE_DECLARATION:
                name = ((DeclarationNode *)node)->target->name;
                kind = "variable";
                break;
            default: continue;
        }
        if (findSymbol(file, name)) diagnosticError(node->location, "%s '%s' is already declared", kind, name);
        for (size_t j = 0; j < file->importCount; j++) {
            ImportNode *import = file->imports[j];
            for (size_t k = 0; k < import->nameCount; k++)
                if (!strcmp(import->names[k].alias, name))
                    diagnosticError(node->location, "name '%s' conflicts with an import", name);
        }
        file->symbols = reallocSafe(file->symbols, (file->symbolCount + 1) * sizeof(ModuleSymbol));
        file->symbols[file->symbolCount++] = (ModuleSymbol){name, node, exported};
    }
}

static void loadModule(CompilationContext *context, SourceFile *file, ImportNode *via, ModuleFrame *parent) {
    if (file->moduleState == MODULE_LOADED) return;
    file->moduleState = MODULE_LOADING;
    ModuleFrame frame = {file, via, parent};
    for (size_t i = 0; i < file->importCount; i++) {
        ImportNode *import = file->imports[i];
        char *path = importPath(import);
        import->module = loadSource(context, path, import->pathLocation);
        free(path);
        if (import->module->moduleState == MODULE_LOADING) importCycle(import, &frame);
        loadModule(context, import->module, import, &frame);
    }
    bindImports(file);
    file->program = buildAST(file);
    registerDeclarations(file);
    file->moduleState = MODULE_LOADED;
}

SourceFile *compilationLoadModule(CompilationContext *context, const char *path) {
    SourceFile *file = compilationLoadSource(context, path);
    loadModule(context, file, NULL, NULL);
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
        free(file->imports);
        free(file->symbols);
        for (size_t j = 0; file->tokens[j].type != TOKEN_EOF; j++) free(file->tokens[j].value);
        free(file->tokens);
        LLVMDisposeMemoryBuffer(file->buffer);
        free(file->path);
        free(file);
    }
    free(context->files);
    *context = (CompilationContext){0};
}
