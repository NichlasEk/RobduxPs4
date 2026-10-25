// Use real Android NDK types and errno values, not the host's pthread header.
#include <pthread.h>
#include <errno.h>
#include <stdint.h>
_Static_assert(sizeof(pthread_mutex_t) == 40, "Bionic x86-64 mutex");
_Static_assert(_Alignof(pthread_mutex_t) == 4, "Bionic mutex is only 4-byte aligned");
_Static_assert(sizeof(pthread_mutexattr_t) == 8, "Bionic x86-64 attr");
static struct { uint32_t before; pthread_mutex_t mutex; uint32_t after; } normal =
    {0x12345678, PTHREAD_MUTEX_INITIALIZER, 0xabcdef01};
static pthread_mutex_t recursive = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
static pthread_mutex_t checked = PTHREAD_ERRORCHECK_MUTEX_INITIALIZER_NP;
static pthread_mutex_t contended = PTHREAD_MUTEX_INITIALIZER;
static int count;
int cordial_mutex_basics(void) {
    if (pthread_mutex_lock(&normal.mutex) || pthread_mutex_trylock(&normal.mutex) != EBUSY ||
        pthread_mutex_unlock(&normal.mutex)) return 1;
    if (pthread_mutex_lock(&recursive) || pthread_mutex_lock(&recursive) ||
        pthread_mutex_unlock(&recursive) || pthread_mutex_unlock(&recursive)) return 2;
    if (pthread_mutex_lock(&checked) || pthread_mutex_lock(&checked) != EDEADLK ||
        pthread_mutex_unlock(&checked) || pthread_mutex_unlock(&checked) != EPERM) return 3;
    pthread_mutex_t dynamic;
    pthread_mutexattr_t attr;
    if (pthread_mutexattr_init(&attr) || pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE) ||
        pthread_mutex_init(&dynamic, &attr) || pthread_mutexattr_destroy(&attr)) return 4;
    if (pthread_mutex_lock(&dynamic) || pthread_mutex_trylock(&dynamic) ||
        pthread_mutex_unlock(&dynamic) || pthread_mutex_unlock(&dynamic) || pthread_mutex_destroy(&dynamic)) return 5;
    if (pthread_mutex_lock(&checked)) return 7; // Main owns this until finish.
    return normal.before != 0x12345678 || normal.after != 0xabcdef01 ? 6 : 0;
}
int cordial_mutex_increment(void) {
    if (pthread_mutex_unlock(&checked) != EPERM || pthread_mutex_trylock(&checked) != EBUSY) return 3;
    for (int i = 0; i < 1000; ++i) {
        if (pthread_mutex_lock(&contended)) return 1;
        ++count;
        if (pthread_mutex_unlock(&contended)) return 2;
    }
    return 0;
}
int cordial_mutex_finish(void) {
    if (count != 4000 || normal.before != 0x12345678 || normal.after != 0xabcdef01) return 1;
    if (pthread_mutex_unlock(&checked) || pthread_mutex_destroy(&contended)) return 2;
    return pthread_mutex_destroy(&normal.mutex) || pthread_mutex_destroy(&recursive) || pthread_mutex_destroy(&checked);
}
