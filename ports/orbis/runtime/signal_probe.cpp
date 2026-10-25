#include <cstdio>
#include <signal.h>
#include <pthread.h>
#include <cerrno>
int main() {
    FILE* out=stdout;
#ifdef CORDIAL_ORBIS
    out=std::fopen("/data/cordial-signal-probe.log","w");if(!out)return 1;
#endif
    std::setvbuf(out,nullptr,_IONBF,0);
    sigset_t original{},blocked{},observed{};
    int result=pthread_sigmask(SIG_SETMASK,nullptr,&original);
    std::fprintf(out,"QUERY result=%d errno=%d native_USR1=%d mask_bytes=%zu\n",result,errno,SIGUSR1,sizeof(sigset_t));
    if(result)return 1;
    if(sigemptyset(&blocked)||sigaddset(&blocked,SIGUSR1))return 1;
    result=pthread_sigmask(SIG_BLOCK,&blocked,nullptr);
    if(result){std::fprintf(out,"FAIL block=%d\n",result);return 1;}
    result=pthread_sigmask(SIG_SETMASK,nullptr,&observed);
    int membership=sigismember(&observed,SIGUSR1);
    int restored=pthread_sigmask(SIG_SETMASK,&original,nullptr);
    std::fprintf(out,"BLOCK query=%d member=%d restore=%d\n",result,membership,restored);
    if(result||membership!=1||restored)return 1;
    if(pthread_sigmask(SIG_SETMASK,nullptr,&observed)||sigismember(&observed,SIGUSR1)!=sigismember(&original,SIGUSR1))return 1;
    std::fprintf(out,"PASS native signal mask query/block/readback/restore; no signal delivered\n");
    if(out!=stdout)std::fclose(out);return 0;
}
