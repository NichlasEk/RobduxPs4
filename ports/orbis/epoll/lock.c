#include "config.h"
#include <stdlib.h>
static void checked(int result){if(result)abort();}
int rwlock_init(RWLock* lock) {
    *lock=(RWLock){0};int e=pthread_mutex_init(&lock->mutex,0);if(e)return e;
    e=pthread_cond_init(&lock->condition,0);if(e)pthread_mutex_destroy(&lock->mutex);return e;
}
void rwlock_terminate(RWLock* lock){checked(pthread_cond_destroy(&lock->condition));checked(pthread_mutex_destroy(&lock->mutex));}
void rwlock_lock_read(RWLock* lock){checked(pthread_mutex_lock(&lock->mutex));while(lock->writing||lock->writers)checked(pthread_cond_wait(&lock->condition,&lock->mutex));++lock->readers;checked(pthread_mutex_unlock(&lock->mutex));}
void rwlock_unlock_read(RWLock* lock){checked(pthread_mutex_lock(&lock->mutex));if(!--lock->readers)checked(pthread_cond_broadcast(&lock->condition));checked(pthread_mutex_unlock(&lock->mutex));}
void rwlock_lock_write(RWLock* lock){checked(pthread_mutex_lock(&lock->mutex));++lock->writers;while(lock->writing||lock->readers)checked(pthread_cond_wait(&lock->condition,&lock->mutex));--lock->writers;lock->writing=true;checked(pthread_mutex_unlock(&lock->mutex));}
void rwlock_unlock_write(RWLock* lock){checked(pthread_mutex_lock(&lock->mutex));lock->writing=false;checked(pthread_cond_broadcast(&lock->condition));checked(pthread_mutex_unlock(&lock->mutex));}
void rwlock_downgrade(RWLock* lock){checked(pthread_mutex_lock(&lock->mutex));lock->writing=false;++lock->readers;checked(pthread_cond_broadcast(&lock->condition));checked(pthread_mutex_unlock(&lock->mutex));}
