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

_Static_assert(sizeof(pthread_once_t) == 4, "Bionic once size");
_Static_assert(sizeof(pthread_key_t) == 4, "Bionic key size");
static struct { uint32_t before; pthread_once_t value; uint32_t after; } once =
    {0x13572468, PTHREAD_ONCE_INIT, 0x24681357};
static pthread_key_t key;
static int once_count, key_status, published;
static int destructor_count, destructor_error;
static void key_destructor(void* value) {
    // Key values must already be cleared when the destructor starts. Re-arm
    // once to exercise repeated destructor rounds and guest callback reentry.
    if (pthread_getspecific(key)) __atomic_store_n(&destructor_error, 1, __ATOMIC_RELAXED);
    __atomic_add_fetch(&destructor_count, 1, __ATOMIC_RELAXED);
    if ((uintptr_t)value == 1 && pthread_setspecific(key, (void*)(uintptr_t)2))
        __atomic_store_n(&destructor_error, 1, __ATOMIC_RELAXED);
}
static void initialise_key(void) {
    __atomic_add_fetch(&once_count, 1, __ATOMIC_RELAXED);
    key_status = pthread_key_create(&key, key_destructor);
    published = 0x1234;
}
int cordial_key_worker(void) {
    for (int i = 0; i < 100; ++i) {
        if (pthread_once(&once.value, initialise_key) || key_status || published != 0x1234) return 1;
    }
    if (pthread_getspecific(key)) return 2;
    if (pthread_setspecific(key, (void*)(uintptr_t)1) || pthread_getspecific(key) != (void*)(uintptr_t)1) return 3;
    return 0;
}
int cordial_key_finish(void) {
    if (once_count != 1 || published != 0x1234 || destructor_count != 8 || destructor_error) return 1;
    if (once.before != 0x13572468 || once.after != 0x24681357 || pthread_getspecific(key)) return 2;
    if (pthread_setspecific(key, (void*)(uintptr_t)3) || pthread_key_delete(key)) return 3;
    // Deleting a key does not call its destructor and stale IDs must be refused.
    if (destructor_count != 8 || pthread_key_delete(key) != EINVAL ||
        pthread_setspecific(key, (void*)(uintptr_t)1) != EINVAL || pthread_getspecific(key)) return 4;
    return 0;
}

