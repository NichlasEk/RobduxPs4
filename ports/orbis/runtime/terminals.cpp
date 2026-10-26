#include "terminals.h"
#include "terminal_abi.h"
#include "error.h"
#include <sys/ioctl.h>
#include <cstring>
#include <cerrno>
extern "C" int* cordial_guest_errno();
namespace cordial::terminal {
namespace {
struct Bit {uint32_t android,bsd;};
constexpr Bit input[]={{1,1},{2,2},{4,4},{8,8},{16,16},{32,32},{64,64},{128,128},{256,256},{1024,512},{2048,2048},{4096,1024},{8192,8192}};
constexpr Bit output[]={{1,1},{4,2},{8,16},{16,32},{32,64},{0x1800,4}};
constexpr Bit control[]={{0x30,0x300},{0x40,0x400},{0x80,0x800},{0x100,0x1000},{0x200,0x2000},{0x400,0x4000},{0x800,0x8000},{0x80000000,0x30000}};
constexpr Bit local[]={{1,128},{2,256},{8,8},{16,2},{32,4},{64,16},{128,0x80000000},{256,0x400000},{512,64},{1024,32},{2048,1},{4096,0x800000},{16384,0x20000000},{32768,1024},{65536,2048}};
constexpr int characters[]={8,9,3,5,0,17,16,-1,12,13,10,1,6,15,4,14,2,-1,-1};
constexpr uint32_t speeds[]={0,50,75,110,134,150,200,300,600,1200,1800,2400,4800,9600,19200,38400,57600,115200,230400,460800,500000,576000,921600,1000000,1152000,1500000,2000000,2500000,3000000,3500000,4000000};
bool decode(uint32_t bits,uint32_t& speed){unsigned i=bits<16?bits:bits>=0x1001&&bits<=0x100f?bits-0x1001+16:99;if(i>=sizeof(speeds)/sizeof(*speeds))return false;speed=speeds[i];return true;}
bool encode(uint32_t speed,uint32_t& bits){for(unsigned i=0;i<sizeof(speeds)/sizeof(*speeds);++i)if(speeds[i]==speed){bits=i<16?i:i-16+0x1001;return true;}return false;}
template<size_t N>bool convert(uint32_t in,uint32_t& out,const Bit(&map)[N],bool to_bsd){
    out=0;for(auto b:map){uint32_t a=to_bsd?b.android:b.bsd,d=to_bsd?b.bsd:b.android;uint32_t value=in&a;
        if(value){
            // Character size is a two-bit enum, unlike paired flow/tab flags.
            if(b.android==0x30&&b.bsd==0x300)out|=to_bsd?value<<4:value>>4;
            else {if(value!=a)return false;out|=d;}
        }in&=~a;
    }return in==0;
}
}
bool from_bsd(const Bsd& n,Android& result){
    Android a{};uint32_t os,is;
    if(!convert(n.input,a.input,input,false)||!convert(n.output,a.output,output,false)||!convert(n.control,a.control,control,false)||!convert(n.local,a.local,local,false)||!encode(n.output_speed,os)||!encode(n.input_speed,is))return false;
    a.control|=os;if(n.input_speed!=n.output_speed)a.control|=is<<16;
    for(unsigned i=0;i<19;++i)if(characters[i]>=0){auto c=n.characters[characters[i]];a.characters[i]=(i!=5&&i!=6&&c==255)?0:c;}
    result=a;return true;
}
bool to_bsd(const Android& a,Bsd& result){
    // Preserve BSD-only character slots; do not disable e.g. VSTATUS on update.
    Bsd n=result;uint32_t is;
    if(a.line||!convert(a.input,n.input,input,true)||!convert(a.output,n.output,output,true)||!convert(a.control&~0x100f100fu,n.control,control,true)||!convert(a.local,n.local,local,true)||!decode(a.control&0x100f,n.output_speed)||!decode((a.control>>16)&0x100f,is))return false;
    n.input_speed=is?is:n.output_speed;
    for(unsigned i=0;i<19;++i){auto c=a.characters[i];if(characters[i]<0){if(c)return false;continue;}n.characters[characters[i]]=(i!=5&&i!=6&&!c)?255:c;}
    result=n;return true;
}
}
namespace {
using cordial::terminal::Android;
using cordial::terminal::Bsd;
struct Error {int saved=errno;~Error(){errno=saved;}int finish(int rc){if(rc<0)*cordial_guest_errno()=cordial::guest_error(errno?errno:EIO,false);return rc;}};
int fail(int e){*cordial_guest_errno()=e;return -1;}
int get(int fd,void* out){
    Error e;if(!out)return fail(14);Android a{};errno=0;
#ifdef CORDIAL_ORBIS
    Bsd native{};int rc=e.finish(::ioctl(fd,0x402c7413UL,&native));if(rc<0)return rc;
    if(!cordial::terminal::from_bsd(native,a))return fail(95);
#else
    // Linux kernel TCGETS uses the 36-byte record, unlike glibc's public one.
    int rc=e.finish(::ioctl(fd,0x5401UL,&a));if(rc<0)return rc;
#endif
    std::memcpy(out,&a,sizeof(a));return 0;
}
int set(int fd,int action,const void* in){
    Error e;if(action<0||action>2)return fail(22);if(!in)return fail(14);
    Android a;std::memcpy(&a,in,sizeof(a));errno=0;
#ifdef CORDIAL_ORBIS
    Bsd native{};int rc=e.finish(::ioctl(fd,0x402c7413UL,&native));if(rc<0)return rc;
    if(!cordial::terminal::to_bsd(a,native))return fail(95);
    errno=0;return e.finish(::ioctl(fd,0x802c7414UL+action,&native));
#else
    return e.finish(::ioctl(fd,0x5402UL+action,&a));
#endif
}
}
namespace cordial {
int terminal_ioctl(int fd,unsigned command,void* record){if(command==0x5401)return get(fd,record);if(command>=0x5402&&command<=0x5404)return set(fd,command-0x5402,record);return fail(25);}
Symbols terminal_symbols(){return {{"tcgetattr",reinterpret_cast<void*>(&get)},{"tcsetattr",reinterpret_cast<void*>(&set)}};}}
