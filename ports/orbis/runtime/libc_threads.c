#include <string.h>

/* The installed SDK's musl skips allocator/__lock locking when the fourth
 * __libc word (threads_minus_1) is zero. Native scePthreadCreate does not update
 * musl's thread registry: the probe measured zero with four live workers.
 * This private layout is accepted only for the libc.a hash gated by CMake. */
extern unsigned char cordial_libc_state[] __asm__("__libc");

// The SDK link script collects .init_array, not priority-suffixed sections.
__attribute__((constructor)) static void enable_native_thread_locks(void) {
    const int always_lock = 1;
    _Static_assert(sizeof(int) == 4, "pinned musl state layout");
    /* Set once before any worker exists and keep locking enabled even after
     * joins. This is a locking sentinel, not an accurate musl thread count.
     * It does not enable musl thread creation or repair stdio/fenv/TLS APIs. */
    memcpy(cordial_libc_state + 12, &always_lock, sizeof(always_lock));
}
