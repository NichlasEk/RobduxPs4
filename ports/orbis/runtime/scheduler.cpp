#include "providers.h"
#include "error.h"
#include <cerrno>
#include <sched.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
extern "C" int* cordial_guest_errno();
namespace {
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
Symbols scheduler_symbols(){return {{"sched_yield",reinterpret_cast<void*>(&guest_sched_yield)}};}
}
