#pragma once
#include <cstdio>
namespace cordial {
// Immutable process-lifetime diagnostic; not an Android debuggerd layout.
const char* abort_message();
void write_abort_message(FILE* output);
}
