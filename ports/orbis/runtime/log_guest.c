#include <android/log.h>
#include <stdarg.h>
#include <stdint.h>
#include <errno.h>
static int vprint(const char* format, ...) {
    va_list args;
    va_start(args, format);
    int result = __android_log_vprint(ANDROID_LOG_WARN, "guest-v", format, args);
    va_end(args);
    return result;
}
int cordial_log_test(void) {
    if (__android_log_write(ANDROID_LOG_INFO, "guest", "literal %s") <= 0) return 1;
    if (__android_log_buf_write(3, ANDROID_LOG_ERROR, "guest-buffer", "buffered") <= 0) return 2;
    if (__android_log_print(ANDROID_LOG_DEBUG, "guest-format", "%s %d %.2f %llx", "value", -17, 1.25, 0x123456789abcdef0ULL) <= 0) return 3;
    if (vprint("%u %.1f %s", 42u, 3.5, "va-list") <= 0) return 4;
    errno=0;
    if(__android_log_print(ANDROID_LOG_INFO,"unsupported","%Lf",1.25L)!=-1||errno!=ENOTSUP)return 5;
    return 0;
}
int cordial_log_worker(int id) {
    for (int i = 0; i < 32; ++i)
        if (__android_log_print(ANDROID_LOG_INFO, "worker", "%d:%d", id, i) <= 0) return 1;
    return 0;
}
void cordial_log_assert_test(int formatted) {
    if (formatted) __android_log_assert("false", "guest-assert", "fatal %d %.1f", 73, 2.5);
    else __android_log_assert("expected-condition", "guest-assert", 0);
}
