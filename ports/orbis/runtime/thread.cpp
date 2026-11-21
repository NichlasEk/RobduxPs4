#include "app_start_trace.h"
#include "native_network_trace.h"
// Guest pthread attributes are a different ABI even where sizeof is equal.
// Keep native objects outside guest storage and translate only opaque thread IDs.
#include "error.h"
#include "pthread_abi.h"
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
extern "C" int native_setschedparam(OrbisPthread,int,const int*) __asm__("scePthreadSetschedparam");
extern "C" int native_getschedparam(OrbisPthread,int*,int*) __asm__("scePthreadGetschedparam");
#endif
extern "C" int* cordial_guest_errno();
using cordial::guest_error;
namespace {
struct Entry {void* (*routine)(void*);void* argument;};
void* prepared_entry(void* opaque) {
    Entry entry=*static_cast<Entry*>(opaque);std::free(opaque);
    cordial_guest_errno();
    return entry.routine(entry.argument);
}
struct Attr { const void* guest; pthread_attr_t host; Attr* next; int priority; int priority_error; };
Attr* attributes;
std::atomic_flag registry = ATOMIC_FLAG_INIT;
struct Guard {
    Guard() { while (registry.test_and_set(std::memory_order_acquire)) {} }
    ~Guard() { registry.clear(std::memory_order_release); }
};
Attr** find(const void* guest) {
    Attr** link = &attributes;
    while (*link && (*link)->guest != guest) link = &(*link)->next;
    return link;
}
uint64_t guest_thread(pthread_t thread) {
    static_assert(sizeof(thread) == sizeof(uint64_t), "x86-64 pthread ID");
    uint64_t id;
    std::memcpy(&id, &thread, sizeof(id));
    return id;
}
pthread_t host_thread(uint64_t id) {
    pthread_t thread;
    std::memcpy(&thread, &id, sizeof(thread));
    return thread;
}
int new_attr(void* guest, bool from_thread, uint64_t id = 0) {
    if (!guest) return 22;
    Guard guard;
    if (*find(guest)) return 16;
    auto* attr = static_cast<Attr*>(std::calloc(1, sizeof(Attr)));
    if (!attr) return 12;
// Orbis AttrGet fills an existing kernel handle; Linux getattr_np creates
    // its output object. Initialisation must follow each host contract.
#ifdef CORDIAL_ORBIS
    int error = guest_error(scePthreadAttrInit(&attr->host));
    if (!error && !from_thread) {
        error = guest_error(scePthreadAttrSetstacksize(&attr->host, 2 * 1024 * 1024));
        if (error) scePthreadAttrDestroy(&attr->host);
    }
    if (!error && from_thread) {
        error = guest_error(scePthreadAttrGet(host_thread(id), &attr->host));
        if (error) scePthreadAttrDestroy(&attr->host);
    }
#else
    int error = guest_error(from_thread ? pthread_getattr_np(host_thread(id), &attr->host)
                                       : pthread_attr_init(&attr->host));
#endif
    if (error) { std::free(attr); return error; }
    if (from_thread) {
        int policy;
        attr->priority_error = cordial_guest_getschedparam(id, &policy, &attr->priority);
    }
    attr->guest = guest;
    attr->next = attributes;
    attributes = attr;
    return 0;
}
}
extern "C" {
int cordial_guest_attr_init(void* guest) { return new_attr(guest, false); }
int cordial_guest_getattr_np(uint64_t thread, void* guest) { return new_attr(guest, true, thread); }
int cordial_guest_attr_destroy(void* guest) {
    Guard guard;
    Attr** link = find(guest);
    if (!guest || !*link) return 22;
    Attr* attr = *link;
#ifdef CORDIAL_ORBIS
    int error = guest_error(scePthreadAttrDestroy(&attr->host));
#else
    int error = guest_error(pthread_attr_destroy(&attr->host));
#endif
    if (error) return error;
    *link = attr->next;
    std::free(attr);
    return 0;
}
// Bionic stores any int here. With default NORMAL/legacy inheritance, create
// inherits scheduling and does not apply this value to the native priority scale.
int cordial_guest_attr_setschedparam(void* guest, const int* priority) {
    Guard guard;
    Attr* attr = *find(guest);
    if (!guest || !attr || !priority) return 22;
    attr->priority = *priority;
    attr->priority_error = 0;
    return 0;
}
int cordial_guest_attr_getschedparam(const void* guest, int* priority) {
    Guard guard;
    Attr* attr = *find(guest);
    if (!guest || !attr || !priority) return 22;
    if (attr->priority_error) return attr->priority_error;
    *priority = attr->priority;
    return 0;
}
int cordial_guest_attr_setstacksize(void* guest, size_t size) {
    if (size < 16384) return 22;
    Guard guard;
    Attr* attr = *find(guest);
    if (!guest || !attr) return 22;
#ifdef CORDIAL_ORBIS
    return guest_error(scePthreadAttrSetstacksize(&attr->host, size));
#else
    return guest_error(pthread_attr_setstacksize(&attr->host, size));
#endif
}
int cordial_guest_attr_getstacksize(const void* guest, size_t* size) {
    Guard guard;
    Attr* attr = *find(guest);
    if (!guest || !attr || !size) return 22;
#ifdef CORDIAL_ORBIS
    return guest_error(scePthreadAttrGetstacksize(&attr->host, size));
#else
    return guest_error(pthread_attr_getstacksize(&attr->host, size));
#endif
}
int cordial_guest_attr_getstack(const void* guest, void** base, size_t* size) {
    Guard guard;
    Attr* attr = *find(guest);
    if (!guest || !attr || !base || !size) return 22;
#ifdef CORDIAL_ORBIS
    return guest_error(scePthreadAttrGetstack(&attr->host, base, size));
#else
    return guest_error(pthread_attr_getstack(&attr->host, base, size));
#endif
}
int cordial_guest_attr_setdetachstate(void* guest, int state) {
    if (state != 0 && state != 1) return 22;
    Guard guard;
    Attr* attr = *find(guest);
    if (!guest || !attr) return 22;
    // Native pthread owns the detached lifetime. Callers must keep guest code
    // and TLS destructors mapped until all users have stopped, as for joinable threads.
    const int native = state ? PTHREAD_CREATE_DETACHED : PTHREAD_CREATE_JOINABLE;
#ifdef CORDIAL_ORBIS
    return guest_error(scePthreadAttrSetdetachstate(&attr->host, native));
#else
    return guest_error(pthread_attr_setdetachstate(&attr->host, native));
#endif
}
int cordial_guest_attr_getdetachstate(const void* guest, int* state) {
    Guard guard;
    Attr* attr = *find(guest);
    if (!guest || !attr || !state) return 22;
    int native = 0;
#ifdef CORDIAL_ORBIS
    int error = guest_error(scePthreadAttrGetdetachstate(&attr->host, &native));
#else
    int error = guest_error(pthread_attr_getdetachstate(&attr->host, &native));
#endif
    if (!error) *state = native == PTHREAD_CREATE_DETACHED ? 1 : 0;
    return error;
}
int cordial_guest_detach(uint64_t id) {
#ifdef CORDIAL_ORBIS
    return guest_error(scePthreadDetach(host_thread(id)));
#else
    return guest_error(pthread_detach(host_thread(id)));
#endif
}
static int guest_create_impl(void* destination, const void* guest_attr, void* (*routine)(void*), void* argument) {
    if (!destination || !routine) return 22;
    auto* entry=static_cast<Entry*>(std::malloc(sizeof(Entry)));
    if(!entry)return 12;
    *entry={routine,argument};
    pthread_t thread;
    int error;
    {
        // Creation copies the attribute before the caller may destroy it.
        Guard guard;
        Attr* attr = guest_attr ? *find(guest_attr) : nullptr;
        if (guest_attr && !attr) {std::free(entry);return 22;}
#ifdef CORDIAL_ORBIS
        if (attr) {
            error = guest_error(scePthreadCreate(&thread, &attr->host, prepared_entry, entry, "cordial-guest"));
        } else {
            pthread_attr_t defaults;
            error = guest_error(scePthreadAttrInit(&defaults));
            if (!error) {
                error = guest_error(scePthreadAttrSetstacksize(&defaults, 2 * 1024 * 1024));
                if (!error)
                    error = guest_error(scePthreadCreate(&thread, &defaults, prepared_entry, entry, "cordial-guest"));
                scePthreadAttrDestroy(&defaults);
            }
        }
#else
        error = guest_error(pthread_create(&thread, attr ? &attr->host : nullptr, prepared_entry, entry));
#endif
    }
    if (error) std::free(entry);
    if (!error) {
        const uint64_t id = guest_thread(thread);
        std::memcpy(destination, &id, sizeof(id));
    }
    cordial::app_start_result("pthread-create",guest_attr!=nullptr,error,__builtin_return_address(0));
    return error;
}
int cordial_guest_create(void* destination, const void* guest_attr, void* (*routine)(void*), void* argument) {
    int rc=guest_create_impl(destination,guest_attr,routine,argument);
    if(rc){NET_NOTE("guest_pthread_create_error",guest_attr!=nullptr,rc);}
    return rc;
}
int cordial_guest_join(uint64_t id, void** result) {
#ifdef CORDIAL_ORBIS
    return guest_error(scePthreadJoin(host_thread(id), result));
#else
    return guest_error(pthread_join(host_thread(id), result));
#endif
}
uint64_t cordial_guest_self() {
#ifdef CORDIAL_ORBIS
    return guest_thread(scePthreadSelf());
#else
    return guest_thread(pthread_self());
#endif
}
int cordial_guest_equal(uint64_t left, uint64_t right) {
#ifdef CORDIAL_ORBIS
    return scePthreadEqual(host_thread(left), host_thread(right));
#else
    return pthread_equal(host_thread(left), host_thread(right));
#endif
}
[[noreturn]] void cordial_guest_exit(void* result) {
#ifdef CORDIAL_ORBIS
    scePthreadExit(result);
#else
    pthread_exit(result);
#endif
    std::abort(); // A native pthread exit must not return into guest code.
}
}

