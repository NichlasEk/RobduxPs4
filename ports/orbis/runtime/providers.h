#pragma once
#include <string>
#include <cstdio>
#include <cstdint>
#include <unordered_map>
namespace cordial {
using Symbols = std::unordered_map<std::string, void*>;
// Diagnostic stream must outlive all guest workers; nullptr disables tracing.
void trace_large_mappings(FILE* report);
void enable_direct_mappings(bool enabled);
uint64_t direct_mapping_bytes();
Symbols pthread_symbols();
Symbols libc_symbols();
Symbols heap_symbols();
void heap_bookkeeping_report(FILE* report);
Symbols utf8_symbols();
Symbols unicode_symbols();
Symbols binary128_parse_symbols();
Symbols locale_symbols();
Symbols hostname_symbols();
Symbols uname_symbols();
Symbols property_symbols();
Symbols number_symbols();
Symbols ctype_symbols();
Symbols clock_symbols();
Symbols scheduler_symbols();
Symbols semaphore_symbols();
Symbols resolver_symbols();
Symbols addrinfo_symbols();
Symbols socket_symbols();
Symbols message_symbols();
Symbols ioctl_symbols();
Symbols poll_symbols();
Symbols wide_memory_symbols();
Symbols process_control_symbols();
Symbols random_symbols();
long secure_random(void* buffer, size_t length, unsigned flags);
Symbols error_string_symbols();
Symbols calendar_symbols();
Symbols stack_symbols();
Symbols descriptor_symbols();
Symbols realpath_symbols();
Symbols directory_symbols();
Symbols auxiliary_symbols();
Symbols stat_symbols();
Symbols mapping_symbols();
Symbols finalizer_symbols();
Symbols stdio_symbols();
Symbols math_symbols();
// Available only when the native graphics integration is configured.
Symbols gl_symbols();
Symbols egl_symbols();
}
