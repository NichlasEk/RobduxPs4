#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <sys/socket.h>
#include <poll.h>
#include <cstdint>
#include <netinet/in.h>
#include <unistd.h>
extern "C" int cordial_native_network_ready();
static int native_shutdown(int fd){int saved=errno;int rc=::shutdown(fd,SHUT_WR);errno=saved;return rc;}
#ifndef CORDIAL_ORBIS
#include <sys/wait.h>
#include <sys/resource.h>
#include <signal.h>
static void ignored_set(int,void*,size_t){}
static int zero_select(int,void*,void*,void*,void*){return 0;}
static int zero_poll(void*,uint32_t,int){return 0;}
#endif
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-poll-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    int pipefd[2];if(::pipe(pipefd)){std::fprintf(output,"FAIL pipe errno=%d\n",errno);return 1;}
    if(!cordial_native_network_ready())return 1;
    int listener=::socket(AF_INET,SOCK_STREAM,0),peer=-1,stream=-1;
    sockaddr_in address{};address.sin_family=AF_INET;
#ifdef CORDIAL_ORBIS
    address.sin_len=sizeof(address);
#endif
    const unsigned char ip[]={127,0,0,1};std::memcpy(&address.sin_addr,ip,4);
    socklen_t length=sizeof(address);
    if(listener<0||::bind(listener,reinterpret_cast<sockaddr*>(&address),length)||::getsockname(listener,reinterpret_cast<sockaddr*>(&address),&length)||::listen(listener,1)){
        std::fprintf(output,"FAIL TCP listener errno=%d\n",errno);return 1;}
    peer=::socket(AF_INET,SOCK_STREAM,0);
    if(peer<0||::connect(peer,reinterpret_cast<sockaddr*>(&address),length)||(stream=::accept(listener,nullptr,nullptr))<0){std::fprintf(output,"FAIL TCP pair errno=%d\n",errno);return 1;}
    ::close(listener);
    linker::init();auto symbols=cordial::libc_symbols();
#ifndef CORDIAL_ORBIS
    if(std::getenv("CORDIAL_SELECT_IGNORE"))symbols["select"]=reinterpret_cast<void*>(&zero_select);
    if(std::getenv("CORDIAL_FDSET_IGNORE"))symbols["__FD_SET_chk"]=reinterpret_cast<void*>(&ignored_set);
    if(std::getenv("CORDIAL_POLL_NEGATIVE_ZERO"))symbols["poll"]=reinterpret_cast<void*>(&zero_poll);
#endif
    symbols.emplace("cordial_poll_shutdown",reinterpret_cast<void*>(&native_shutdown));
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_poll_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL poll load %s\n",linker::dlerror());return 1;}
    auto bits=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_fdset_test"));
    errno=1234;int bit_result=bits?bits():-1;bool bits_isolated=errno==1234;
    std::fprintf(output,"%s Android fdset result=%d native_errno_preserved=%d\n",bit_result||!bits_isolated?"FAIL":"PASS",bit_result,bits_isolated);
    if(bit_result||!bits_isolated)return 1;
#ifndef CORDIAL_ORBIS
    auto fatal=reinterpret_cast<int(*)(int)>(linker::dlsym(guest,"cordial_fdset_fatal"));
    for(int mode=0;mode<9;++mode){
        pid_t child=fork();if(child==0){struct rlimit limit{0,0};setrlimit(RLIMIT_CORE,&limit);if(fatal)fatal(mode);_exit(101);}
        int status=0;if(child<0||waitpid(child,&status,0)!=child||!WIFSIGNALED(status)||WTERMSIG(status)!=SIGABRT)return 1;
    }
    std::fprintf(output,"PASS Android fdset nine invalid ranges/capacities terminate with SIGABRT\n");
#endif
    auto selection=reinterpret_cast<int(*)(int,int,int,int,int)>(linker::dlsym(guest,"cordial_select_test"));
#ifdef CORDIAL_ORBIS
    FILE* ordinary=std::fopen("/data/cordial-select-file","w+b");
#else
    FILE* ordinary=std::tmpfile();
#endif
    if(!ordinary)return 1;
    errno=1234;int selected=selection?selection(pipefd[0],pipefd[1],stream,peer,::fileno(ordinary)):-1;bool select_isolated=errno==1234;
    std::fprintf(output,"%s Android select result=%d native_errno_preserved=%d\n",selected||!select_isolated?"FAIL":"PASS",selected,select_isolated);
    std::fclose(ordinary);
#ifdef CORDIAL_ORBIS
    std::remove("/data/cordial-select-file");
#endif
    if(selected||!select_isolated)return 1;
    auto test=reinterpret_cast<int(*)(int,int,int,int)>(linker::dlsym(guest,"cordial_poll_test"));
    errno=1234;int result=test?test(pipefd[0],pipefd[1],stream,peer):-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android poll result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    if(!result){
    errno=0;bool bad_fd=::shutdown(-1,SHUT_WR)==-1&&errno==EBADF;
    errno=0;bool non_socket=::shutdown(::fileno(output),SHUT_WR)==-1&&errno==ENOTSOCK;
    errno=0;bool bad_how=::shutdown(peer,3)==-1&&errno==EINVAL;
    int idle=::socket(AF_INET,SOCK_STREAM,0);errno=0;
    bool not_connected=idle>=0&&::shutdown(idle,SHUT_WR)==-1&&errno==ENOTCONN;
    if(idle>=0)::close(idle);
    if(!bad_fd||!non_socket||!bad_how||!not_connected){std::fprintf(output,"FAIL native shutdown errors fd=%d socket=%d how=%d disconnected=%d\n",bad_fd,non_socket,bad_how,not_connected);return 1;}
    }
    if(result){::close(pipefd[0]);::close(pipefd[1]);}::close(stream);::close(peer);
    if(result||!isolated||linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android poll flags/pipe/TCP/UDP/readiness/timeouts/HUP/NVAL/bounds\n");
    if(output!=stdout)std::fclose(output);return 0;
}
