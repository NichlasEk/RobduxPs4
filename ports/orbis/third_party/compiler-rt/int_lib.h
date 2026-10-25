/* Local POSIX-only adapter for the unmodified LLVM emutls source. */
#ifndef CORDIAL_EMUTLS_INT_LIB_H
#define CORDIAL_EMUTLS_INT_LIB_H
#include <stdbool.h>
#define COMPILE_TIME_ASSERT(expression) _Static_assert(expression, #expression)
#endif
