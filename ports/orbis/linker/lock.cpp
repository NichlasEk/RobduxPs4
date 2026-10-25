#include <pthread.h>
#include <orbis/libkernel.h>
#include <stdlib.h>

pthread_mutex_t* cordial_orbis_loader_mutex() {
  struct Mutex {
    pthread_mutex_t value{};
    Mutex() {
      // Kernel attributes are pointer handles; the SDK typedef reserves only
      // four bytes. Reserve pointer-sized storage for the kernel ABI.
      union { OrbisPthreadMutexattr attr; void* handle; } storage{};
      if (scePthreadMutexattrInit(&storage.attr) != 0) abort();
      if (scePthreadMutexattrSettype(&storage.attr, PTHREAD_MUTEX_RECURSIVE) != 0) abort();
      if (scePthreadMutexInit(&value, &storage.attr, "cordial-loader") != 0) abort();
      if (scePthreadMutexattrDestroy(&storage.attr) != 0) abort();
    }
  };
  // Process-lifetime lock; do not destroy while library destructors may run.
  static Mutex mutex;
  return &mutex.value;
}
