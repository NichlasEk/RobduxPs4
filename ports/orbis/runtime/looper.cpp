#include "wake_pipe.h"
#include "surface_trace.h"
#include "android.h"
#include "error.h"
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <limits>
#include <mutex>
#include <new>
#include <vector>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <unistd.h>
#include <time.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
extern "C" int* cordial_guest_errno();
namespace {
using Callback=int(*)(int,int,void*);
struct Registration {int fd,ident,events;Callback callback;void* data;uint64_t generation;};
struct Response {Registration registration;int events;};
struct Looper;
std::mutex registry_mutex;
std::vector<Looper*> registry;
uint64_t next_id=0;
std::atomic<bool> idle_backoff{false};
#ifdef CORDIAL_ORBIS
bool use_event_wakeup=false; // Selected before starting guest threads.
#endif
struct Looper {
    uint64_t id=0;
    std::atomic<uint64_t> polls{0},callbacks{0},timeouts{0},errors{0},wakes{0};
    std::atomic<int> last_timeout{0};
    std::atomic<uint64_t> idle_sleeps{0};
    unsigned empty_zero_streak=0; // Accessed only by the owning poll thread.
    std::atomic<unsigned> refs{1}; // The preparing thread owns one reference.
    std::mutex mutex;
    std::vector<Registration> registrations;
    std::vector<Response> pending;
    uint64_t generation=0;
    int wake_read=-1,wake_write=-1;
    bool allow_non_callbacks;
    explicit Looper(bool allow):allow_non_callbacks(allow){}
#ifdef CORDIAL_ORBIS
    OrbisKernelEventFlag event=nullptr;
#endif
    ~Looper(){
#ifdef CORDIAL_ORBIS
        if(event)sceKernelDeleteEventFlag(event);
#endif
        if(wake_read>=0)::close(wake_read);if(wake_write>=0)::close(wake_write);}
};
struct NativeError {int saved=errno;~NativeError(){errno=saved;}};
int fail(int error){*cordial_guest_errno()=error;return -1;}
void release(Looper* looper){NativeError saved;if(looper&&looper->refs.fetch_sub(1,std::memory_order_acq_rel)==1){
    std::lock_guard<std::mutex> lock(registry_mutex);
    registry.erase(std::remove(registry.begin(),registry.end(),looper),registry.end());
    delete looper;
}}
void acquire(Looper* looper){if(looper)looper->refs.fetch_add(1,std::memory_order_relaxed);}
pthread_key_t key;
std::once_flag key_once;
int key_error;
void thread_exit(void* value){release(static_cast<Looper*>(value));}
void initialise_key(){
#ifdef CORDIAL_ORBIS
    key_error=cordial::guest_error(scePthreadKeyCreate(&key,thread_exit));
#else
    key_error=cordial::guest_error(pthread_key_create(&key,thread_exit));
#endif
}
Looper* for_thread(){NativeError saved;std::call_once(key_once,initialise_key);if(key_error)return nullptr;
#ifdef CORDIAL_ORBIS
    return static_cast<Looper*>(scePthreadGetspecific(key));
#else
    return static_cast<Looper*>(pthread_getspecific(key));
#endif
}
Looper* prepare(int options){
    NativeError saved;
    if(auto* existing=for_thread())return existing;
    if(key_error){fail(key_error);return nullptr;}
    if(options&~1){fail(22);return nullptr;}
    auto* looper=new(std::nothrow) Looper((options&1)!=0);
    if(!looper){fail(12);return nullptr;}
#ifdef CORDIAL_ORBIS
    if(use_event_wakeup){
        int rc=sceKernelCreateEventFlag(&looper->event,"CordialLooper",ORBIS_KERNEL_EVF_ATTR_SINGLE,0,nullptr);
        if(rc){delete looper;fail(cordial::guest_error(rc));return nullptr;}
    }else
#endif
    {
        int descriptors[2];
        if(cordial::create_wake_pipe(descriptors)){int error=cordial::guest_error(errno,false);delete looper;fail(error);return nullptr;}
        looper->wake_read=descriptors[0];looper->wake_write=descriptors[1];
    }
#ifdef CORDIAL_ORBIS
    int error=cordial::guest_error(scePthreadSetspecific(key,looper));
#else
    int error=cordial::guest_error(pthread_setspecific(key,looper));
#endif
    if(error){delete looper;fail(error);return nullptr;}
    try{std::lock_guard<std::mutex> lock(registry_mutex);looper->id=++next_id;registry.push_back(looper);}
    catch(const std::bad_alloc&){
#ifdef CORDIAL_ORBIS
        scePthreadSetspecific(key,nullptr);
#else
        pthread_setspecific(key,nullptr);
#endif
        delete looper;fail(12);return nullptr;
    }
    return looper;
}
void wake(Looper* looper){
    NativeError saved;if(!looper)return;
#ifdef CORDIAL_ORBIS
    if(looper->event){
        int rc=sceKernelSetEventFlag(looper->event,1);
        if(rc)fail(cordial::guest_error(rc));
        return;
    }
#endif
    char byte=1;ssize_t count;
    do{count=::write(looper->wake_write,&byte,1);}while(count<0&&errno==EINTR);
    // A full pipe already represents a pending wake; no notification is lost.
    if(count<0&&errno!=EAGAIN)fail(cordial::guest_error(errno,false));
}
bool matches(const Looper* looper,const Registration& expected){
    return std::any_of(looper->registrations.begin(),looper->registrations.end(),
        [&](const Registration& current){return current.fd==expected.fd&&current.generation==expected.generation;});
}
int add_fd(Looper* looper,int fd,int ident,int events,Callback callback,void* data){
    cordial::surface_trace("looper-add",fd,ident,events,__builtin_return_address(0));
    NativeError saved;
    if(!looper||fd<0||(!callback&&(!looper->allow_non_callbacks||ident<0)))return fail(22);
#ifdef CORDIAL_ORBIS
    if(looper->event){
        // Validate with the same readiness API that will service this fd.
        // A valid idle pipe reports zero. A closed fd reports POLLNVAL.
        pollfd probe{fd,0,0};
        const int rc=::poll(&probe,1,0);
        cordial::surface_trace("looper-check-fd",fd,probe.revents,rc,__builtin_return_address(0));
        if(rc<0)return fail(cordial::guest_error(errno?errno:EIO,false));
        if(probe.revents&POLLNVAL)return fail(9);
    }else
#endif
    if(::fcntl(fd,F_GETFD)<0)return fail(cordial::guest_error(errno,false));
    try{
        std::lock_guard<std::mutex> lock(looper->mutex);
        if(looper->generation==std::numeric_limits<uint64_t>::max())return fail(12);
        Registration entry{fd,callback?-2:ident,events,callback,data,looper->generation+1};
        auto current=std::find_if(looper->registrations.begin(),looper->registrations.end(),[fd](const Registration& r){return r.fd==fd;});
        if(current==looper->registrations.end())looper->registrations.push_back(entry);else *current=entry;
        ++looper->generation;
    }catch(const std::bad_alloc&){return fail(12);}
    wake(looper);
    cordial::surface_trace("looper-registered",fd,ident,1,__builtin_return_address(0));
    return 1;
}
int remove_fd(Looper* looper,int fd){
    NativeError saved;if(!looper||fd<0)return fail(22);
    {
        std::lock_guard<std::mutex> lock(looper->mutex);
        auto& list=looper->registrations;
        auto found=std::find_if(list.begin(),list.end(),[fd](const Registration& r){return r.fd==fd;});
        if(found==list.end())return 0;
        list.erase(found);
    }
    wake(looper);return 1;
}
int take_pending(Looper* looper,int* fd,int* events,void** data){
    std::lock_guard<std::mutex> lock(looper->mutex);
    while(!looper->pending.empty()){
        Response response=looper->pending.front();looper->pending.erase(looper->pending.begin());
        if(!matches(looper,response.registration))continue;
        if(fd)*fd=response.registration.fd;if(events)*events=response.events;if(data)*data=response.registration.data;
        return response.registration.ident;
    }
    return -1;
}
#ifdef CORDIAL_ORBIS
// A single waiter owns each looper. An event bit coalesces concurrent wake calls.
// Registered descriptors still participate, with an 8 ms maximum sampling delay.
int poll_event(Looper *looper,pollfd *fds,size_t registrations,int timeout){
    constexpr unsigned mode=ORBIS_KERNEL_EVF_WAITMODE_OR|ORBIS_KERNEL_EVF_WAITMODE_CLEAR_PAT;
    const uint64_t deadline=sceKernelGetProcessTime()+uint64_t(std::max(timeout,0))*1000;
    unsigned samples=0;
    for(;;){
        int ready=registrations?::poll(fds+1,registrations,0):0;
        if(samples++==0 || ready){
            cordial::surface_trace("ready-check",registrations?fds[1].fd:-1,registrations,ready,__builtin_return_address(0));
        }
        if(ready<0)return ready;
        uint64_t bits=0;
        int rc;
        const uint64_t now=sceKernelGetProcessTime();
        if(ready || (timeout>=0 && now>=deadline)){
            rc=sceKernelPollEventFlag(looper->event,1,mode,&bits);
            if(static_cast<unsigned>(rc)==ORBIS_KERNEL_ERROR_EBUSY)return ready;
        }else{
            uint64_t remaining=timeout<0?UINT32_MAX:deadline-now;
            OrbisKernelUseconds slice=static_cast<OrbisKernelUseconds>(
                std::min<uint64_t>(remaining,registrations?8000:UINT32_MAX));
            rc=sceKernelWaitEventFlag(looper->event,1,mode,&bits,
                                      timeout<0 && !registrations?nullptr:&slice);
            if(samples==1)cordial::surface_trace("wait-event-return",registrations,timeout,rc,__builtin_return_address(0));
            if(static_cast<unsigned>(rc)==ORBIS_KERNEL_ERROR_ETIMEDOUT)continue;
        }
        if(rc){errno=EIO;return -1;}
        fds[0].revents=POLLIN;
        return ready+1;
    }
}
#endif
int poll_once_impl(int timeout,int* out_fd,int* out_events,void** out_data){
    NativeError saved;
    if(out_fd)*out_fd=0;if(out_events)*out_events=0;if(out_data)*out_data=nullptr;
    auto* looper=for_thread();if(!looper){fail(22);return -4;}
    int ready=take_pending(looper,out_fd,out_events,out_data);if(ready>=0)return ready;
    try{
        // Per-call stack snapshots avoid allocator traffic for small loopers.
        // Keeping them on this call's stack also preserves recursive callbacks.
        constexpr size_t inline_capacity=16;
        Registration inline_registrations[inline_capacity];
        pollfd inline_fds[inline_capacity+1];
        std::vector<Registration> overflow_registrations;
        std::vector<pollfd> overflow_fds;
        Registration* registrations=inline_registrations;
        size_t registration_count;
        {std::lock_guard<std::mutex> lock(looper->mutex);
         registration_count=looper->registrations.size();
         if(registration_count<=inline_capacity)
             std::copy(looper->registrations.begin(),looper->registrations.end(),inline_registrations);
         else{overflow_registrations=looper->registrations;registrations=overflow_registrations.data();}}
        pollfd* fds=inline_fds;
        if(registration_count>inline_capacity){overflow_fds.resize(registration_count+1);fds=overflow_fds.data();}
        fds[0]={looper->wake_read,POLLIN,0};
        for(size_t i=0;i<registration_count;++i){const auto& r=registrations[i];
            fds[i+1]={r.fd,static_cast<short>(((r.events&1)?POLLIN:0)|((r.events&2)?POLLOUT:0)),0};}
        int count=
#ifdef CORDIAL_ORBIS
            looper->event?poll_event(looper,fds,registration_count,timeout):
#endif
            ::poll(fds,registration_count+1,timeout);
        if(count<0){if(errno==EINTR)return -1;fail(cordial::guest_error(errno,false));return -4;}
        if(!count)return -3;
        if(fds[0].revents&(POLLERR|POLLHUP|POLLNVAL)){fail(5);return -4;}
        if(fds[0].revents&POLLIN){
            looper->wakes.fetch_add(1,std::memory_order_relaxed);
#ifdef CORDIAL_ORBIS
            if(!looper->event)
#endif
            {
            char bytes[128];ssize_t n;
            do{n=::read(looper->wake_read,bytes,sizeof(bytes));}while(n>0||(n<0&&errno==EINTR));
            if(n==0||(n<0&&errno!=EAGAIN)){fail(5);return -4;}
            }
        }
        bool callbacks=false;
        for(size_t i=0;i<registration_count;++i){
            const auto& r=registrations[i];int bits=fds[i+1].revents;if(!bits)continue;
            int events=((bits&POLLIN)?1:0)|((bits&POLLOUT)?2:0)|((bits&POLLERR)?4:0)|((bits&POLLHUP)?8:0)|((bits&POLLNVAL)?16:0);
            {std::lock_guard<std::mutex> lock(looper->mutex);if(!matches(looper,r))continue;}
            if(r.callback){
                callbacks=true;
                looper->callbacks.fetch_add(1,std::memory_order_relaxed);
                int keep=r.callback(r.fd,events,r.data);
                if(!keep){
                    std::lock_guard<std::mutex> lock(looper->mutex);
                    auto& list=looper->registrations;
                    list.erase(std::remove_if(list.begin(),list.end(),[&](const Registration& current){return current.generation==r.generation;}),list.end());
                }
            }else{
                std::lock_guard<std::mutex> lock(looper->mutex);looper->pending.push_back({r,events});
            }
        }
        ready=take_pending(looper,out_fd,out_events,out_data);
        return ready>=0?ready:callbacks?-2:-1;
    }catch(const std::bad_alloc&){fail(12);return -4;}
}
#ifdef CORDIAL_ORBIS
extern "C" void cordial_egl_loading_idle(void) __attribute__((weak));
#endif
int poll_once(int timeout,int* fd,int* events,void** data){
    NativeError saved;
    auto* looper=for_thread();
    const bool coalesce=idle_backoff.load(std::memory_order_relaxed);
    // Match desktop Cordial's bounded idle-spin relief. Always poll the real
    // descriptors after sleeping: no cached readiness and no skipped callbacks.
    /* Orbis rounds the requested 250 us sleep close to a scheduler tick.  A
     * sleep before every poll reduced a physical client's pump from roughly
     * 700k to 1k polls/s and prevented its first frame.  Keep the initial
     * threshold, then yield once per additional 64 empty polls. */
    if(looper && coalesce && timeout==0 && looper->empty_zero_streak>=64){
        if(looper->empty_zero_streak>=128 && (looper->empty_zero_streak&15u)==0){
            timespec delay{0,1000000};
            nanosleep(&delay,nullptr);
            looper->idle_sleeps.fetch_add(1,std::memory_order_relaxed);
        }else if(looper->empty_zero_streak==64){
            timespec delay{0,250000};
            nanosleep(&delay,nullptr);
            looper->idle_sleeps.fetch_add(1,std::memory_order_relaxed);
        }
    }
    if(looper){looper->polls.fetch_add(1,std::memory_order_relaxed);looper->last_timeout.store(timeout,std::memory_order_relaxed);}
    cordial::surface_trace("poll",timeout,0,0,__builtin_return_address(0));
    int result=poll_once_impl(timeout,fd,events,data);
    cordial::surface_trace("poll-return",timeout,0,result,__builtin_return_address(0));
#ifdef CORDIAL_ORBIS
    // Bounded on spin polls and immediate after a blocking poll. No change to
    // guest readiness, timeouts or callback dispatch.
    static thread_local unsigned loading_tick=0;
    if(cordial_egl_loading_idle && (timeout>0 || (++loading_tick&127u)==0))
        cordial_egl_loading_idle();
#endif
    if(looper){
        if(coalesce && timeout==0 && result==-3){
            if(looper->empty_zero_streak<std::numeric_limits<unsigned>::max())++looper->empty_zero_streak;
        }else looper->empty_zero_streak=0;
    }
    if(looper&&result==-3)looper->timeouts.fetch_add(1,std::memory_order_relaxed);
    if(looper&&result==-4)looper->errors.fetch_add(1,std::memory_order_relaxed);
    return result;
}
}
namespace cordial {
#ifdef CORDIAL_ORBIS
void enable_looper_event_wakeup(){use_event_wakeup=true;}
#endif
void set_looper_idle_backoff(bool enabled){idle_backoff.store(enabled,std::memory_order_relaxed);}
std::vector<LooperSnapshot> looper_snapshots(){
    NativeError saved;
    std::vector<LooperSnapshot> result;
    std::lock_guard<std::mutex> registry_lock(registry_mutex);
    for(auto* l:registry){
        std::lock_guard<std::mutex> lock(l->mutex);
        result.push_back({l->id,l->polls.load(),l->callbacks.load(),l->timeouts.load(),l->errors.load(),l->wakes.load(),l->idle_sleeps.load(),static_cast<unsigned>(l->registrations.size()),static_cast<unsigned>(l->pending.size()),l->last_timeout.load()});
    }
    return result;
}
Symbols looper_symbols(){return {
    {"ALooper_prepare",reinterpret_cast<void*>(&prepare)},
    {"ALooper_forThread",reinterpret_cast<void*>(&for_thread)},
    {"ALooper_acquire",reinterpret_cast<void*>(&acquire)},
    {"ALooper_release",reinterpret_cast<void*>(&release)},
    {"ALooper_addFd",reinterpret_cast<void*>(&add_fd)},
    {"ALooper_removeFd",reinterpret_cast<void*>(&remove_fd)},
    {"ALooper_wake",reinterpret_cast<void*>(&wake)},
    {"ALooper_pollOnce",reinterpret_cast<void*>(&poll_once)}
};}
}
