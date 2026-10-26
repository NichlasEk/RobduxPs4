#include "event_counter.h"
#include "providers.h"
#include "error.h"
#include "message_abi.h"
#include "message_errors.h"
#include "socket_address.h"
#include <sys/socket.h>
#include <sys/uio.h>
#include <sys/time.h>
#include <cerrno>
#include <climits>
#include <vector>
#include <new>
#include <algorithm>
#include <mutex>
#include <unordered_map>
#include <poll.h>
#include <ctime>
#include <fcntl.h>
#include <unistd.h>
extern "C" int* cordial_guest_errno();
#ifdef CORDIAL_ORBIS
extern "C" ssize_t native_send_message(int,const cordial::net::OrbisMessage*,int) __asm__("sendmsg");
extern "C" ssize_t native_receive_message(int,cordial::net::OrbisMessage*,int) __asm__("recvmsg");
#endif
namespace {
std::mutex error_mutex;
std::unordered_map<int,int> pending_errors;
std::vector<cordial::net::MessageWake*> waiters;
bool prepare_error(int fd){try{std::lock_guard<std::mutex> guard(error_mutex);pending_errors.emplace(fd,0);return true;}catch(const std::bad_alloc&){return false;}}
void defer_error(int fd,int error){
    std::lock_guard<std::mutex> guard(error_mutex);auto it=pending_errors.find(fd);
    if(it==pending_errors.end())return;it->second=error;
    for(auto* waiter:waiters)for(size_t i=0;i<waiter->count;++i)if(waiter->descriptors[i].fd==fd){
        const unsigned char byte=1;ssize_t result;do{result=::write(waiter->write_fd,&byte,1);}while(result<0&&errno==EINTR);
        break; // A full nonblocking pipe is already readable.
    }
}
}
namespace cordial::net {
bool has_message_error(int fd){std::lock_guard<std::mutex> guard(error_mutex);auto it=pending_errors.find(fd);return it!=pending_errors.end()&&it->second;}
unsigned message_waiters(int fd){std::lock_guard<std::mutex> guard(error_mutex);unsigned result=0;for(auto* waiter:waiters)for(size_t i=0;i<waiter->count;++i)if(waiter->descriptors[i].fd==fd){++result;break;}return result;}
int register_message_wake(MessageWake& waiter,const pollfd* descriptors,size_t count){
    if(!count)return 0;
    int pair[2];if(::pipe(pair))return -1;
    for(int fd:pair){int flags=::fcntl(fd,F_GETFL);if(flags<0||::fcntl(fd,F_SETFL,flags|O_NONBLOCK)||::fcntl(fd,F_SETFD,FD_CLOEXEC)){int saved=errno;::close(pair[0]);::close(pair[1]);errno=saved;return -1;}}
    waiter.read_fd=pair[0];waiter.write_fd=pair[1];waiter.descriptors=descriptors;waiter.count=count;
    try{std::lock_guard<std::mutex> guard(error_mutex);waiters.push_back(&waiter);}
    catch(const std::bad_alloc&){::close(pair[0]);::close(pair[1]);waiter.read_fd=waiter.write_fd=-1;errno=ENOMEM;return -1;}
    return 0;
}
void unregister_message_wake(MessageWake& waiter){
    if(waiter.read_fd<0)return;
    {std::lock_guard<std::mutex> guard(error_mutex);auto it=std::find(waiters.begin(),waiters.end(),&waiter);if(it!=waiters.end())waiters.erase(it);}
    ::close(waiter.read_fd);::close(waiter.write_fd);waiter.read_fd=waiter.write_fd=-1;
}
int take_message_error(int fd){std::lock_guard<std::mutex> guard(error_mutex);auto it=pending_errors.find(fd);if(it==pending_errors.end())return 0;int result=it->second;it->second=0;return result;}
void forget_message_error(int fd){std::lock_guard<std::mutex> guard(error_mutex);pending_errors.erase(fd);}
}
namespace {
using namespace cordial::net;
struct Error {int saved=errno;Error(){errno=0;}~Error(){errno=saved;}};
ssize_t fail(int e){*cordial_guest_errno()=e;return -1;}
ssize_t native_failure(){return fail(cordial::guest_error(errno?errno:EIO,false));}
int flags(int guest,int& native){
    if(guest&~(2|0x40|0x100|0x4000))return 95;
#ifdef CORDIAL_ORBIS
    native=(guest&2)|((guest&0x40)?0x80:0)|((guest&0x100)?0x40:0)|((guest&0x4000)?0x20000:0);
#else
    native=guest;
#endif
    return 0;
}
int vectors(const GuestMessage& message,std::vector<iovec>& native){
    static_assert(sizeof(iovec)==16&&offsetof(iovec,iov_len)==8,"Android/native iovec ABI");
    if(message.vector_count>1024)return 90;
    if(message.vector_count&&!message.vectors)return 14;
    native.resize(message.vector_count);size_t total=0;
    for(size_t i=0;i<native.size();++i){
        std::memcpy(&native[i],static_cast<const unsigned char*>(message.vectors)+i*16,16);
        if(native[i].iov_len&&!native[i].iov_base)return 14;
        if(native[i].iov_len>size_t(INT_MAX)-total)return 90;
        total+=native[i].iov_len;
    }
    return 0;
}
ssize_t send_message(int fd,const GuestMessage* message,int options){
    if(cordial::events::owns(fd))return fail(88);
    Error error;if(!message)return fail(14);int native_flags,invalid=flags(options,native_flags);if(invalid)return fail(invalid);
    // Local pairs do not imply SCM_RIGHTS/credential support. Never forward
    // Android control records as arbitrary BSD ancillary layouts.
    if(message->control_size)return fail(message->control?95:14);
    try {
        std::vector<iovec> entries;if((invalid=vectors(*message,entries)))return fail(invalid);
        Address address{};socklen_t length=0;
        if(message->name&&(invalid=input(message->name,message->name_length,address,length)))return fail(invalid);
#ifdef CORDIAL_ORBIS
        OrbisMessage native{message->name?&address:nullptr,length,entries.data(),static_cast<int>(entries.size()),nullptr,0,0};
        ssize_t result=native_send_message(fd,&native,native_flags);
#else
        msghdr native{};native.msg_name=message->name?&address:nullptr;native.msg_namelen=length;
        native.msg_iov=entries.data();native.msg_iovlen=entries.size();
        ssize_t result=::sendmsg(fd,&native,native_flags);
#endif
        return result<0?native_failure():result;
    }catch(const std::bad_alloc&){return fail(12);}
}
ssize_t receive_message(int fd,GuestMessage* message,int options){
    if(cordial::events::owns(fd))return fail(88);
    Error error;int pending=take_message_error(fd);if(pending)return fail(pending);if(!message)return fail(14);int native_flags,invalid=flags(options,native_flags);if(invalid)return fail(invalid);
    if(message->control_size&&!message->control)return fail(14);
    if(message->control_size>65536)return fail(105);
    try {
        std::vector<iovec> entries;if((invalid=vectors(*message,entries)))return fail(invalid);
        // Capture complete native controls before applying Android truncation.
        // Only SO_TIMESTAMP can currently enable ancillary data on our sockets.
        std::vector<unsigned char> control(message->control_size?65536:0);
        Address address{};socklen_t address_size=sizeof(address);size_t control_size;int received_flags;
#ifdef CORDIAL_ORBIS
        OrbisMessage native{message->name?&address:nullptr,address_size,entries.data(),static_cast<int>(entries.size()),control.data(),static_cast<uint32_t>(control.size()),0};
        ssize_t result=native_receive_message(fd,&native,native_flags);
        address_size=native.name_length;control_size=native.control_size;
        received_flags=(native.flags&1)|((native.flags&8)?0x80:0)|((native.flags&0x10)?0x20:0)|((native.flags&0x20)?8:0);
#else
        msghdr native{};native.msg_name=message->name?&address:nullptr;native.msg_namelen=address_size;
        native.msg_iov=entries.data();native.msg_iovlen=entries.size();native.msg_control=control.data();native.msg_controllen=control.size();
        ssize_t result=::recvmsg(fd,&native,native_flags);
        address_size=native.msg_namelen;control_size=native.msg_controllen;received_flags=native.msg_flags;
#endif
        if(result<0)return native_failure();
        if(control_size>control.size())return fail(5);
        size_t used=0;
        for(size_t position=0;position<control_size;){
            if(control_size-position<16)return fail(5);
            const auto* p=control.data()+position;size_t length;int level,type;
#ifdef CORDIAL_ORBIS
            OrbisControl header;std::memcpy(&header,p,sizeof(header));length=header.length;level=header.level;type=header.type;
            if(level!=0xffff||type!=2)return fail(95);
#else
            std::memcpy(&length,p,8);std::memcpy(&level,p+8,4);std::memcpy(&type,p+12,4);
            if(level!=SOL_SOCKET||type!=SCM_TIMESTAMP)return fail(95);
#endif
            if(length!=32||length>control_size-position)return fail(5);
            size_t available=message->control_size-used;
            if(available<32)received_flags|=8;
            if(available>=16){
                size_t copied=std::min(available,length);auto* destination=static_cast<unsigned char*>(message->control)+used;
                std::memcpy(destination,&copied,8);int android_level=1,android_type=29;
                std::memcpy(destination+8,&android_level,4);std::memcpy(destination+12,&android_type,4);
                std::memcpy(destination+16,p+16,copied-16);used+=copied;
            }
            position+=32;
        }
        if(message->name&&address_size){uint32_t capacity=message->name_length;if((invalid=output(address,address_size,message->name,&capacity)))return fail(invalid);message->name_length=capacity;}
        else message->name_length=0;
        message->control_size=used;message->flags=received_flags;return result;
    }catch(const std::bad_alloc&){return fail(12);}
}
bool monotonic(int64_t& value){
    timespec stamp{};
#ifdef CORDIAL_ORBIS
    constexpr int clock=4;
#else
    constexpr int clock=CLOCK_MONOTONIC;
#endif
    if(::clock_gettime(clock,&stamp))return false;
    if(stamp.tv_sec<0||stamp.tv_sec>(INT64_MAX-stamp.tv_nsec)/1000000000){errno=EOVERFLOW;return false;}
    value=stamp.tv_sec*1000000000+stamp.tv_nsec;return true;
}
int validate_socket(int fd){if(cordial::events::owns(fd)){errno=ENOTSOCK;return -1;}int type=0;socklen_t length=sizeof(type);return ::getsockopt(fd,SOL_SOCKET,SO_TYPE,&type,&length);}
int send_messages(int fd,GuestMultiMessage* messages,unsigned count,int options){
    Error error;int saved=*cordial_guest_errno();
    if(validate_socket(fd))return native_failure();
    count=std::min(count,1024u);
    if(count&&(!messages||reinterpret_cast<uintptr_t>(messages)>UINTPTR_MAX-size_t(count)*sizeof(*messages)))return fail(14);
    for(unsigned i=0;i<count;++i){
        ssize_t result=send_message(fd,&messages[i].message,options);
        if(result<0){if(i){*cordial_guest_errno()=saved;return i;}return -1;}
        messages[i].length=static_cast<uint32_t>(result);
    }
    *cordial_guest_errno()=saved;return count;
}
int receive_messages(int fd,GuestMultiMessage* messages,unsigned count,int options,timespec* timeout){
    Error error;const int saved=*cordial_guest_errno();
    if(timeout&&(timeout->tv_sec<0||timeout->tv_nsec<0||timeout->tv_nsec>=1000000000))return fail(22);
    if(validate_socket(fd))return native_failure();
    if(count&&(!messages||reinterpret_cast<uintptr_t>(messages)>UINTPTR_MAX-size_t(count)*sizeof(*messages)))return fail(14);
    int native,invalid=flags(options&~0x10000,native);if(invalid)return fail(invalid);
    if(timeout&&(options&0x100))return fail(95); // Timed stream WAITALL needs an accumulating receive path.
    if(int pending=take_message_error(fd))return fail(pending);
    if(!prepare_error(fd))return fail(12);
    int64_t deadline=0;
    if(timeout){int64_t now;if(!monotonic(now))return native_failure();
        int64_t duration=timeout->tv_sec>(INT64_MAX-timeout->tv_nsec)/1000000000?INT64_MAX:timeout->tv_sec*1000000000+timeout->tv_nsec;
        deadline=duration>INT64_MAX-now?INT64_MAX:now+duration;}
    auto finish=[&](unsigned done){
        if(timeout){int64_t now;if(monotonic(now)){int64_t left=std::max<int64_t>(0,deadline-now);*timeout={left/1000000000,left%1000000000};}}
        *cordial_guest_errno()=saved;return static_cast<int>(done);
    };
    for(unsigned done=0;done<count;){
        int receive_flags=options&~0x10000;
        if(timeout||((options&0x10000)&&done))receive_flags|=0x40;
        ssize_t result=receive_message(fd,&messages[done].message,receive_flags);
        if(result>=0){
            messages[done++].length=static_cast<uint32_t>(result);
            if(done==count)return finish(done);
            if(timeout){int64_t now;if(!monotonic(now)){defer_error(fd,cordial::guest_error(errno?errno:EIO,false));return finish(done);}if(now>=deadline)return finish(done);}
            continue;
        }
        int failure=*cordial_guest_errno();
        bool may_wait=timeout&&!(options&0x40)&&!((options&0x10000)&&done);
        if(failure==11&&may_wait){
            int descriptor_flags=::fcntl(fd,F_GETFL);
            if(descriptor_flags<0){failure=cordial::guest_error(errno?errno:EIO,false);may_wait=false;}
            else if(descriptor_flags&O_NONBLOCK)may_wait=false;
        }
        if(failure==11&&may_wait){
            int64_t now;if(!monotonic(now)){failure=cordial::guest_error(errno?errno:EIO,false);}
            else {
                int64_t left=std::max<int64_t>(0,deadline-now);
                int milliseconds=left/1000000>=INT_MAX?INT_MAX:static_cast<int>((left+999999)/1000000);
                pollfd descriptor{fd,1,0};int ready=::poll(&descriptor,1,milliseconds);
                if(ready>0)continue;
                if(!ready){if(left>int64_t(INT_MAX)*1000000)continue;return finish(done);}
                failure=cordial::guest_error(errno?errno:EIO,false);
            }
        }
        if(done){if(failure!=11)defer_error(fd,failure);return finish(done);}
        return fail(failure);
    }
    return finish(0);
}

}
namespace cordial {
Symbols message_symbols(){return {{"sendmmsg",reinterpret_cast<void*>(&send_messages)},
    {"recvmmsg",reinterpret_cast<void*>(&receive_messages)},
    {"sendmsg",reinterpret_cast<void*>(&send_message)},{"recvmsg",reinterpret_cast<void*>(&receive_message)}};}
}
