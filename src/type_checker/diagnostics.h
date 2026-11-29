#ifndef DIAGNOSTICS_H
#define DIAGNOSTICS_H

#include "../source_location.h"

_Noreturn void diagnosticError(SourceLocation location, const char *format, ...);

#endif
