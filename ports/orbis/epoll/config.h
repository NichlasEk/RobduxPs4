#pragma once
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <time.h>
#ifdef CORDIAL_ORBIS
// OpenOrbis uses a musl userspace, not FreeBSD capsicum or pthread extensions.
#undef __FreeBSD__
#undef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 4
#undef FIONREAD
#define FIONREAD 0x4004667f
#undef FIONBIO
#define FIONBIO 0x8004667e
#endif
// Replace the upstream semaphore-based lock with a native mutex/condition lock.
// SDK ksem calls are not a verified primitive for this port.
#define RWLOCK_H_
typedef struct { pthread_mutex_t mutex; pthread_cond_t condition; unsigned readers, writers; bool writing; } RWLock;
int rwlock_init(RWLock*);
void rwlock_terminate(RWLock*);
void rwlock_lock_read(RWLock*);
void rwlock_unlock_read(RWLock*);
void rwlock_lock_write(RWLock*);
void rwlock_unlock_write(RWLock*);
void rwlock_downgrade(RWLock*);
