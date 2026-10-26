#include <mcpelauncher/linker.h>
#include "providers.h"
#include "terminals.h"
#include "terminal_abi.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <sys/socket.h>
#include <cerrno>
#include <sys/ioctl.h>
extern "C" int cordial_native_network_ready();
static FILE* output;
namespace {
int (*real_get)(int,void*);
int (*real_set)(int,int,const void*);
int ignore_set(int fd,int action,const void* p){
    cordial::terminal::Android current;
    if(action<0||action>2||real_get(fd,&current))return real_set(fd,action,p);
    return 0;
}
int fake_get(int fd,void* p){int rc=real_get(fd,p);if(!rc)std::memset(p,0,36);return rc;}
bool conversion(){
    using namespace cordial::terminal;
    Bsd n{};n.input=0x300;n.output=3;n.control=0xb00;n.local=0x188;n.input_speed=n.output_speed=9600;
    std::memset(n.characters,255,20);n.characters[8]=3;n.characters[0]=4;n.characters[16]=1;n.characters[17]=0;n.characters[18]=20;
    Android a{};if(!from_bsd(n,a)||a.input!=0x500||a.output!=5||a.control!=0xbd||a.local!=11||a.characters[0]!=3||a.characters[4]!=4||a.characters[6]!=1||a.characters[5]!=0||a.characters[7]!=0)return false;
    Bsd copy=n;if(!to_bsd(a,copy)||std::memcmp(&copy,&n,sizeof(n)))return false;
    Android saved=a;n.input|=0x80000000;if(from_bsd(n,a)||std::memcmp(&a,&saved,sizeof(a)))return false;
    a=saved;a.line=1;Bsd before=copy;if(to_bsd(a,copy)||std::memcmp(&copy,&before,sizeof(copy)))return false;
    a=saved;a.output=0x800;if(to_bsd(a,copy)||std::memcmp(&copy,&before,sizeof(copy)))return false;
    a=saved;a.control=(a.control&~0x100fu)|0x1002;
    if(!to_bsd(a,copy)||copy.output_speed!=115200||copy.input_speed!=115200||copy.characters[18]!=20)return false;
    a.control=(a.control&~0x100f0000u)|(13u<<16);
    if(!to_bsd(a,copy)||copy.input_speed!=9600||copy.output_speed!=115200)return false;
    Android back{};if(!from_bsd(copy,back)||back.control!=a.control)return false;
    // BSD has one-sided RTS/CTS modes without an Android CRTSCTS equivalent.
    copy.control|=0x10000;back=saved;
    if(from_bsd(copy,back)||std::memcmp(&back,&saved,sizeof(back)))return false;
    return true;
}
}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    output=std::fopen("/data/cordial-terminals-probe.log","w");
#else
    output=stdout;
#endif
    if(!output)return 2;std::setvbuf(output,nullptr,_IONBF,0);
    if(!conversion()){std::fprintf(output,"FAIL terminal BSD conversion vectors\n");return 1;}
#ifdef CORDIAL_ORBIS
    int master=open("/dev/ptmx",O_RDWR|O_NOCTTY|O_NONBLOCK);
    char name[128]{};struct Name {int length;int padding;char* buffer;} request{sizeof(name)-5,0,name+5};
    std::memcpy(name,"/dev/",5);
    if(master<0||::ioctl(master,0x2000741cUL,nullptr)||::ioctl(master,0x80106678UL,&request)){
        std::fprintf(output,"FAIL native PTY allocation errno=%d\n",errno);return 2;
    }
    int slave=open(name,O_RDWR|O_NOCTTY|O_NONBLOCK);
    FILE* temporary=std::fopen("/data/cordial-terminal-file","w+");
#else
    int master=posix_openpt(O_RDWR|O_NOCTTY|O_NONBLOCK);if(master<0||grantpt(master)||unlockpt(master))return 2;
    int slave=open(ptsname(master),O_RDWR|O_NOCTTY|O_NONBLOCK);
    FILE* temporary=tmpfile();
#endif
    if(!cordial_native_network_ready())return 2;
    int pipefd[2];int socketfd=socket(AF_INET,SOCK_STREAM,0);
    if(slave<0||!temporary||pipe(pipefd)||socketfd<0){std::fprintf(output,"FAIL terminal fixture handles errno=%d\n",errno);return 2;}
    linker::init();auto symbols=cordial::libc_symbols();auto terminal=cordial::terminal_symbols();
    real_get=reinterpret_cast<int(*)(int,void*)>(terminal.at("tcgetattr"));
    real_set=reinterpret_cast<int(*)(int,int,const void*)>(terminal.at("tcsetattr"));
    if(std::getenv("CORDIAL_TERMINAL_IGNORE_SET"))terminal["tcsetattr"]=reinterpret_cast<void*>(&ignore_set);
    if(std::getenv("CORDIAL_TERMINAL_FAKE_GET"))terminal["tcgetattr"]=reinterpret_cast<void*>(&fake_get);
    for(const auto& entry:terminal)symbols[entry.first]=entry.second;linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_terminals_guest.so",2);if(!guest){std::fprintf(output,"FAIL terminal load: %s\n",linker::dlerror());return 2;}
    auto test=reinterpret_cast<int(*)(int,int,int,int,int)>(linker::dlsym(guest,"cordial_terminals_test"));if(!test)return 2;
    errno=1234;int rc=test(master,slave,fileno(temporary),pipefd[0],socketfd);bool isolated=errno==1234;
    std::fprintf(output,"%s Android terminal result=%d native_errno_preserved=%d\n",rc||!isolated?"FAIL":"PASS",rc,isolated);
    close(master);close(slave);close(pipefd[0]);close(pipefd[1]);close(socketfd);fclose(temporary);
    if(rc||!isolated||linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android terminal PTY raw/canonical/echo/speeds/flush/errors\n");if(output!=stdout)std::fclose(output);return 0;
}
