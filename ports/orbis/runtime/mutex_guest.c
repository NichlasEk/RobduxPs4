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

_Static_assert(sizeof(pthread_cond_t) == 48, "Bionic x86-64 condition");
_Static_assert(_Alignof(pthread_cond_t) == 4, "Bionic condition alignment");
_Static_assert(sizeof(pthread_condattr_t) == 8, "Bionic condition attribute");
static pthread_mutex_t gate = PTHREAD_ERRORCHECK_MUTEX_INITIALIZER_NP;
static struct { uint32_t before; pthread_cond_t cond; uint32_t after; } wake =
    {0x11223344, PTHREAD_COND_INITIALIZER, 0xaabbccdd};
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int waiting, released, completed;
int cordial_condition_basics(void) {
    pthread_condattr_t attr;
    pthread_cond_t dynamic;
    if (pthread_condattr_init(&attr) || pthread_condattr_setclock(&attr, CLOCK_MONOTONIC) ||
        pthread_condattr_setclock(&attr, -1) != EINVAL || pthread_cond_init(&dynamic, &attr) ||
        pthread_condattr_destroy(&attr) || pthread_cond_signal(&dynamic) ||
        pthread_cond_broadcast(&dynamic) || pthread_cond_destroy(&dynamic)) return 1;
    return 0;
}
extern int cordial_probe_clock(int clock, void* result);
int cordial_condition_worker(void) {
    if (pthread_mutex_lock(&gate)) return 1;
    ++waiting;
    if (pthread_cond_signal(&changed)) return 2;
    while (!released) {
        struct timespec deadline;
        if (cordial_probe_clock(CLOCK_REALTIME, &deadline)) return 6;
        deadline.tv_sec += 3;
        if (pthread_cond_timedwait(&wake.cond, &gate, &deadline)) return 3;
        // An errorcheck mutex detects whether wait returned with ownership.
        if (pthread_mutex_lock(&gate) != EDEADLK) return 4;
    }
    ++completed;
    if (pthread_cond_signal(&changed) || pthread_mutex_unlock(&gate)) return 5;
    return 0;
}
int cordial_condition_release(void) {
    if (pthread_mutex_lock(&gate)) return 1;
    while (waiting != 4) if (pthread_cond_wait(&changed, &gate)) return 2;
    // All workers have passed wait registration and released gate atomically.
    if (pthread_cond_destroy(&wake.cond) != EBUSY) return 3;
    released = 1;
    if (pthread_cond_broadcast(&wake.cond)) return 4;
    while (completed != 4) if (pthread_cond_wait(&changed, &gate)) return 5;
    return pthread_mutex_unlock(&gate);
}
int cordial_condition_finish(void) {
    if (completed != 4 || wake.before != 0x11223344 || wake.after != 0xaabbccdd) return 1;
    return pthread_cond_destroy(&wake.cond) || pthread_cond_destroy(&changed) || pthread_mutex_destroy(&gate);
}

int cordial_condition_timed(void) {
    for (int clock = 0; clock <= 1; ++clock) {
        pthread_cond_t cond;
        pthread_condattr_t attr;
        if (pthread_condattr_init(&attr) || pthread_condattr_setclock(&attr, clock) ||
            pthread_cond_init(&cond, &attr) || pthread_condattr_destroy(&attr)) return 1;
        if (pthread_mutex_lock(&gate)) return 2;
        struct timespec bad = {0, 1000000000}, deadline, now;
        if (pthread_cond_timedwait(&cond, &gate, &bad) != EINVAL) return 3;
        if (cordial_probe_clock(clock, &deadline)) return 4;
        deadline.tv_nsec += 20000000;
        if (deadline.tv_nsec >= 1000000000) { ++deadline.tv_sec; deadline.tv_nsec -= 1000000000; }
        // Spurious wakeups are legal; continue to the actual deadline.
        int result;
        do { result = pthread_cond_timedwait(&cond, &gate, &deadline); } while (!result);
        if (result != ETIMEDOUT || cordial_probe_clock(clock, &now)) return 5;
        if (now.tv_sec < deadline.tv_sec || (now.tv_sec == deadline.tv_sec && now.tv_nsec < deadline.tv_nsec)) return 6;
        if (pthread_mutex_lock(&gate) != EDEADLK || pthread_mutex_unlock(&gate)) return 7;
        if (pthread_cond_destroy(&cond)) return 8;
    }
    return 0;
}
