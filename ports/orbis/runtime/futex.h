#pragma once
#include <cstdint>
namespace cordial {
struct FutexTime {int64_t seconds,nanoseconds;};
// In-process address queues. No cross-process shared memory or PI futex support.
long futex(uint32_t* word,int operation,int value,const FutexTime* timeout,uint32_t mask);
unsigned futex_waiters();
int test_futex();
}
