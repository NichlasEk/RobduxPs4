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