_Static_assert(sizeof(pthread_attr_t) == 56, "Bionic thread attribute size");
_Static_assert(sizeof(pthread_t) == 8, "Bionic thread ID size");
static pthread_t parent_thread;
static pthread_key_t creation_key;
static int created_destructors, creation_go;
struct Created { pthread_t thread; int index; size_t requested, observed; };
static int stack_extra;
static void created_destructor(void* value) {
    if ((uintptr_t)value == 1) __atomic_add_fetch(&created_destructors, 1, __ATOMIC_RELAXED);
}
extern int cordial_probe_long_name(pthread_t thread);
static int creation_sched_unsupported;
int cordial_thread_sched_unsupported(void) { return creation_sched_unsupported; }
static void* created_worker(void* argument) {
    struct Created* state = argument;
    while (!__atomic_load_n(&creation_go, __ATOMIC_ACQUIRE)) {}
    pthread_t self = pthread_self();
    struct { uint32_t before; char name[16]; uint32_t after; } named = {0x1234abcd, {0}, 0xabcd4321};
    const char parent_name[] = "parent-name";
    if (pthread_getname_np(self, named.name, sizeof(named.name))) return (void*)(uintptr_t)20;
    for (unsigned i = 0; i < sizeof(parent_name); ++i)
        if (named.name[i] != parent_name[i]) return (void*)(uintptr_t)21;
    char own_name[] = "cordial-worker0";
    own_name[14] = (char)('0' + state->index);
    if (pthread_setname_np(self, own_name) || pthread_setname_np(self, "0123456789abcdef") != ERANGE ||
        pthread_getname_np(self, named.name, 15) != ERANGE || pthread_getname_np(self, named.name, 16))
        return (void*)(uintptr_t)22;
    for (unsigned i = 0; i < sizeof(own_name); ++i)
        if (named.name[i] != own_name[i]) return (void*)(uintptr_t)23;
    if (state->index == 0) {
        int status = cordial_probe_long_name(self);
        if (status < 0) return (void*)(uintptr_t)25;
        if (!status) {
            named.name[0] = 'X'; named.name[15] = 'Y';
            if (pthread_getname_np(self, named.name, 16) != ERANGE || named.name[0] != 'X' || named.name[15] != 'Y')
                return (void*)(uintptr_t)26;
            if (pthread_setname_np(self, own_name)) return (void*)(uintptr_t)27;
        }
    }
    if (named.before != 0x1234abcd || named.after != 0xabcd4321) return (void*)(uintptr_t)24;
    if (!pthread_equal(self, state->thread) || pthread_equal(self, parent_thread)) return (void*)(uintptr_t)1;
    struct { uint64_t before; pthread_attr_t attr; uint64_t after; } observed;
    observed.before = 0x11223344; observed.after = 0xaabbccdd;
    if (pthread_getattr_np(self, &observed.attr)) return (void*)(uintptr_t)2;
    struct sched_param priority = {-123};
    int policy = -123;
    int scheduling = pthread_getschedparam(self, &policy, &priority);
    if (scheduling != 0 && scheduling != ENOTSUP) return (void*)(uintptr_t)30;
    if (!scheduling && (policy != SCHED_OTHER || priority.sched_priority != 0)) return (void*)(uintptr_t)30;
    if (scheduling && (policy != -123 || priority.sched_priority != -123)) return (void*)(uintptr_t)30;
    if (scheduling) __atomic_add_fetch(&creation_sched_unsupported, 1, __ATOMIC_RELAXED);
    priority.sched_priority = -123;
    if (pthread_attr_getschedparam(&observed.attr, &priority) != scheduling ||
        priority.sched_priority != (scheduling ? -123 : 0)) return (void*)(uintptr_t)31;
    void* base; size_t size;
    volatile unsigned char local = 0;
    if (pthread_attr_getstack(&observed.attr, &base, &size)) return (void*)(uintptr_t)11;
    state->observed = size;
    if (size < state->requested) return (void*)(uintptr_t)12;
    if ((uintptr_t)&local < (uintptr_t)base) return (void*)(uintptr_t)13;
    if ((uintptr_t)&local - (uintptr_t)base >= size) return (void*)(uintptr_t)14;
    if (pthread_attr_destroy(&observed.attr) || observed.before != 0x11223344 || observed.after != 0xaabbccdd)
        return (void*)(uintptr_t)4;
    if (pthread_setspecific(creation_key, (void*)(uintptr_t)1)) return (void*)(uintptr_t)5;
    void* result = (void*)(uintptr_t)(100 + state->index);
    if (state->index == 3) pthread_exit(result);
    return result;
}
int cordial_thread_creation(void) {
    struct { uint64_t before; pthread_attr_t attr; uint64_t after; } configured;
    configured.before = 0x24681357; configured.after = 0x13572468;
    if (pthread_attr_init(&configured.attr)) return 1;
    _Static_assert(sizeof(struct sched_param) == sizeof(int), "Android priority ABI");
    struct { unsigned before; struct sched_param value; unsigned after; } parameter = {0x13579, {99}, 0x24680};
    errno = 77;
    if (pthread_attr_getschedparam(&configured.attr, &parameter.value) || parameter.value.sched_priority != 0) return 30;
    const int priorities[] = {1, 99, -1, 2147483647, (-2147483647-1), 0};
    for (unsigned i = 0; i < sizeof(priorities)/sizeof(priorities[0]); ++i) {
        parameter.value.sched_priority = priorities[i];
        if (pthread_attr_setschedparam(&configured.attr, &parameter.value)) return 31;
        parameter.value.sched_priority = 123;
        if (pthread_attr_getschedparam(&configured.attr, &parameter.value) || parameter.value.sched_priority != priorities[i]) return 32;
    }
    if (errno != 77 || parameter.before != 0x13579 || parameter.after != 0x24680) return 33;
    // Default Android attributes inherit scheduling even with a nonzero stored priority.
    parameter.value.sched_priority = 99;
    if (pthread_attr_setschedparam(&configured.attr, &parameter.value)) return 34;
    if (pthread_attr_setstacksize(&configured.attr, 1) != EINVAL ||
        pthread_attr_setstacksize(&configured.attr, 524288)) return 2;
    size_t size;
    if (pthread_attr_getstacksize(&configured.attr, &size) || size != 524288) return 3;
    if (pthread_attr_setdetachstate(&configured.attr, 2) != EINVAL ||
        pthread_attr_setdetachstate(&configured.attr, PTHREAD_CREATE_DETACHED) ||
        pthread_attr_setdetachstate(&configured.attr, PTHREAD_CREATE_JOINABLE)) return 4;
    parent_thread = pthread_self();
    if (pthread_key_create(&creation_key, created_destructor)) return 5;
    struct Created workers[5];
    for (int i = 0; i < 4; ++i) {
        workers[i].index = i;
        workers[i].requested = 524288 + (size_t)i * 262144;
        workers[i].observed = 0;
        if (pthread_attr_setstacksize(&configured.attr, workers[i].requested)) return 10;
        if (pthread_create(&workers[i].thread, &configured.attr, created_worker, &workers[i])) return 6;
    }
    workers[4].index = 4;
    workers[4].requested = 16384;
    workers[4].observed = 0;
    if (pthread_create(&workers[4].thread, 0, created_worker, &workers[4])) return 12;
    for (int i = 0; i < 5; ++i)
        if (pthread_setname_np(workers[i].thread, "parent-name")) return 14;
    // The attributes must have been copied before create returned.
    if (pthread_attr_destroy(&configured.attr) || configured.before != 0x24681357 || configured.after != 0x13572468)
        return 7;
    if (pthread_attr_destroy(&configured.attr) != EINVAL ||
        pthread_attr_setstacksize(&configured.attr, 524288) != EINVAL) return 13;
    parameter.value.sched_priority = 123;
    if (pthread_attr_setschedparam(&configured.attr, &parameter.value) != EINVAL ||
        pthread_attr_getschedparam(&configured.attr, &parameter.value) != EINVAL || parameter.value.sched_priority != 123) return 35;
    __atomic_store_n(&creation_go, 1, __ATOMIC_RELEASE);
    int bad = 0;
    for (int i = 0; i < 5; ++i) {
        void* result = 0;
        int error = pthread_join(workers[i].thread, &result);
        if (error) bad = 1000 + error;
        else if ((uintptr_t)result != (uintptr_t)(100 + i)) bad = 100 + (int)(uintptr_t)result;
    }
    if (!bad) {
        stack_extra = (int)(workers[0].observed - workers[0].requested);
        for (int i = 1; i < 4; ++i)
            if (workers[i].observed <= workers[i-1].observed) bad = 11;
    }
    int cleanup = pthread_key_delete(creation_key);
    if (bad) return bad;
    if (created_destructors != 5 || cleanup) return 9;
    return 0;
}

