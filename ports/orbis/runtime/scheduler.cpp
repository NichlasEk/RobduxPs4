#include "providers.h"
#include "error.h"
#include <cerrno>
#include <sched.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
extern "C" int* cordial_guest_errno();
namespace {
// These describe the Android policy domain, not Orbis's native priority scale.
// A range query does not select a policy or establish native scheduling support.
int priority_range(int policy, bool maximum) {
    switch (policy) {
        case 1: case 2: return maximum ? 99 : 1; // FIFO, RR.
        case 0: case 3: case 5: case 6: case 7: return 0; // NORMAL/BATCH/IDLE/DEADLINE/EXT.
        default: {
            const int saved=errno;
            *cordial_guest_errno()=22;
            errno=saved;return -1;
        }
    }
}
int guest_sched_get_priority_max(int policy){return priority_range(policy,true);}
int guest_sched_get_priority_min(int policy){return priority_range(policy,false);}
int guest_sched_yield(){
    const int saved=errno;
#ifdef CORDIAL_ORBIS
    // OpenOrbis exposes the native pthread yield as void. Its return register
    // is not a POSIX status. Call the scheduler, then report completed request.
    scePthreadYield();
    errno=saved;return 0;
#else
    int result=::sched_yield();int error=errno;errno=saved;
    if(result)*cordial_guest_errno()=cordial::guest_error(error?error:EIO,false);
    return result;
#endif
}
}
namespace cordial {
Symbols scheduler_symbols(){return {{"sched_yield",reinterpret_cast<void*>(&guest_sched_yield)},
    {"sched_get_priority_max",reinterpret_cast<void*>(&guest_sched_get_priority_max)},
    {"sched_get_priority_min",reinterpret_cast<void*>(&guest_sched_get_priority_min)}};}
}
