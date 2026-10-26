#include <cstdio>
#include <cstring>
#include <cerrno>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <orbis/Net.h>
#include <orbis/Sysmodule.h>
int main(){
    FILE* out=std::fopen("/data/cordial-dns-backend-probe.log","w");
    if(!out)return 1;std::setvbuf(out,nullptr,_IONBF,0);
    int module=sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET);
    int init=sceNetInit();
    std::fprintf(out,"network module=%x init=%x\n",module,init);
    if(module<0||init<0)return 1;
    struct hostent entry{},*result=nullptr;char buffer[8192];int error=0;
    int rc=gethostbyname_r("127.2.3.4",&entry,buffer,sizeof(buffer),&result,&error);
    const unsigned char expected[]={127,2,3,4};
    std::fprintf(out,"numeric rc=%d h_error=%d result=%d\n",rc,error,result!=nullptr);
    if(rc||!result||result->h_addrtype!=AF_INET||result->h_length!=4||!result->h_addr_list||!result->h_addr_list[0]||std::memcmp(result->h_addr_list[0],expected,4))return 1;
    struct {unsigned before;OrbisNetDnsInfo info;unsigned after;} dns{0x12345678,{0xa5a5a5a5,0xa5a5a5a5},0x87654321};
    if(sceNetGetDnsInfo(nullptr,0)!=static_cast<int>(0x8041010eu)||
       sceNetGetDnsInfo(&dns.info,1)!=static_cast<int>(0x80410116u)||
       dns.info.primary_dns!=0xa5a5a5a5||dns.info.secondary_dns!=0xa5a5a5a5){
        std::fprintf(out,"FAIL DNS argument rejection/untouched output\n");return 1;
    }
    rc=sceNetGetDnsInfo(&dns.info,0);
    bool valid=rc>=1&&rc<=2&&dns.info.primary_dns!=0&&dns.info.primary_dns!=0xa5a5a5a5&&dns.before==0x12345678&&dns.after==0x87654321;
    std::fprintf(out,"%s DNS configuration result=%x written=%d canaries=%d\n",valid?"PASS":"FAIL",rc,dns.info.primary_dns!=0xa5a5a5a5,dns.before==0x12345678&&dns.after==0x87654321);
    if(!valid)return 1;
    int fd=socket(AF_INET,SOCK_DGRAM,0);int flags=fd<0?-1:fcntl(fd,F_GETFL);
    bool nonblocking=flags>=0&&fcntl(fd,F_SETFL,flags|O_NONBLOCK|0x100000|O_CLOEXEC)==0&&
        (fcntl(fd,F_GETFL)&O_NONBLOCK)!=0&&
        (fcntl(fd,F_GETFD)&FD_CLOEXEC)==0&&fcntl(fd,F_SETFD,FD_CLOEXEC)==0&&
        (fcntl(fd,F_GETFD)&FD_CLOEXEC)!=0;
    int closed=fd<0?-1:close(fd);
    std::fprintf(out,"%s native UDP descriptor flags flags=%d closed=%d\n",nonblocking&&closed==0?"PASS":"FAIL",flags,closed);
    if(!nonblocking||closed)return 1;
    result=nullptr;error=0;errno=0;
    rc=gethostbyname_r("example.com",&entry,buffer,sizeof(buffer),&result,&error);
    std::fprintf(out,"DNS name rc=%d h_error=%d errno=%d result=%d\n",rc,error,errno,result!=nullptr);
    if(rc||!result||result->h_addrtype!=AF_INET||result->h_length!=4||!result->h_addr_list||!result->h_addr_list[0])return 1;
    std::fprintf(out,"PASS native DNS numeric/configuration/real name lookup\n");std::fclose(out);return 0;
}