int cordial_thread_stack_extra(void) { return stack_extra; }

_Static_assert(sizeof(pthread_rwlock_t) == 56, "Bionic rwlock size");
_Static_assert(_Alignof(pthread_rwlock_t) == 4, "Bionic rwlock alignment");
_Static_assert(sizeof(pthread_rwlockattr_t) == 8, "Bionic rwlock attribute size");
static struct { uint32_t before; pthread_rwlock_t lock; uint32_t after; } rw =
    {0x1234abcd, PTHREAD_RWLOCK_INITIALIZER, 0xabcd4321};
static pthread_mutex_t rw_gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t rw_changed = PTHREAD_COND_INITIALIZER;
static int readers, release_readers, writer_started, writer_acquired, release_writer, rw_value, rw_error;
static void* rw_reader(void* unused) {
    if (pthread_rwlock_rdlock(&rw.lock) || pthread_mutex_lock(&rw_gate)) return (void*)(uintptr_t)1;
    ++readers;
    if (pthread_cond_broadcast(&rw_changed)) return (void*)(uintptr_t)2;
    while (!release_readers) if (pthread_cond_wait(&rw_changed, &rw_gate)) return (void*)(uintptr_t)3;
    --readers;
    if (pthread_rwlock_unlock(&rw.lock) || pthread_mutex_unlock(&rw_gate)) return (void*)(uintptr_t)4;
    return 0;
}
static void* rw_writer(void* unused) {
    if (pthread_mutex_lock(&rw_gate)) return (void*)(uintptr_t)1;
    writer_started = 1;
    if (pthread_cond_broadcast(&rw_changed) || pthread_mutex_unlock(&rw_gate)) return (void*)(uintptr_t)2;
    if (pthread_rwlock_wrlock(&rw.lock) || pthread_mutex_lock(&rw_gate)) return (void*)(uintptr_t)3;
    if (readers) {
        rw_error = 4;
        writer_acquired = 1;
        pthread_cond_broadcast(&rw_changed);
        pthread_rwlock_unlock(&rw.lock);
        pthread_mutex_unlock(&rw_gate);
        return (void*)(uintptr_t)4;
    }
    writer_acquired = 1;
    rw_value = 42;
    if (pthread_cond_broadcast(&rw_changed)) return (void*)(uintptr_t)5;
    while (!release_writer) if (pthread_cond_wait(&rw_changed, &rw_gate)) return (void*)(uintptr_t)6;
    if (pthread_rwlock_unlock(&rw.lock) || pthread_mutex_unlock(&rw_gate)) return (void*)(uintptr_t)7;
    return 0;
}
int cordial_rwlock_test(void) {
    pthread_rwlockattr_t attr;
    pthread_rwlock_t dynamic;
    if (pthread_rwlockattr_init(&attr) || pthread_rwlock_init(&dynamic, &attr) ||
        pthread_rwlockattr_destroy(&attr) || pthread_rwlock_trywrlock(&dynamic) ||
        pthread_rwlock_unlock(&dynamic) || pthread_rwlock_destroy(&dynamic)) return 1;
    // Two read acquisitions by main coexist with two guest-created readers.
    if (pthread_rwlock_rdlock(&rw.lock) || pthread_rwlock_tryrdlock(&rw.lock) ||
        pthread_rwlock_trywrlock(&rw.lock) != EBUSY || pthread_rwlock_destroy(&rw.lock) != EBUSY) return 2;
    pthread_t threads[3];
    if (pthread_create(&threads[0], 0, rw_reader, 0) || pthread_create(&threads[1], 0, rw_reader, 0)) return 3;
    if (pthread_mutex_lock(&rw_gate)) return 4;
    while (readers != 2) if (pthread_cond_wait(&rw_changed, &rw_gate)) return 5;
    if (pthread_create(&threads[2], 0, rw_writer, 0)) return 6;
    while (!writer_started) if (pthread_cond_wait(&rw_changed, &rw_gate)) return 7;
    if (writer_acquired) return 8;
    release_readers = 1;
    if (pthread_rwlock_unlock(&rw.lock) || pthread_rwlock_unlock(&rw.lock) ||
        pthread_cond_broadcast(&rw_changed)) return 9;
    while (!writer_acquired) if (pthread_cond_wait(&rw_changed, &rw_gate)) return 10;
    if (rw_error) return 15;
    if (pthread_rwlock_tryrdlock(&rw.lock) != EBUSY || pthread_rwlock_trywrlock(&rw.lock) != EBUSY ||
        pthread_rwlock_destroy(&rw.lock) != EBUSY || rw_value != 42) return 11;
    release_writer = 1;
    if (pthread_cond_broadcast(&rw_changed) || pthread_mutex_unlock(&rw_gate)) return 12;
    for (int i = 0; i < 3; ++i) {
        void* value = (void*)(uintptr_t)1;
        if (pthread_join(threads[i], &value) || value) return 13;
    }
    if (rw.before != 0x1234abcd || rw.after != 0xabcd4321 ||
        pthread_rwlock_destroy(&rw.lock) || pthread_cond_destroy(&rw_changed) || pthread_mutex_destroy(&rw_gate)) return 14;
    return 0;
}

