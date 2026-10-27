#pragma once
#include <cstdio>
namespace cordial {
// Optional diagnostics. Caller must keep the stream alive through process exit.
void set_finalizer_trace(FILE* stream);
}
