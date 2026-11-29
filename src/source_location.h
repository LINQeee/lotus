#ifndef SOURCE_LOCATION_H
#define SOURCE_LOCATION_H

#include <stddef.h>

typedef struct SourceFile SourceFile;

typedef struct {
    SourceFile *source;
    size_t line;
    size_t column;
    size_t length;
} SourceLocation;

#endif