int cordial_priority_range_test(void) {
    _Static_assert(SCHED_OTHER==0 && SCHED_FIFO==1 && SCHED_RR==2 && SCHED_BATCH==3 &&
        SCHED_IDLE==5 && SCHED_DEADLINE==6 && SCHED_EXT==7, "Android scheduling policy ABI");
    int saved=errno;
    const struct {int policy;int low;int high;} cases[] = {
        {SCHED_OTHER,0,0},{SCHED_FIFO,1,99},{SCHED_RR,1,99},{SCHED_BATCH,0,0},
        {SCHED_IDLE,0,0},{SCHED_DEADLINE,0,0},{SCHED_EXT,0,0}};
    for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);++i){
        errno=77;
        if(sched_get_priority_min(cases[i].policy)!=cases[i].low || errno!=77)return 600;
        if(sched_get_priority_max(cases[i].policy)!=cases[i].high || errno!=77)return 601;
        errno=77;
        if(sched_get_priority_max(cases[i].policy|SCHED_RESET_ON_FORK)!=-1 || errno!=EINVAL)return 602;
        errno=77;
        if(sched_get_priority_min(cases[i].policy|SCHED_RESET_ON_FORK)!=-1 || errno!=EINVAL)return 603;
    }
    const int bad[]={-2147483647-1,-1,4,8,2147483647};
    for(unsigned i=0;i<sizeof(bad)/sizeof(bad[0]);++i){
        errno=77;if(sched_get_priority_max(bad[i])!=-1 || errno!=EINVAL)return 604;
        errno=77;if(sched_get_priority_min(bad[i])!=-1 || errno!=EINVAL)return 605;
    }
    errno=saved;return 0;
}

