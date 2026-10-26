#pragma once
#include <signal.h>
namespace cordial::native_signal {
#ifdef CORDIAL_ORBIS
// Raw FreeBSD/ps4sdk ABI; OpenOrbis's musl macros retain Linux numbers.
// Physical-console execution remains unverified.
constexpr int block=1,unblock=2,replace=3,usr1=30,usr2=31;
#else
constexpr int block=SIG_BLOCK,unblock=SIG_UNBLOCK,replace=SIG_SETMASK,usr1=SIGUSR1,usr2=SIGUSR2;
#endif
}
