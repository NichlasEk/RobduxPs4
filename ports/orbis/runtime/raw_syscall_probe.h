#pragma once

#include <cstdio>

namespace cordial {

// Measure the kernel ABI seen by an inlined Android/Linux `syscall`
// instruction. This only issues bounded, read-only/error-path calls and logs
// their raw RAX and carry flag; it does not translate or answer guest calls.
void raw_syscall_probe(FILE* out);

}
