#include "log.h"
#include "format.h"
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <unistd.h>

namespace {
std::atomic_flag output_lock = ATOMIC_FLAG_INIT;
int output = STDERR_FILENO;
struct Guard {
    Guard() { while (output_lock.test_and_set(std::memory_order_acquire)) {} }
    ~Guard() { output_lock.clear(std::memory_order_release); }
};
int emit(int buffer, int priority, const char* tag, const char* message) {
    // One local stream preserves the Android buffer id and priority. Bound
    // emitted records; format validation may allocate before reaching this sink.
    char record[4608];
    int n = std::snprintf(record, sizeof(record), "[%d:%d] %.128s: %.4095s\n",
                          buffer, priority, tag ? tag : "(no tag)", message ? message : "(null)");
    if (n < 0 || static_cast<size_t>(n) >= sizeof(record)) return -1;
    Guard guard;
    size_t done = 0;
    while (done < static_cast<size_t>(n)) {
        ssize_t count = write(output, record + done, n - done);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return -1;
        done += count;
    }
    return 1;
}
int log_write(int priority, const char* tag, const char* message) {
    return emit(0, priority, tag, message);
}
int log_buf_write(int buffer, int priority, const char* tag, const char* message) {
    return emit(buffer, priority, tag, message);
}
int log_vprint(int priority, const char* tag, const char* format, va_list args) {
    char message[4096];
    if (!format || cordial::format_vsnprintf(message, sizeof(message), format, args) < 0) return -1;
    return log_write(priority, tag, message);
}
int log_print(int priority, const char* tag, const char* format, ...) {
    va_list args;
    va_start(args, format);
    int result = log_vprint(priority, tag, format, args);
    va_end(args);
    return result;
}
[[noreturn]] void log_assert(const char* condition, const char* tag, const char* format, ...) {
    char message[4096];
    if (format) {
        va_list args;
        va_start(args, format);
        int result = cordial::format_vsnprintf(message, sizeof(message), format, args);
        va_end(args);
        if (result < 0) std::snprintf(message, sizeof(message), "assertion message formatting failed");
    } else {
        std::snprintf(message, sizeof(message), "assertion failed: %s", condition ? condition : "(unknown)");
    }
    log_write(7, tag, message);
    std::abort();
}
}
namespace cordial {
void android_log_descriptor(int fd) { Guard guard; output = fd; }
Symbols log_symbols() {
    return {
        {"__android_log_write", reinterpret_cast<void*>(&log_write)},
        {"__android_log_buf_write", reinterpret_cast<void*>(&log_buf_write)},
        {"__android_log_print", reinterpret_cast<void*>(&log_print)},
        {"__android_log_vprint", reinterpret_cast<void*>(&log_vprint)},
        {"__android_log_assert", reinterpret_cast<void*>(&log_assert)},
    };
}
}
