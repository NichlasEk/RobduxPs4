/* Link-time declarations only; this file is never staged or executed. */
int pthread_mutex_init(void* a, const void* b) { return 38; }
int pthread_mutex_destroy(void* a) { return 38; }
int pthread_mutex_lock(void* a) { return 38; }
int pthread_mutex_trylock(void* a) { return 38; }
int pthread_mutex_unlock(void* a) { return 38; }
int pthread_mutexattr_init(void* a) { return 38; }
int pthread_mutexattr_settype(void* a, int b) { return 38; }
int pthread_mutexattr_destroy(void* a) { return 38; }
int pthread_cond_init(void* a, const void* b) { return 38; }
int pthread_cond_destroy(void* a) { return 38; }
int pthread_cond_wait(void* a, void* b) { return 38; }
int pthread_cond_signal(void* a) { return 38; }
int pthread_cond_broadcast(void* a) { return 38; }
int pthread_condattr_init(void* a) { return 38; }
int pthread_condattr_destroy(void* a) { return 38; }
int pthread_condattr_setclock(void* a, int b) { return 38; }
int pthread_cond_timedwait(void* a, void* b, const void* c) { return 38; }
int cordial_probe_clock(int clock, void* result) { return 38; }
int pthread_key_create(void* a, void(*b)(void*)) { return 38; }
int pthread_key_delete(int a) { return 38; }
int pthread_setspecific(int a, const void* b) { return 38; }
void* pthread_getspecific(int a) { return (void*)0; }
int pthread_once(void* a, void(*b)(void)) { return 38; }
int pthread_attr_init(void* a) { return 38; }
int pthread_attr_destroy(void* a) { return 38; }
int pthread_attr_setstacksize(void* a, unsigned long b) { return 38; }
int pthread_attr_getstacksize(const void* a, void* b) { return 38; }
int pthread_attr_getstack(const void* a, void* b, void* c) { return 38; }
int pthread_attr_setdetachstate(void* a, int b) { return 38; }
int pthread_getattr_np(unsigned long a, void* b) { return 38; }
int pthread_create(void* a, const void* b, void*(*c)(void*), void* d) { return 38; }
int pthread_join(unsigned long a, void** b) { return 38; }
unsigned long pthread_self(void) { return 0; }
int pthread_equal(unsigned long a, unsigned long b) { return 0; }
void pthread_exit(void* a) { __builtin_trap(); }
int pthread_rwlock_init(void* a, const void* b) { return 38; }
int pthread_rwlock_destroy(void* a) { return 38; }
int pthread_rwlock_rdlock(void* a) { return 38; }
int pthread_rwlock_wrlock(void* a) { return 38; }
int pthread_rwlock_tryrdlock(void* a) { return 38; }
int pthread_rwlock_trywrlock(void* a) { return 38; }
int pthread_rwlock_unlock(void* a) { return 38; }
int pthread_rwlockattr_init(void* a) { return 38; }
int pthread_rwlockattr_destroy(void* a) { return 38; }
int pthread_setname_np(unsigned long a, const char* b) { return 38; }
int pthread_getname_np(unsigned long a, char* b, unsigned long c) { return 38; }
int cordial_probe_long_name(unsigned long a) { return -1; }

int* __errno(void) { return 0; }
int cordial_probe_native_errno(int a) { return -1; }
int cordial_probe_errno_sync(int a, void* b) { return -1; }

int pthread_attr_setschedparam(void* a, const void* p) { return 38; }
int pthread_attr_getschedparam(const void* a, void* p) { return 38; }