// Exercise colliding registry buckets and per-thread values through the NDK ABI.
static pthread_key_t registry_keys[128];
static pthread_mutex_t registry_gate = PTHREAD_MUTEX_INITIALIZER;
static unsigned registry_count;
static void* registry_worker(void* arg) {
    uintptr_t id = (uintptr_t)arg;
    for (unsigned k = 0; k < 128; ++k) {
        if (pthread_getspecific(registry_keys[k]) ||
            pthread_setspecific(registry_keys[k], (void*)(id * 256 + k + 1)))
            return (void*)1;
    }
    for (unsigned n = 0; n < 20000; ++n) {
        unsigned k = n % 128;
        if (pthread_getspecific(registry_keys[k]) != (void*)(id * 256 + k + 1))
            return (void*)2;
        if (!(n % 100)) {
            if (pthread_mutex_lock(&registry_gate)) return (void*)3;
            ++registry_count;
            if (pthread_mutex_unlock(&registry_gate)) return (void*)4;
        }
    }
    return 0;
}
int cordial_key_registry_test(void) {
    for (unsigned k = 0; k < 64; ++k)
        if (pthread_key_create(&registry_keys[k], 0)) return 701;
    for (unsigned k = 0; k < 192; ++k) {
        pthread_key_t temporary;
        if (pthread_key_create(&temporary, 0) || pthread_key_delete(temporary)) return 702;
    }
    for (unsigned k = 64; k < 128; ++k) {
        if (pthread_key_create(&registry_keys[k], 0)) return 703;
        if (registry_keys[k] - registry_keys[k - 64] != 256) return 704;
    }
    pthread_t threads[4];
    for (uintptr_t i = 0; i < 4; ++i)
        if (pthread_create(&threads[i], 0, registry_worker, (void*)(i + 1))) return 705;
    for (unsigned i = 0; i < 4; ++i) {
        void* result = (void*)1;
        if (pthread_join(threads[i], &result) || result) return 706;
    }
    if (registry_count != 800) return 707;
    for (unsigned k = 0; k < 128; ++k) {
        if (pthread_getspecific(registry_keys[k])) return 708;
        if (pthread_key_delete(registry_keys[k])) return 709;
        if (pthread_key_delete(registry_keys[k]) != EINVAL ||
            pthread_setspecific(registry_keys[k], (void*)1) != EINVAL ||
            pthread_getspecific(registry_keys[k])) return 710;
        // The other member of this bucket must survive deleting its neighbour.
        if (k < 64 && pthread_setspecific(registry_keys[k + 64], 0)) return 711;
    }
    pthread_key_t replacement;
    if (pthread_key_create(&replacement, 0) || pthread_getspecific(replacement) ||
        pthread_setspecific(replacement, (void*)7) ||
        pthread_getspecific(replacement) != (void*)7 || pthread_key_delete(replacement)) return 712;
    return pthread_mutex_destroy(&registry_gate);
}
