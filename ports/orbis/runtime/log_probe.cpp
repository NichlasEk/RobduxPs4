#include "log.h"
#include "providers.h"
#include <mcpelauncher/linker.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
static int (*guest_worker)(int);
static std::atomic<bool> start{false};
static void* worker(void* value) {
    while (!start.load()) {
#ifdef CORDIAL_ORBIS
        sceKernelUsleep(1000);
#else
        usleep(1000);
#endif
    }
    return reinterpret_cast<void*>(static_cast<intptr_t>(guest_worker(static_cast<int>(reinterpret_cast<intptr_t>(value)))));
}
int main(int argc, char** argv) {
    if (argc == 2 && !std::strcmp(argv[1], "--symbols")) {
        for (const auto& entry : cordial::log_symbols()) std::printf("liblog.so\t%s\n", entry.first.c_str());
        return 0;
    }
    FILE* out = stdout;
#ifdef CORDIAL_ORBIS
    out = std::fopen("/data/cordial-log-probe.log", "w");
    if (!out) return 1;
#endif
    std::setvbuf(out, nullptr, _IONBF, 0);
    int fd = open(argc > 2 ? argv[2] : "/data/cordial-log-output.txt", O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return 1;
    cordial::android_log_descriptor(fd);
    linker::init();
    cordial::syslog_default_tag("/probe/cordial-log-probe");
    auto libc=cordial::libc_symbols();auto syslogs=cordial::syslog_symbols();libc.insert(syslogs.begin(),syslogs.end());
    linker::load_library("libc.so",libc);
    linker::load_library("liblog.so", cordial::log_symbols());
    void* guest = linker::dlopen(argc > 1 ? argv[1] : "/app0/libcordial_log_guest.so", 2);
    if (!guest) { std::fprintf(out, "FAIL log guest load: %s\n", linker::dlerror()); return 1; }
    if (argc > 3) {
        auto fatal = reinterpret_cast<void(*)(int)>(linker::dlsym(guest, "cordial_log_assert_test"));
        if (!fatal) return 1;
        fatal(std::atoi(argv[3]));
        return 2;
    }
    auto test = reinterpret_cast<int(*)()>(linker::dlsym(guest, "cordial_log_test"));
    if (!test || test()) { std::fprintf(out, "FAIL log guest formatting\n"); return 1; }
    guest_worker = reinterpret_cast<int(*)(int)>(linker::dlsym(guest, "cordial_log_worker"));
    if (!guest_worker) return 1;
    pthread_t threads[4];
    int count = 0;
    for (; count < 4; ++count) {
        void* id = reinterpret_cast<void*>(static_cast<intptr_t>(count));
#ifdef CORDIAL_ORBIS
        int error = scePthreadCreate(&threads[count], nullptr, worker, id, "cordial-log");
#else
        int error = pthread_create(&threads[count], nullptr, worker, id);
#endif
        if (error) break;
    }
    bool passed = count == 4;
    start.store(true);
    for (int i = 0; i < count; ++i) {
        void* result = reinterpret_cast<void*>(1);
#ifdef CORDIAL_ORBIS
        int error = scePthreadJoin(threads[i], &result);
#else
        int error = pthread_join(threads[i], &result);
#endif
        if (error || result) passed = false;
    }
    char data[8192]{};
    ssize_t n = pread(fd, data, sizeof(data) - 1, 0);
    if (n <= 0 || n == sizeof(data) - 1) passed = false;
    const char* prefix = "[0:4] guest: literal %s\n[3:6] guest-buffer: buffered\n"
        "[0:3] guest-format: value -17 1.25 123456789abcdef0\n[0:5] guest-v: 42 3.5 va-list\n";
    if (std::strncmp(data, prefix, std::strlen(prefix))) passed = false;
    int lines = 0;
    for (const char* p = data; *p; ++p) if (*p == '\n') ++lines;
    if (lines != 260) passed = false;
    for (int id = 0; id < 4; ++id) for (int round = 0; round < 32; ++round) {
        char expected[64];
        std::snprintf(expected, sizeof(expected), "[0:4] worker: %d:%d\n", id, round);
        const char* found = std::strstr(data, expected);
        if (!found || std::strstr(found + 1, expected)) passed = false;
        std::snprintf(expected,sizeof(expected),"[0:4] cordial-log-probe: worker=%d:%d\n",id,round);
        found=std::strstr(data,expected);
        if(!found||std::strstr(found+1,expected))passed=false;
    }
    auto syslog_test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_syslog_test"));
    off_t begin=lseek(fd,0,SEEK_END);errno=1234;
    int result=syslog_test?syslog_test():-1;
    if(result||errno!=1234){std::fprintf(out,"FAIL syslog fixture=%d native_errno=%d\n",result,errno);return 1;}
    char sysdata[8192]{};ssize_t sysbytes=pread(fd,sysdata,sizeof(sysdata)-1,begin);
    const char* sysprefix="[0:6] changed: value -17 1.25 123456789abcdef0\n"
        "[0:5] changed: Permission denied literal=%m number=42\n"
        "[0:4] changed: va-list 3.5 42\n";
    if(sysbytes<=0||std::strncmp(sysdata,sysprefix,std::strlen(sysprefix)))passed=false;
    for(int priority=0;priority<8;++priority){char expected[96];int native=priority<=3?6:priority==4?5:priority<=6?4:3;
        std::snprintf(expected,sizeof(expected),"[0:%d] changed: priority=%d\n",native,priority);
        const char* found=std::strstr(sysdata,expected);if(!found||std::strstr(found+1,expected))passed=false;}
    if(!std::strstr(sysdata,"[0:6] changed: enabled\n")||std::strstr(sysdata,"filtered")||!std::strstr(sysdata,"[0:4] cordial-log-probe: after close\n"))passed=false;
    const char* longline=std::strstr(sysdata,"[0:4] cordial-log-probe: ");
    if(longline)longline=std::strstr(longline+1,"[0:4] cordial-log-probe: ");
    if(!longline)passed=false;
    else{longline+=std::strlen("[0:4] cordial-log-probe: ");for(int i=0;i<1023;++i)if(longline[i]!='z')passed=false;if(longline[1023]!='\n')passed=false;}
    if(cordial::syslog_dropped_messages()!=1)passed=false; // Unsupported binary128 format.
    uint64_t dropped=cordial::syslog_dropped_messages();
    cordial::android_log_descriptor(-1);
    if(!syslog_test||syslog_test()||cordial::syslog_dropped_messages()!=dropped+15)passed=false;
    std::fprintf(out,"%s syslog tags/priorities/mask/variadic ABI/Android %%m/truncation/errno/write-failure accounting\n",passed?"PASS":"FAIL");
    cordial::android_log_descriptor(-1);
    if (!test || test() == 0) passed = false; // A failed write must not claim success.
    close(fd);
    if (linker::dlclose(guest)) passed = false;
    std::fprintf(out, "%s Android logging/variadic ABI/four workers/write failure; no client startup\n", passed ? "PASS" : "FAIL");
    if (out != stdout) std::fclose(out);
    return passed ? 0 : 1;
}
