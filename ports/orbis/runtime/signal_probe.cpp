#include "native_signals.h"
#include <cstdio>
#include <signal.h>
#include <pthread.h>
#include <cerrno>
#include <cstring>
int main() {
    FILE* out=stdout;
#ifdef CORDIAL_ORBIS
    out=std::fopen("/data/cordial-signal-probe.log","w");if(!out)return 1;
#endif
    std::setvbuf(out,nullptr,_IONBF,0);
    sigset_t original{},blocked{},observed{};
    int result=pthread_sigmask(cordial::native_signal::replace,nullptr,&original);
    std::fprintf(out,"QUERY result=%d errno=%d native_USR1=%d mask_bytes=%zu\n",result,errno,cordial::native_signal::usr1,sizeof(sigset_t));
    if(result)return 1;
    if(sigemptyset(&blocked)||sigaddset(&blocked,cordial::native_signal::usr1))return 1;
    result=pthread_sigmask(cordial::native_signal::block,&blocked,nullptr);
    if(result){std::fprintf(out,"FAIL block=%d\n",result);return 1;}
    result=pthread_sigmask(cordial::native_signal::replace,nullptr,&observed);
    int membership=sigismember(&observed,cordial::native_signal::usr1);
    int restored=pthread_sigmask(cordial::native_signal::replace,&original,nullptr);
    std::fprintf(out,"BLOCK query=%d member=%d restore=%d\n",result,membership,restored);
    if(result||membership!=1||restored)return 1;
    if(pthread_sigmask(cordial::native_signal::replace,nullptr,&observed)||sigismember(&observed,cordial::native_signal::usr1)!=sigismember(&original,cordial::native_signal::usr1))return 1;
    sigset_t other{},single{},both{},guarded{};
    if(sigemptyset(&other)||sigaddset(&other,cordial::native_signal::usr2)||sigemptyset(&single)||sigaddset(&single,cordial::native_signal::usr1))return 1;
    if(pthread_sigmask(cordial::native_signal::replace,&single,nullptr)||pthread_sigmask(cordial::native_signal::block,&other,nullptr)||pthread_sigmask(cordial::native_signal::replace,nullptr,&both))return 1;
    if(sigismember(&both,cordial::native_signal::usr1)!=1||sigismember(&both,cordial::native_signal::usr2)!=1)return 1;
    if(pthread_sigmask(cordial::native_signal::replace,&single,nullptr)||pthread_sigmask(cordial::native_signal::replace,nullptr,&observed))return 1;
    if(sigismember(&observed,cordial::native_signal::usr1)!=1||sigismember(&observed,cordial::native_signal::usr2)!=0)return 1;
    if(pthread_sigmask(cordial::native_signal::unblock,&single,nullptr))return 1;
    if(sigprocmask(cordial::native_signal::block,&other,nullptr)||pthread_sigmask(cordial::native_signal::replace,nullptr,&observed)||sigismember(&observed,cordial::native_signal::usr2)!=1)return 1;
    std::memset(&guarded,0x5a,sizeof(guarded));sigset_t unchanged=guarded;errno=77;
    if(pthread_sigmask(99,&single,&guarded)!=EINVAL||errno!=77||std::memcmp(&guarded,&unchanged,sizeof(guarded)))return 1;
    if(sigprocmask(99,&single,&guarded)!=-1||errno!=EINVAL||std::memcmp(&guarded,&unchanged,sizeof(guarded)))return 1;
    if(pthread_sigmask(cordial::native_signal::replace,&original,nullptr)||pthread_sigmask(cordial::native_signal::replace,nullptr,&observed)||std::memcmp(&original,&observed,sizeof(original)))return 1;
    std::fprintf(out,"PASS native mask replace/unblock/process-mask/errors/unchanged output\n");
    std::fprintf(out,"PASS native signal mask query/block/readback/restore; no signal delivered\n");
    if(out!=stdout)std::fclose(out);return 0;
}
