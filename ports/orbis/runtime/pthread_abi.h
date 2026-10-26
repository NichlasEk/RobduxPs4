#pragma once
#include <cstddef>
#include <cstdint>
extern "C" {
int cordial_guest_rwlock_init(void*, const void*);
int cordial_guest_rwlock_destroy(void*);
int cordial_guest_rwlock_rdlock(void*);
int cordial_guest_rwlock_wrlock(void*);
int cordial_guest_rwlock_tryrdlock(void*);
int cordial_guest_rwlock_trywrlock(void*);
int cordial_guest_rwlock_unlock(void*);
int cordial_guest_rwlockattr_init(void*);
int cordial_guest_rwlockattr_destroy(void*);
int cordial_guest_setschedparam(uint64_t,int,const int*);
int cordial_guest_getschedparam(uint64_t,int*,int*);
int cordial_guest_setname_np(uint64_t, const char*);
int cordial_guest_getname_np(uint64_t, char*, size_t);
int cordial_guest_attr_init(void*);
int cordial_guest_attr_setschedparam(void*, const int*);
int cordial_guest_attr_getschedparam(const void*, int*);
int cordial_guest_attr_destroy(void*);
int cordial_guest_attr_setstacksize(void*, size_t);
int cordial_guest_attr_getstacksize(const void*, size_t*);
int cordial_guest_attr_getstack(const void*, void**, size_t*);
int cordial_guest_attr_setdetachstate(void*, int);
int cordial_guest_getattr_np(uint64_t, void*);
int cordial_guest_create(void*, const void*, void*(*)(void*), void*);
int cordial_guest_detach(uint64_t);
int cordial_guest_attr_getdetachstate(const void*, int*);
int cordial_guest_join(uint64_t, void**);
uint64_t cordial_guest_self();
int cordial_guest_equal(uint64_t, uint64_t);
[[noreturn]] void cordial_guest_exit(void*);
int cordial_guest_key_create(void*, void(*)(void*));
int cordial_guest_key_delete(int);
int cordial_guest_setspecific(int, const void*);
void* cordial_guest_getspecific(int);
int cordial_guest_once(void*, void(*)());
int cordial_guest_cond_timedwait(void*, void*, const void*);
int cordial_guest_cond_init(void*, const void*);
int cordial_guest_cond_destroy(void*);
int cordial_guest_cond_wait(void*, void*);
int cordial_guest_cond_signal(void*);
int cordial_guest_cond_broadcast(void*);
int cordial_guest_condattr_init(void*);
int cordial_guest_condattr_destroy(void*);
int cordial_guest_condattr_setclock(void*, int);
int cordial_guest_mutex_init(void*, const void*);
int cordial_guest_mutexattr_init(void*);
int cordial_guest_mutexattr_settype(void*, int);
int cordial_guest_mutexattr_destroy(void*);
int cordial_guest_mutex_destroy(void*);
int cordial_guest_mutex_lock(void*);
int cordial_guest_mutex_trylock(void*);
int cordial_guest_mutex_unlock(void*);
}
