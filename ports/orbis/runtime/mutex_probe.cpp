#include "tls_trace.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <pthread.h>
#include <atomic>
#include <unistd.h>
#include <ctime>
#include <cerrno>
#include <cstdlib>
#include <cstdint>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
#include "providers.h"
#include "math_abi.h"
#include "hostname.h"
#include "uname.h"
#include <sys/utsname.h>
static bool locale_oom;
static int locale_allocations;
extern "C" void* __real_malloc(size_t);
extern "C" void* __wrap_malloc(size_t size){if(locale_oom){++locale_allocations;errno=ENOMEM;return nullptr;}return __real_malloc(size);}
static int locale_control(int active){int calls=locale_allocations;locale_oom=active;locale_allocations=0;return active?0:calls;}
extern "C" int* cordial_guest_errno();
#include <getopt.h>
#include <xmmintrin.h>

#ifdef CORDIAL_ORBIS
extern "C" int native_probe_clock(int, timespec*) __asm__("sceKernelClockGettime");
#endif
static int probe_clock(int clock, void* result) {
    if (!result || (clock != 0 && clock != 1)) return 22;
    static_assert(sizeof(timespec) == 16, "guest timespec ABI");
#ifdef CORDIAL_ORBIS
    return native_probe_clock(clock == 1 ? 4 : 0, static_cast<timespec*>(result));
#else
    return clock_gettime(clock == 1 ? CLOCK_MONOTONIC : CLOCK_REALTIME, static_cast<timespec*>(result));
#endif
}
static int probe_long_name(uint64_t id) {
#ifdef CORDIAL_ORBIS
    pthread_t native;
    static_assert(sizeof(native) == sizeof(id), "thread ID ABI");
    std::memcpy(&native, &id, sizeof(id));
    return scePthreadRename(native, "0123456789abcdefghijklmnopqrstuv") == 0 ? 0 : -1;
#else
    (void)id;
    return 1; // Linux cannot create a 32-byte native thread name.
#endif
}
static int (*increment)();
static std::atomic<int> ready{0};
static std::atomic<bool> start{false};
static void pause_thread() {
#ifdef CORDIAL_ORBIS
    sceKernelUsleep(1000);
#else
    usleep(1000);
#endif
}
static std::atomic<int> errno_ready{0};
static void* errno_cells[4];
static int (*errno_guest)(int);
static int probe_native_errno(int value) {
    int previous = errno;
    if (value >= 0) errno = value;
    return previous;
}
static int probe_errno_sync(int id, void* cell) {
    errno_cells[id] = cell;
    errno_ready.fetch_add(1);
    for (int i = 0; i < 5000 && errno_ready.load() != 4; ++i) pause_thread();
    if (errno_ready.load() != 4) return 1;
    for (int i = 0; i < 4; ++i)
        if (!errno_cells[i] || (i != id && errno_cells[i] == cell)) return 2;
    return 0;
}
static void* errno_worker(void* id) {
    int result = errno_guest(static_cast<int>(reinterpret_cast<uintptr_t>(id)));
    return reinterpret_cast<void*>(static_cast<uintptr_t>(result));
}
static int scaling_control_test() {
    const unsigned original=_mm_getcsr();
    int failure=0;
    for(unsigned rounding:{0u,0x2000u,0x4000u,0x6000u}) {
        const unsigned control=0x1f80u|0x8040u|rounding|1u;
        _mm_setcsr(control);
        double d=cordial_guest_ldexp(1.0,-1074);
        float f=cordial_guest_ldexpf(1.0f,-149);
        uint64_t db;uint32_t fb;
        std::memcpy(&db,&d,8);std::memcpy(&fb,&f,4);
        if(db!=1||fb!=1||(_mm_getcsr()&~0x3fu)!=(control&~0x3fu)||!(_mm_getcsr()&1))failure=1;
        d=cordial_guest_ldexp(1.0,2048);
        f=cordial_guest_ldexpf(1.0f,512);
        std::memcpy(&db,&d,8);std::memcpy(&fb,&f,4);
        const bool infinity=rounding==0||rounding==0x4000;
        if(db!=(infinity?0x7ff0000000000000ULL:0x7fefffffffffffffULL)||
           fb!=(infinity?0x7f800000u:0x7f7fffffu)||(_mm_getcsr()&0x29)!=0x29)failure=2;
        d=cordial_guest_ldexp(-0x1p-1074,-1);
        f=cordial_guest_ldexpf(-0x1p-149f,-1);
        std::memcpy(&db,&d,8);std::memcpy(&fb,&f,4);
        if(db!=(0x8000000000000000ULL+(rounding==0x2000))||
           fb!=(0x80000000u+(rounding==0x2000))||(_mm_getcsr()&0x31)!=0x31||
           (_mm_getcsr()&~0x3fu)!=(control&~0x3fu))failure=3;
    }
    _mm_setcsr(original);return failure;
}
static int trig_control_test() {
    const unsigned original=_mm_getcsr();
    const unsigned control=0x1f80u|0x8040u;
    _mm_setcsr(control);
    double invalid=cordial_guest_sin(__builtin_inf());
    int result=0;
    if(!__builtin_isnan(invalid)||!(_mm_getcsr()&1)||(_mm_getcsr()&~0x3fu)!=control)result=1;
    float overflow=cordial_guest_coshf(1000);
    if(!__builtin_isinf(overflow)||(_mm_getcsr()&0x29)!=0x29||(_mm_getcsr()&~0x3fu)!=control)result=2;
    _mm_setcsr(original);return result;
}
static int power_control_test() {
    const unsigned saved=_mm_getcsr(),control=0x9fc0;
    int failure=0;
    _mm_setcsr(control);double overflow=cordial_guest_exp(1000);
    if(!__builtin_isinf(overflow)||(_mm_getcsr()&0x28)!=0x28)failure=1;
    _mm_setcsr(control);double underflow=cordial_guest_exp(-1000);
    if(underflow!=0||(_mm_getcsr()&0x30)!=0x30)failure=2;
    _mm_setcsr(control);double invalid=cordial_guest_pow(-2,.5);
    if(!__builtin_isnan(invalid)||!(_mm_getcsr()&1))failure=3;
    _mm_setcsr(control);double pole=cordial_guest_pow(0,-1);
    if(!__builtin_isinf(pole)||!(_mm_getcsr()&4))failure=4;
    _mm_setcsr(control);float next=cordial_guest_nextafterf(0x1.fffffep127f,__builtin_inff());
    if(!__builtin_isinf(next)||(_mm_getcsr()&0x28)!=0x28||(_mm_getcsr()&~0x3fu)!=control)failure=5;
    _mm_setcsr(saved);return failure;
}
static int math_policy_control_test() {
    const unsigned saved=_mm_getcsr(),control=0x9fc0;
    int failure=0;
    double (*d[])(double)={cordial_guest_log,cordial_guest_log2,cordial_guest_log10,cordial_guest_asin,cordial_guest_acos};
    float (*f[])(float)={cordial_guest_logf,cordial_guest_log2f,cordial_guest_log10f,cordial_guest_asinf,cordial_guest_acosf};
    for(int i=0;i<5;++i) {
        _mm_setcsr(control);
        double invalid=d[i](i<3?-1:2);
        if(!__builtin_isnan(invalid)||!(_mm_getcsr()&1))failure=1;
        _mm_setcsr(control);
        float finvalid=f[i](i<3?-1:2);
        if(!__builtin_isnan(finvalid)||!(_mm_getcsr()&1))failure=2;
        if(i<3) {
            _mm_setcsr(control);double pole=d[i](0);
            if(!__builtin_isinf(pole)||!__builtin_signbit(pole)||!(_mm_getcsr()&4))failure=3;
            _mm_setcsr(control);float fpole=f[i](0);
            if(!__builtin_isinf(fpole)||!__builtin_signbit(fpole)||!(_mm_getcsr()&4))failure=4;
        }
    }
    _mm_setcsr(control);double remainder=cordial_guest_fmod(1,0);
    if(!__builtin_isnan(remainder)||!(_mm_getcsr()&1))failure=5;
    for(auto function:{cordial_guest_fmodf,cordial_guest_remainderf}) {
        _mm_setcsr(control);float r=function(1,0);
        if(!__builtin_isnan(r)||!(_mm_getcsr()&1))failure=6;
    }
    int q=0;_mm_setcsr(control);float r=cordial_guest_remquof(1,0,&q);
    if(!__builtin_isnan(r)||!(_mm_getcsr()&1)||(_mm_getcsr()&~0x3fu)!=control)failure=7;
    _mm_setcsr(saved);return failure;
}
static bool errno_test(void* guest, FILE* out) {
    void* symbol = linker::dlsym(guest, "cordial_errno_worker");
    std::memcpy(&errno_guest, &symbol, sizeof(errno_guest));
    if (!errno_guest) return false;
    pthread_t threads[4];
    int count = 0;
    for (; count < 4; ++count) {
        void* id = reinterpret_cast<void*>(static_cast<uintptr_t>(count));
#ifdef CORDIAL_ORBIS
        int error = scePthreadCreate(&threads[count], nullptr, errno_worker, id, "cordial-errno");
#else
        int error = pthread_create(&threads[count], nullptr, errno_worker, id);
#endif
        if (error) break;
    }
    bool passed = count == 4;
    for (int i = 0; i < count; ++i) {
        void* result = reinterpret_cast<void*>(1);
#ifdef CORDIAL_ORBIS
        int error = scePthreadJoin(threads[i], &result);
#else
        int error = pthread_join(threads[i], &result);
#endif
        if (error || result) {
            std::fprintf(out, "FAIL guest errno worker %d result=%lu join=%d\n", i,
                         static_cast<unsigned long>(reinterpret_cast<uintptr_t>(result)), error);
            passed = false;
        }
    }
    return passed;
}
static void* worker(void*) {
    ready.fetch_add(1);
    while (!start.load()) pause_thread();
    return reinterpret_cast<void*>(static_cast<long>(increment()));
}
static int (*resolve(void* guest, const char* name))() {
    void* symbol = linker::dlsym(guest, name);
    int (*function)();
    std::memcpy(&function, &symbol, sizeof(function));
    return function;
}
static int uname_mode=-1;
static int (*production_uname)(cordial::AndroidUtsname*);
static int uname_reader(cordial::UnameFields* out){
    errno=EACCES;
    if(uname_mode==2)return 0;
    for(unsigned i=0;i<6;++i){
        size_t length=uname_mode==4?127:uname_mode==5?0:3;
        std::memset(out->fields[i],'A'+i,length);out->fields[i][length]=0;out->sizes[i]=length+1;
        if(uname_mode==1 && i==2)return 13;
    }
    if(uname_mode==3)std::memset(out->fields[5],0xff,1024);
    if(uname_mode==6)out->sizes[5]=1025;
    return 0;
}
static int probe_uname(cordial::AndroidUtsname* out){return uname_mode<0?production_uname(out):cordial::guest_uname_from(out,uname_reader);}
static bool uname_test(void* guest,FILE* log){
    auto test=reinterpret_cast<int(*)(int)>(linker::dlsym(guest,"cordial_uname_test"));if(!test)return false;
    cordial::AndroidUtsname actual;std::memset(&actual,0x55,sizeof(actual));
    int saved=errno;errno=1234;*cordial_guest_errno()=77;
    int status=production_uname(&actual),error=*cordial_guest_errno();
    bool valid=errno==1234;
    if(status){for(unsigned char c:reinterpret_cast<unsigned char(&)[390]>(actual))if(c!=0x55)valid=false;}
#ifndef CORDIAL_ORBIS
    struct utsname reference{};
    if(status || ::uname(&reference))valid=false;
    else{const char* fields[]={reference.sysname,reference.nodename,reference.release,reference.version,reference.machine,reference.domainname};
        for(unsigned i=0;i<6;++i)if(std::strcmp(fields[i],actual.fields[i]))valid=false;}
#endif
    std::fprintf(log,"INFO uname backend status=%d guest_errno=%d; identity withheld\n",status,error);
    errno=1234;
    if(production_uname(nullptr)!=-1 || *cordial_guest_errno()!=14 || errno!=1234)valid=false;
    if(!valid){errno=saved;return false;}
    for(uname_mode=0;uname_mode<7;++uname_mode){
        errno=1234;int result=test(uname_mode);
        if(result || errno!=1234){std::fprintf(log,"FAIL uname fixture mode=%d result=%d\n",uname_mode,result);uname_mode=-1;errno=saved;return false;}
    }
    uname_mode=-1;errno=saved;
    std::fprintf(log,"PASS Android uname six-field layout/truncation/NUL/canaries/atomic errors; controlled reader\n");return true;
}
static int hostname_mode=-1;
static int (*production_hostname)(char*,size_t);
static char maximum_hostname[256];
static int hostname_reader(char* out,size_t* bytes){
    errno=EACCES;
    if(hostname_mode==1)return 13;
    if(hostname_mode==2)return 0; // Deliberate success without output.
    if(hostname_mode==3){*bytes=0;return 0;}
    if(hostname_mode==4){*bytes=257;return 0;}
    const char* name=hostname_mode==5?"":hostname_mode==6?maximum_hostname:"cordial-probe";
    *bytes=std::strlen(name)+1;std::memcpy(out,name,*bytes);return 0;
}
static int probe_hostname(char* out,size_t bytes){
    return hostname_mode<0?production_hostname(out,bytes):cordial::guest_hostname_from(out,bytes,hostname_reader);
}
static bool hostname_test(void* guest,FILE* out){
    auto test=reinterpret_cast<int(*)(const char*,int)>(linker::dlsym(guest,"cordial_hostname_test"));
    if(!test)return false;
    char actual[256];std::memset(actual,0x55,sizeof(actual));
    int saved=errno;errno=1234;*cordial_guest_errno()=77;
    int status=production_hostname(actual,sizeof(actual));int error=*cordial_guest_errno();
    bool valid=errno==1234;
    if(status){for(char c:actual)if(c!=0x55)valid=false;}
#ifndef CORDIAL_ORBIS
    char reference[256];if(status || ::gethostname(reference,sizeof(reference)) || std::strcmp(reference,actual))valid=false;
#endif
    std::fprintf(out,"INFO hostname native backend status=%d guest_errno=%d bytes=%zu; name withheld\n",status,error,status?0:std::strlen(actual));
    if(!valid){errno=saved;return false;}
    std::memset(maximum_hostname,'h',255);maximum_hostname[255]=0;
    for(hostname_mode=0;hostname_mode<7;++hostname_mode){
        errno=1234;
        const char* expected=hostname_mode==5?"":hostname_mode==6?maximum_hostname:"cordial-probe";
        int result=test(expected,hostname_mode==1?13:hostname_mode>=2&&hostname_mode<=4?5:0);
        if(result || errno!=1234){std::fprintf(out,"FAIL hostname fixture mode=%d result=%d\n",hostname_mode,result);hostname_mode=-1;errno=saved;return false;}
    }
    hostname_mode=-1;errno=saved;
    std::fprintf(out,"PASS Android hostname bounds/NUL/canaries/errno/backend failure validation; controlled reader\n");return true;
}
static double bad_nan(const char*) { return __builtin_nan(""); }
int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--symbols") == 0) {
        for (const auto& entry : cordial::libc_symbols())
            std::printf("libc.so\t%s\n", entry.first.c_str());
        for (const auto& entry : cordial::math_symbols())
            std::printf("libm.so\t%s\n", entry.first.c_str());
        return 0;
    }
    FILE* out = stdout;
