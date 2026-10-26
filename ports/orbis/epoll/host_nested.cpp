// Host verifier only: libkqueue exposes a close pipe, not its pollable queue.
// Keep duplicate readiness descriptors alive for the lifetime of each watch.
#undef kevent
#undef fstat
#undef ioctl
#include <sys/event.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <cerrno>
#include <cstdarg>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <new>
extern "C" int cordial_kqueue_poll_dup(int);
extern "C" int native_ioctl(int,unsigned long,...) __asm__("ioctl");
namespace {
struct Pin {int fd;explicit Pin(int n):fd(n){} ~Pin(){::close(fd);}};
std::shared_ptr<Pin> pin(int fd){try{return std::make_shared<Pin>(fd);}catch(...){::close(fd);throw;}}
struct Watch {struct kevent original;uintptr_t native;std::shared_ptr<Pin> child;};
using Key=std::pair<uintptr_t,short>;
std::mutex mutex;
std::map<int,std::map<Key,Watch>> queues;
bool is_queue(int fd){int saved=errno;int copy=cordial_kqueue_poll_dup(fd);if(copy>=0)::close(copy);errno=saved;return copy>=0;}
}
extern "C" int cordial_host_fstat(int fd,struct stat* out){
 if(is_queue(fd)){if(!out){errno=EFAULT;return -1;}std::memset(out,0,sizeof(*out));out->st_mode=S_IFIFO;return 0;}
 return ::fstat(fd,out);
}
extern "C" int cordial_host_ioctl(int fd,unsigned long request,...){
 va_list args;va_start(args,request);void* data=va_arg(args,void*);va_end(args);
 if(is_queue(fd)){errno=ENOTTY;return -1;}
 return native_ioctl(fd,request,data);
}
extern "C" void cordial_host_forget(int fd){
 int saved=errno;std::lock_guard lock(mutex);
 queues.erase(fd);
 for(auto& [parent,watches]:queues)for(auto it=watches.begin();it!=watches.end();){
  if(it->first.first==static_cast<uintptr_t>(fd) && (it->first.second==EVFILT_READ || it->first.second==EVFILT_WRITE)){
   struct kevent change{};EV_SET(&change,it->second.native,it->first.second,EV_DELETE,0,0,nullptr);
   ::kevent(parent,&change,1,nullptr,0,nullptr);it=watches.erase(it);
  }else ++it;
 }
 errno=saved;
}
extern "C" int cordial_host_kevent(int queue,const struct kevent* changes,int nchanges,struct kevent* events,int nevents,const timespec* timeout){
 if(nchanges<0 || nevents<0){errno=EINVAL;return -1;}
 if((nchanges&&!changes)||(nevents&&!events)){errno=EFAULT;return -1;}
 try {
  int receipts=0;
  for(int i=0;i<nchanges;++i){
   std::lock_guard lock(mutex);const auto& in=changes[i];auto& watches=queues[queue];Key key{in.ident,in.filter};auto it=watches.find(key);
   std::shared_ptr<Pin> child=it==watches.end()?nullptr:it->second.child;
   uintptr_t ident=in.ident;int error=0;
   if(in.filter==EVFILT_READ || in.filter==EVFILT_WRITE){
    if(child)ident=child->fd;
    else {
     int copy=cordial_kqueue_poll_dup(in.ident);
     if(copy>=0){child=pin(copy);if(in.filter!=EVFILT_READ || static_cast<int>(in.ident)==queue)error=EINVAL;else ident=copy;}
     else if(errno!=ENOENT)error=errno;
    }
   }
   struct kevent change=in,receipt{};change.ident=ident;change.flags|=EV_RECEIPT;
   if(!error){int count=::kevent(queue,&change,1,&receipt,1,nullptr);error=count<0?errno:count!=1?EIO:receipt.data;}
   if(!error){
    if(in.flags&EV_DELETE)watches.erase(key);
    else if(in.flags&EV_ADD)watches[key]={in,ident,child};
    else if(it!=watches.end())it->second.original.udata=in.udata;
   }
   if((in.flags&EV_RECEIPT)&&receipts<nevents){events[receipts]=in;events[receipts].flags=EV_ERROR;events[receipts++].data=error;}
   else if(error){errno=error;return -1;}
  }
  if(receipts || !nevents)return receipts;
  int count=::kevent(queue,nullptr,0,events,nevents,timeout);if(count<0)return count;
  std::lock_guard lock(mutex);auto parent=queues.find(queue);int copied=0;
  for(int i=0;i<count;++i){
   auto event=events[i];if(parent==queues.end())continue;
   auto& watches=parent->second;auto found=watches.end();
   for(auto it=watches.begin();it!=watches.end();++it)if(it->second.native==event.ident && it->first.second==event.filter){found=it;break;}
   if(found==watches.end())continue;
   event.ident=found->first.first;event.flags=(event.flags&~EV_RECEIPT)|(found->second.original.flags&EV_RECEIPT);
   events[copied++]=event;if(event.flags&EV_ONESHOT)watches.erase(found);
  }
  return copied;
 }catch(const std::bad_alloc&){errno=ENOMEM;return -1;}
}