extern "C" {
int cordial_guest_setschedparam(uint64_t id,int policy,const int* priority) {
    struct Preserve {int saved=errno;~Preserve(){errno=saved;}} preserve;
    if(!priority)return 22;
    if(!id)return 3;
    constexpr int reset=0x40000000;int base=policy&~reset;
    if(base!=0 && base!=1 && base!=2 && base!=3 && base!=5 && base!=7)return 22;
    if((base==1||base==2)?(*priority<1||*priority>99):(*priority!=0))return 22;
#ifdef CORDIAL_ORBIS
    if(base!=0 || (policy&reset))return 95;
    int current_policy=0,current_priority=0;
    int error=guest_error(native_getschedparam(host_thread(id),&current_policy,&current_priority));
    if(error)return error;
    // As with sched_setscheduler, preserve OTHER's native priority or select
    // its default when changing policy. Android zero is not native priority zero.
    int native_priority=current_policy==2?current_priority:900;
    return guest_error(native_setschedparam(host_thread(id),2,&native_priority));
#else
    struct sched_param parameter{};parameter.sched_priority=*priority;
    return guest_error(pthread_setschedparam(host_thread(id),policy,&parameter),false);
#endif
}
int cordial_guest_getschedparam(uint64_t id,int* policy,int* priority) {
    struct Preserve {int saved=errno;~Preserve(){errno=saved;}} preserve;
    if(!policy||!priority)return 22;
    if(!id)return 3;
    int native_policy=0,native_priority=0,error=0;
#ifdef CORDIAL_ORBIS
    error=guest_error(native_getschedparam(host_thread(id),&native_policy,&native_priority));
    if(error)return error;
    // OTHER has no Linux real-time static priority. Orbis FIFO/RR use a
    // different priority domain with no validated Android mapping yet.
    if(native_policy!=2)return 95;
    *policy=0;*priority=0;
#else
    struct sched_param parameter{};
    error=guest_error(pthread_getschedparam(host_thread(id),&native_policy,&parameter),false);
    if(error)return error;
    if(native_policy!=SCHED_OTHER&&native_policy!=SCHED_FIFO&&native_policy!=SCHED_RR&&native_policy!=SCHED_BATCH&&native_policy!=SCHED_IDLE)return 95;
    *policy=native_policy;*priority=parameter.sched_priority;
#endif
    return 0;
}
int cordial_guest_setname_np(uint64_t id, const char* name) {
    if (!name) return 22;
    // Android names include a terminator within 16 bytes. Do not truncate.
    if (::strnlen(name, 16) == 16) return 34;
#ifdef CORDIAL_ORBIS
    // scePthreadSetName returns void; Rename preserves the native error result.
    return guest_error(scePthreadRename(host_thread(id), name));
#else
    return guest_error(pthread_setname_np(host_thread(id), name));
#endif
}
int cordial_guest_getname_np(uint64_t id, char* output, size_t size) {
    if (!output) return 22;
    if (size < 16) return 34;
    // The Orbis API has no buffer size and may write 32 unterminated bytes.
    // Keep that write away from the Android caller's 16-byte buffer.
    char native[33]{};
#ifdef CORDIAL_ORBIS
    int error = guest_error(scePthreadGetname(host_thread(id), native));
#else
    int error = guest_error(pthread_getname_np(host_thread(id), native, sizeof(native)));
#endif
    if (error) return error;
    size_t length = std::strlen(native);
    if (length >= 16) return 34;
    std::memcpy(output, native, length + 1);
    return 0;
}
}