#ifdef CORDIAL_ORBIS
    out = std::fopen("/data/cordial-mutex-probe.log", "w");
    if (!out) return 1;
#endif
    std::setvbuf(out, nullptr, _IONBF, 0);
    cordial::tls_trace_enabled.store(true);
    linker::init();
    auto libc_symbols = cordial::libc_symbols();
    if (std::getenv("CORDIAL_CASE_SENSITIVE")) {
        libc_symbols["strcasecmp"] = reinterpret_cast<void*>(&std::strcmp);
        libc_symbols["strncasecmp"] = reinterpret_cast<void*>(&std::strncmp);
    }
    production_uname=reinterpret_cast<int(*)(cordial::AndroidUtsname*)>(libc_symbols.at("uname"));
    libc_symbols["uname"]=reinterpret_cast<void*>(&probe_uname);
    production_hostname=reinterpret_cast<int(*)(char*,size_t)>(libc_symbols.at("gethostname"));
    libc_symbols["gethostname"]=reinterpret_cast<void*>(&probe_hostname);
    libc_symbols.emplace("cordial_probe_locale_oom",reinterpret_cast<void*>(&locale_control));
    linker::load_library("libc.so", libc_symbols);
    cordial::Symbols thread_symbols;
    thread_symbols.emplace("cordial_probe_clock", reinterpret_cast<void*>(&probe_clock));
    thread_symbols.emplace("cordial_probe_long_name", reinterpret_cast<void*>(&probe_long_name));
    thread_symbols.emplace("cordial_probe_native_errno", reinterpret_cast<void*>(&probe_native_errno));
    thread_symbols.emplace("cordial_probe_errno_sync", reinterpret_cast<void*>(&probe_errno_sync));
    linker::load_library("libcordial_mutex.so", thread_symbols);
    auto math_symbols = cordial::math_symbols();
    if (std::getenv("CORDIAL_NAN_IGNORE_PAYLOAD")) math_symbols["nan"] = reinterpret_cast<void*>(&bad_nan);
    linker::load_library("libm.so", math_symbols);
    const bool fault_mode = argc == 4 && std::strcmp(argv[1], "--fortify-fault") == 0;
    const char* path = fault_mode ? argv[3] : argc > 1 ? argv[1] : "/app0/libcordial_mutex_guest.so";
    void* guest = linker::dlopen(path, 2);
    if (!guest) { std::fprintf(out, "FAIL load: %s\n", linker::dlerror()); return 1; }
    if (fault_mode) {
        void* symbol = linker::dlsym(guest, "cordial_fortify_fault");
        int (*fault)(int) = nullptr;
        std::memcpy(&fault, &symbol, sizeof(fault));
        int result = fault ? fault(std::atoi(argv[2])) : -1;
        std::fprintf(out, "FAIL fortify fault returned %d\n", result);
        return 1;
    }
    auto fortify = resolve(guest, "cordial_fortify_test");
    int fortify_result = fortify ? fortify() : -1;
    if (fortify_result) { std::fprintf(out, "FAIL fortify provider %d\n", fortify_result); return 1; }
    std::fprintf(out, "PASS fortified libc valid bounds/zero lengths/source padding/canaries\n");
    auto memory = resolve(guest, "cordial_memory_test");
    int memory_result = memory ? memory() : -1;
    if (memory_result) { std::fprintf(out, "FAIL memory provider %d\n", memory_result); return 1; }
    std::fprintf(out, "PASS libc memory/string bounds/overlap/search/sort/callbacks/IPv6 unspecified and loopback data\n");
    auto environment=resolve(guest,"cordial_environment_test");
    char** native_environment=environ;
    const int env_saved_errno=errno;errno=1234;
    int environment_result=environment?environment():-1;
    if(errno!=1234||environ!=native_environment)environment_result=-2;
    errno=env_saved_errno;
    if(environment_result){std::fprintf(out,"FAIL Android environment %d\n",environment_result);return 1;}
    std::fprintf(out,"PASS Android environ slot/getenv identity/mutation/TZ/getopt integration\n");
    int (*calendar)(int)=nullptr;
    void* calendar_symbol=linker::dlsym(guest,"cordial_calendar_test");
    std::memcpy(&calendar,&calendar_symbol,sizeof(calendar));
    const char* old_tz=std::getenv("TZ");
    const bool had_tz=old_tz!=nullptr;const std::string saved_tz=old_tz?old_tz:"";
    int calendar_result=0;
    for(int phase=0;phase<3&&!calendar_result;++phase) {
        if(setenv("TZ",phase==1?"EST5EDT,M3.2.0/2,M11.1.0/2":"UTC0",1))calendar_result=-2;
        else {
            const int saved_errno=errno;errno=1234;
            calendar_result=calendar?calendar(phase==1):-1;
            if(errno!=1234)calendar_result=-3;
            errno=saved_errno;
        }
    }
    if(had_tz)setenv("TZ",saved_tz.c_str(),1);else unsetenv("TZ");
    tzset();
    if(calendar_result){std::fprintf(out,"FAIL Android calendar %d\n",calendar_result);return 1;}
    std::fprintf(out,"PASS Android calendar UTC/DST/epoch/leap/2038/format/overflow/data ABI\n");
    if(!hostname_test(guest,out) || !uname_test(guest,out))return 1;
    auto locale=resolve(guest,"cordial_locale_test");
    int locale_result=locale?locale():-1;
    if(locale_result){std::fprintf(out,"FAIL Android localeconv %d\n",locale_result);return 1;}
    std::fprintf(out,"PASS Android localeconv layout/C formatting/sentinels/stable pointers\n");
    auto locale_handles=resolve(guest,"cordial_locale_handles_test");errno=1234;
    locale_result=locale_handles?locale_handles():-1;
    if(locale_result||errno!=1234){std::fprintf(out,"FAIL locale handles fixture=%d\n",locale_result);return 1;}
    std::fprintf(out,"PASS locale handles/C-UTF8 widths/four thread selections/OOM/duplication/C collation/time\n");
    auto parse_options=resolve(guest,"cordial_getopt_test");
    const int native_optind=optind,native_opterr=opterr,native_optopt=optopt;
    char* native_optarg=optarg;
    int getopt_result=parse_options?parse_options():-1;
    if(optind!=native_optind||opterr!=native_opterr||optopt!=native_optopt||optarg!=native_optarg) {
        std::fprintf(out,"FAIL Android getopt changed native globals\n");return 1;
    }
    if(getopt_result){std::fprintf(out,"FAIL Android getopt %d\n",getopt_result);return 1;}
    std::fprintf(out,"PASS Android getopt globals/long/short/permutation/reset/error cases\n");
    int scaling_control=scaling_control_test();
    if(scaling_control){std::fprintf(out,"FAIL scaling MXCSR controls %d\n",scaling_control);return 1;}
    std::fprintf(out,"PASS scaling gradual underflow/four rounding modes/sticky flags/native controls\n");
    int trig_control=trig_control_test();
    if(trig_control){std::fprintf(out,"FAIL trig exception flags/native controls %d\n",trig_control);return 1;}
    int power=power_control_test();
    if(power){std::fprintf(out,"FAIL power FP flags %d\n",power);return 1;}
    int policy=math_policy_control_test();
    if(policy){std::fprintf(out,"FAIL math policy FP flags %d\n",policy);return 1;}
    if (!errno_test(guest, out)) {
        auto bits=static_cast<uint32_t*>(linker::dlsym(guest,"cordial_erfc_observed"));
        if(bits)std::fprintf(out,"ERFC bits %08x %08x %08x %08x\n",bits[0],bits[1],bits[2],bits[3]);
        return 1;
    }
    std::fprintf(out,"PASS 12 power/root/nextafter exports and native FP flags\n");
    std::fprintf(out,"PASS Android scheduler priority ranges/invalid policies/errno isolation across four workers\n");
    std::fprintf(out,"PASS ilogb normal exponents/subnormal boundaries/Android sentinels/MXCSR/errno\n");
    std::fprintf(out,"PASS erff references/signed zero/subnormal bits/infinities/NaN/FP controls/errno\n");
    std::fprintf(out,"PASS finitef binary32 exponent/sign/NaN payload classes/MXCSR/errno across four workers\n");
    std::fprintf(out,"PASS erfcf NDK values/subnormal tail/special values/FP controls/errno across four workers\n");
    std::fprintf(out, "PASS Android math errno preservation/domain-pole exception flags/gradual underflow\n");
    std::fprintf(out, "PASS log2/log10/asin/acos float/double values/domain boundaries\n");
    std::fprintf(out, "PASS ldexp/ldexpf normals/subnormals/extreme exponents/signs/errno isolation\n");
    std::fprintf(out,"PASS 18 trig/hyperbolic exports/reference values/quadrants/subnormal bits/paired canaries/errno\n");
    std::fprintf(out, "PASS fmod/remainder/remquo signs/ties/quotient bits/canaries/domain errors\n");
    auto math = resolve(guest, "cordial_math_test");
    int math_result = math ? math() : -1;
    if (math_result) { std::fprintf(out, "FAIL math provider %d\n", math_result); return 1; }
    std::fprintf(out,"PASS integer rounding four exports/ties/signs/64-bit limits/four rounding modes/invalid exceptions/errno\n");
    (void)linker::dlerror();
    void* libm = linker::dlopen("libm.so", 2);
    if (!libm || linker::dlsym(libm, "sqrtl") || !linker::dlerror()) {
        std::fprintf(out, "FAIL unsupported native long double forwarding accepted: sqrtl\n"); return 1;
    }
    linker::dlclose(libm);
    std::fprintf(out, "PASS shared math provider/rounding/split values/signed zero/NaN/infinity\n");
    auto basics = resolve(guest, "cordial_mutex_basics");
    increment = resolve(guest, "cordial_mutex_increment");
    auto finish = resolve(guest, "cordial_mutex_finish");
    int result = basics ? basics() : -1;
    if (result || !increment || !finish) { std::fprintf(out, "FAIL basics %d\n", result); return 1; }
    pthread_t threads[4];
    int count = 0;
    for (; count < 4; ++count) {
#ifdef CORDIAL_ORBIS
        int error = scePthreadCreate(&threads[count], nullptr, worker, nullptr, "cordial-mutex");
#else
        int error = pthread_create(&threads[count], nullptr, worker, nullptr);
#endif
        if (error) break;
    }
    for (int i = 0; i < 5000 && ready.load() != count; ++i) pause_thread();
    bool passed = count == 4 && ready.load() == count;
    start.store(true);
    for (int i = 0; i < count; ++i) {
        void* value = reinterpret_cast<void*>(1);
#ifdef CORDIAL_ORBIS
        int error = scePthreadJoin(threads[i], &value);
#else
        int error = pthread_join(threads[i], &value);
#endif
        passed = passed && !error && !value;
    }
    if (!passed || finish()) { std::fprintf(out, "FAIL contention or cleanup\n"); return 1; }
    std::fprintf(out, "PASS Bionic mutex types/errno/canaries/4000 increments\n");
    auto timed = resolve(guest, "cordial_condition_timed");
    int timed_result = timed ? timed() : -1;
    if (timed_result) { std::fprintf(out, "FAIL condition deadlines %d\n", timed_result); return 1; }
    std::fprintf(out, "PASS realtime/monotonic deadlines/timeout errno/mutex ownership\n");
    auto condition_basics = resolve(guest, "cordial_condition_basics");
    auto release = resolve(guest, "cordial_condition_release");
    auto condition_finish = resolve(guest, "cordial_condition_finish");
    increment = resolve(guest, "cordial_condition_worker");
    if (!condition_basics || !release || !condition_finish || !increment || condition_basics()) {
        std::fprintf(out, "FAIL condition setup\n"); return 1;
    }
    ready.store(0);
    start.store(false);
    count = 0;
    for (; count < 4; ++count) {
#ifdef CORDIAL_ORBIS
        int error = scePthreadCreate(&threads[count], nullptr, worker, nullptr, "cordial-cond");
#else
        int error = pthread_create(&threads[count], nullptr, worker, nullptr);
#endif
        if (error) { std::fprintf(out, "FAIL condition thread creation\n"); return 1; }
    }
    start.store(true);
    result = release();
    if (result) { std::fprintf(out, "FAIL condition release %d\n", result); return 1; }
    for (int i = 0; i < count; ++i) {
        void* value = reinterpret_cast<void*>(1);
#ifdef CORDIAL_ORBIS
        int error = scePthreadJoin(threads[i], &value);
#else
        int error = pthread_join(threads[i], &value);
#endif
        if (error || value) { std::fprintf(out, "FAIL condition worker\n"); return 1; }
    }
    if (condition_finish()) {
        std::fprintf(out, "FAIL condition cleanup\n"); return 1;
    }
    std::fprintf(out, "PASS Bionic condition wait/signal/broadcast/ownership/canaries\n");
    increment = resolve(guest, "cordial_key_worker");
    auto key_finish = resolve(guest, "cordial_key_finish");
    if (!increment || !key_finish) { std::fprintf(out, "FAIL key symbols\n"); return 1; }
    ready.store(0);
    start.store(false);
    for (int i = 0; i < 4; ++i) {
#ifdef CORDIAL_ORBIS
        int error = scePthreadCreate(&threads[i], nullptr, worker, nullptr, "cordial-key");
#else
        int error = pthread_create(&threads[i], nullptr, worker, nullptr);
#endif
        if (error) { std::fprintf(out, "FAIL key thread creation\n"); return 1; }
    }
    for (int i = 0; i < 5000 && ready.load() != 4; ++i) pause_thread();
    if (ready.load() != 4) { std::fprintf(out, "FAIL key worker readiness\n"); return 1; }
    start.store(true);
    for (int i = 0; i < 4; ++i) {
        void* value = reinterpret_cast<void*>(1);
#ifdef CORDIAL_ORBIS
        int error = scePthreadJoin(threads[i], &value);
#else
        int error = pthread_join(threads[i], &value);
#endif
        if (error || value) { std::fprintf(out, "FAIL key worker %d\n", i); return 1; }
    }
    result = key_finish();
    if (result) { std::fprintf(out, "FAIL key cleanup %d\n", result); return 1; }
    std::fprintf(out, "PASS Bionic once/publication/key isolation/destructor rounds\n");
    auto registry_test = resolve(guest, "cordial_key_registry_test");
    timespec registry_begin{}, registry_end{};
    probe_clock(1, &registry_begin);
    result = registry_test ? registry_test() : -1;
    probe_clock(1, &registry_end);
    if (result) { std::fprintf(out, "FAIL key registry %d\n", result); return 1; }
    std::fprintf(out, "PASS TLS registry collisions/isolation/deletion/mixed locks: %.3f ms\n",
        (registry_end.tv_sec - registry_begin.tv_sec) * 1000.0 +
        (registry_end.tv_nsec - registry_begin.tv_nsec) / 1000000.0);
    auto creation = resolve(guest, "cordial_thread_creation");
    result = creation ? creation() : -1;
    if (result) { std::fprintf(out, "FAIL guest thread creation %d\n", result); return 1; }
    auto scheduling_unsupported=resolve(guest,"cordial_thread_sched_unsupported");
    if(!scheduling_unsupported)return 1;
    std::fprintf(out,"INFO created threads with unsupported native scheduling query: %d/5\n",scheduling_unsupported());
    std::fprintf(out,"PASS Android attribute priority storage/NDK ABI/default inheritance boundary\n");
    auto extra = resolve(guest, "cordial_thread_stack_extra");
    if (!extra) return 1;
    std::fprintf(out, "INFO first thread stack bytes above request: %d\n", extra());

    std::fprintf(out, "PASS guest thread create/attributes/stack/self/join/exit/destructors\n");
    std::fprintf(out, "PASS guest thread names/cross-thread rename/length/canaries\n");
    auto rwlock = resolve(guest, "cordial_rwlock_test");
    result = rwlock ? rwlock() : -1;
    if (result || linker::dlclose(guest)) { std::fprintf(out, "FAIL guest rwlock %d\n", result); return 1; }
    std::fprintf(out, "PASS guest rwlock shared readers/exclusive writer/trylock/canaries\n");
    if (out != stdout) std::fclose(out);
    return 0;
}
