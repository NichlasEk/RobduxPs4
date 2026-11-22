#include "providers.h"
#include "error.h"
#include "epoll_android.h"
#include "event_counter.h"
#include "terminals.h"
#include "socketpairs.h"
#include "inet.h"
#include "file_times.h"
#include "pthread_abi.h"
#include "math_abi.h"
#include "fortify.h"
#include "getopt_abi.h"
#include "../vm.h"
#include <math.h>
#include <cfloat>
#include <cstring>
#include <cstdlib>
#include <unistd.h>
#include <cerrno>
extern "C" int* cordial_guest_errno();

namespace {
alignas(4) const unsigned char ipv6_any[16]={0};
alignas(4) const unsigned char ipv6_loopback[16]={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1};
static_assert(sizeof(uid_t)==4&&sizeof(pid_t)==4,"Android process identity scalar ABI");
#define IDENTITY(type,name) type guest_##name(){const int saved=errno;type result=::name();errno=saved;return result;}
IDENTITY(uid_t,getuid)
IDENTITY(uid_t,geteuid)
IDENTITY(pid_t,getpid)
IDENTITY(pid_t,getppid)
#undef IDENTITY
int guest_getpagesize() { return static_cast<int>(CORDIAL_ORBIS_PAGE_SIZE); }
long guest_sysconf(int name) {
    // Bionic uses two distinct numbers for these aliases. Never forward an
    // Android selector to the host libc's unrelated sysconf enumeration.
    if(name==0x27 || name==0x28) return CORDIAL_ORBIS_PAGE_SIZE;
    if(name==0x60 || name==0x61){
        const int saved=errno;errno=0;
        const long count=::sysconf(name==0x60?_SC_NPROCESSORS_CONF:_SC_NPROCESSORS_ONLN);
        const int failure=errno;errno=saved;
        if(count>0)return count;
        *cordial_guest_errno()=cordial::guest_error(failure?failure:EIO,false);return -1;
    }
    *cordial_guest_errno()=22; // Android EINVAL: unsupported configuration name.
    return -1;
}
char* guest_getenv(const char* name) {
    const int saved=errno;
    char* value=::getenv(name);
    errno=saved;return value;
}
}
namespace cordial {
Symbols pthread_symbols() {
    return {
#define PTHREAD_SYMBOL(name) {"pthread_" #name, reinterpret_cast<void*>(&cordial_guest_##name)},
#include "pthread_symbols.inc"
#undef PTHREAD_SYMBOL
    };
}
Symbols libc_symbols() {
    using MemoryResult = decltype(::memchr(static_cast<const void*>(nullptr), 0, 0));
    using CharResult = decltype(::strchr("", 0));
    auto symbols = pthread_symbols();
    auto quad=binary128_parse_symbols();symbols.insert(quad.begin(),quad.end());
    auto unicode=unicode_symbols();symbols.insert(unicode.begin(),unicode.end());
    auto utf8=utf8_symbols();symbols.insert(utf8.begin(),utf8.end());
    const auto identity=uname_symbols();symbols.insert(identity.begin(),identity.end());
    const auto properties=property_symbols();symbols.insert(properties.begin(),properties.end());
    const auto counters=events::symbols();symbols.insert(counters.begin(),counters.end());
    const auto finalizers=finalizer_symbols();symbols.insert(finalizers.begin(),finalizers.end());
    const auto mappings=mapping_symbols();symbols.insert(mappings.begin(),mappings.end());
    const auto metadata=stat_symbols();symbols.insert(metadata.begin(),metadata.end());
    const auto errors=error_string_symbols();symbols.insert(errors.begin(),errors.end());
    const auto characters=ctype_symbols();symbols.insert(characters.begin(),characters.end());
    const auto random=random_symbols();symbols.insert(random.begin(),random.end());
    const auto control=process_control_symbols();symbols.insert(control.begin(),control.end());
    const auto polling=poll_symbols();symbols.insert(polling.begin(),polling.end());
    const auto terminals=terminal_symbols();symbols.insert(terminals.begin(),terminals.end());
    const auto ioctls=ioctl_symbols();symbols.insert(ioctls.begin(),ioctls.end());
    const auto times=file_time_symbols();symbols.insert(times.begin(),times.end());
    const auto inet=inet_symbols();symbols.insert(inet.begin(),inet.end());
    const auto pairs=socketpair_symbols();symbols.insert(pairs.begin(),pairs.end());
    const auto sockets=socket_symbols();symbols.insert(sockets.begin(),sockets.end());
    const auto addresses=addrinfo_symbols();symbols.insert(addresses.begin(),addresses.end());
    const auto resolver=resolver_symbols();symbols.insert(resolver.begin(),resolver.end());
    const auto wide=wide_memory_symbols();symbols.insert(wide.begin(),wide.end());
    const auto semaphores=semaphore_symbols();symbols.insert(semaphores.begin(),semaphores.end());
    const auto scheduler=scheduler_symbols();symbols.insert(scheduler.begin(),scheduler.end());
    const auto clocks=clock_symbols();symbols.insert(clocks.begin(),clocks.end());
    const auto numbers=number_symbols();symbols.insert(numbers.begin(),numbers.end());
    const auto auxiliary=auxiliary_symbols();symbols.insert(auxiliary.begin(),auxiliary.end());
    const auto messages=message_symbols();symbols.insert(messages.begin(),messages.end());
    const auto directories=directory_symbols();symbols.insert(directories.begin(),directories.end());
    const auto canonical=realpath_symbols();symbols.insert(canonical.begin(),canonical.end());
    const auto queues=epoll_symbols();symbols.insert(queues.begin(),queues.end());
    const auto descriptors=descriptor_symbols();symbols.insert(descriptors.begin(),descriptors.end());
    const auto stack=stack_symbols();symbols.insert(stack.begin(),stack.end());
    // Export the pointer slot itself: guest replacement must affect getenv,
    // tzset and the option parser's POSIXLY_CORRECT lookup coherently.
    symbols.emplace("environ",static_cast<void*>(&::environ));
#define IDENTITY(name) symbols.emplace(#name,reinterpret_cast<void*>(&guest_##name));
    IDENTITY(getuid) IDENTITY(geteuid) IDENTITY(getpid) IDENTITY(getppid)
#undef IDENTITY
    symbols.emplace("getpagesize",reinterpret_cast<void*>(&guest_getpagesize));
    symbols.emplace("sysconf",reinterpret_cast<void*>(&guest_sysconf));
    const auto heap=heap_symbols();symbols.insert(heap.begin(),heap.end());
    symbols.emplace("getenv",reinterpret_cast<void*>(&guest_getenv));
    const auto hostname=hostname_symbols();symbols.insert(hostname.begin(),hostname.end());
    const auto locale=locale_symbols();symbols.insert(locale.begin(),locale.end());
    const auto calendar=calendar_symbols();
    symbols.insert(calendar.begin(),calendar.end());
#define GETOPT_DATA(name) symbols.emplace(#name,static_cast<void*>(&cordial_guest_##name));
    GETOPT_DATA(optarg) GETOPT_DATA(optind) GETOPT_DATA(opterr) GETOPT_DATA(optopt) GETOPT_DATA(optreset)
#undef GETOPT_DATA
    symbols.emplace("getopt_long",reinterpret_cast<void*>(&cordial_guest_getopt_long));
    symbols.emplace("getopt_long_only",reinterpret_cast<void*>(&cordial_guest_getopt_long_only));
    symbols.emplace("in6addr_loopback",const_cast<unsigned char*>(ipv6_loopback));
    symbols.emplace("in6addr_any",const_cast<unsigned char*>(ipv6_any));
    symbols.emplace("ldexp", reinterpret_cast<void*>(&cordial_guest_ldexp));
    symbols.emplace("__errno", reinterpret_cast<void*>(&cordial_guest_errno));
#define LIBC_SYMBOL(name, type) symbols.emplace(#name, reinterpret_cast<void*>(static_cast<type>(&::name)));
#include "memory_symbols.inc"
#undef LIBC_SYMBOL
#define FORTIFY_SYMBOL(name) symbols.emplace("__" #name, reinterpret_cast<void*>(&cordial_guest_##name));
#include "fortify_symbols.inc"
#undef FORTIFY_SYMBOL
    return symbols;
}
Symbols math_symbols() {
    static_assert(sizeof(float) == 4 && FLT_MANT_DIG == 24, "Android binary32");
    static_assert(sizeof(double) == 8 && DBL_MANT_DIG == 53, "Android binary64");
    // Wrappers isolate native errno and FP controls; direct exports are bounded.
    // Other functions need individual errno/fenv handling; Android x86-64 long
    // double is binary128 and must never be forwarded to Orbis extended80.
    return {
        {"fmal",reinterpret_cast<void*>(&cordial_guest_fmal)},
        {"scalbn",reinterpret_cast<void*>(&cordial_guest_ldexp)},
        {"roundl",reinterpret_cast<void*>(&cordial_guest_roundl)},
        {"llroundl",reinterpret_cast<void*>(&cordial_guest_llroundl)},
        {"powl",reinterpret_cast<void*>(&cordial_guest_powl)},
        {"lround",reinterpret_cast<void*>(&cordial_guest_lround)},
        {"lroundf",reinterpret_cast<void*>(&cordial_guest_lroundf)},
        {"llround",reinterpret_cast<void*>(&cordial_guest_llround)},
        {"llroundf",reinterpret_cast<void*>(&cordial_guest_llroundf)},
        {"ilogb", reinterpret_cast<void*>(&cordial_guest_ilogb)},
        {"finitef", reinterpret_cast<void*>(&cordial_guest_finitef)},
        {"nan", reinterpret_cast<void*>(&cordial_guest_nan)},
        {"ldexpf", reinterpret_cast<void*>(&cordial_guest_ldexpf)},
#define MATH_UNARY(name,type) {#name,reinterpret_cast<void*>(&cordial_guest_##name)},
#define MATH_TWOARG(name,type) MATH_UNARY(name,type)
#define MATH_PAIR(name,type) MATH_UNARY(name,type)
#include "math_trig.inc"
#include "math_power.inc"
#undef MATH_UNARY
#undef MATH_TWOARG
#undef MATH_PAIR
#define MATH_WRAPPER(name, type) {#name, reinterpret_cast<void*>(&cordial_guest_##name)},
#include "math_wrappers.inc"
#undef MATH_WRAPPER
#define MATH_BINARY(name, type) {#name, reinterpret_cast<void*>(&cordial_guest_##name)},
#define MATH_QUOTIENT(name, type) MATH_BINARY(name, type)
#include "math_remainders.inc"
#undef MATH_BINARY
#undef MATH_QUOTIENT
#define MATH_SYMBOL(name, type) {#name, reinterpret_cast<void*>(static_cast<type>(&::name))},
#include "math_symbols.inc"
#undef MATH_SYMBOL
    };
}
}
