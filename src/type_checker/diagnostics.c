#include "diagnostics.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../source.h"
#include "source_location.h"

static const char *findLineStart(const char *source, size_t targetLine) {
    const char *lineStart = source;
    size_t line = 1;

    while (*lineStart && line < targetLine) {
        if (*lineStart == '\n') line++;

        lineStart++;
    }

    return lineStart;
}

_Noreturn void diagnosticError(SourceLocation location, const char *format, ...) {
    fprintf(stderr, "error: ");

    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);

    fprintf(stderr, "\n --> %s:%zu:%zu\n", location.source->path, location.line, location.column);

    if (!location.source->text) exit(EXIT_FAILURE);
    const char *line = findLineStart(location.source->text, location.line);
    size_t length = strcspn(line, "\n");
    if (length && line[length - 1] == '\r') length--;

    int width = fprintf(stderr, "%zu", location.line);
    fputs(" | ", stderr);
    fwrite(line, 1, length, stderr);
    fprintf(stderr, "\n%*s | ", width, "");

    size_t offset = location.column - 1;
    if (offset > length) offset = length;
    for (size_t i = 0; i < offset; i++) fputc(line[i] == '\t' ? '\t' : ' ', stderr);

    size_t marked = location.length;
    if (marked > length - offset) marked = length - offset;
    fputc('^', stderr);
    for (size_t i = 1; i < marked; i++) fputc('^', stderr);
    fputc('\n', stderr);
    exit(EXIT_FAILURE);
}
