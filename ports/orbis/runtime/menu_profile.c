#define _GNU_SOURCE
#include "menu_profile.h"
#include <stdatomic.h>
#include <pthread.h>
#include <time.h>
#include <errno.h>
#include <inttypes.h>
#include <unistd.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif

#define SLOTS 64
struct WaitSlot {
    atomic_uint_fast64_t thread, tid, since, calls, us, maximum, notified, last_waker, wake_at;
    atomic_uint_fast64_t sequence, key, operation, timed, timeout_ns, current_wake, current_waker, waker_tid;
    atomic_uint_fast64_t read_calls, read_bytes, read_us, net_calls, net_us;
    atomic_uint_fast64_t alloc_samples, alloc_wait_us, alloc_hold_us;
};
struct Traffic { atomic_uint_fast64_t calls, bytes, us, errors, again; };
static struct WaitSlot waits[SLOTS];
static struct Traffic traffic[2];
static atomic_uint enabled, next_slot;
static atomic_uint_fast64_t dropped, wakes, notified;
static _Thread_local unsigned local_slot;
static FILE* output;
static unsigned reports;
static uint64_t next_report;
#define EVENTS 256
struct WaitEvent {uint64_t sequence,thread,tid,key,operation,timed,timeout_ns,start,wake,end,waker,waker_tid;unsigned notified;};
static struct WaitEvent events[EVENTS];
static unsigned event_count;
static atomic_flag event_lock=ATOMIC_FLAG_INIT;
static atomic_uint_fast64_t event_drops,sequence;
static _Thread_local unsigned allocation_counter;
static unsigned profile_slot(void){
    if(!atomic_load_explicit(&enabled,memory_order_relaxed))return 0;
    if(!local_slot){
        unsigned n=atomic_fetch_add(&next_slot,1);local_slot=n<SLOTS?n+1:SLOTS+1;
        if(n<SLOTS){
            int saved=errno;
            atomic_store(&waits[n].thread,(uint64_t)(uintptr_t)pthread_self());
#ifdef CORDIAL_ORBIS
            atomic_store(&waits[n].tid,scePthreadGetthreadid());
#else
            atomic_store(&waits[n].tid,gettid());
#endif
            errno=saved;
        }
    }
    return local_slot<=SLOTS?local_slot:0;
}
#include "menu_profile_asset.inc"
static void record_event(struct WaitEvent event){
    // Never allocate, write logs or block a graphics/allocator thread.
    if(atomic_flag_test_and_set_explicit(&event_lock,memory_order_acquire)){atomic_fetch_add(&event_drops,1);return;}
    if(event_count<EVENTS)events[event_count++]=event;else atomic_fetch_add(&event_drops,1);
    atomic_flag_clear_explicit(&event_lock,memory_order_release);
}
void cordial_menu_profile_file_read(uint64_t start,long result){
    if(!start)return;
    unsigned slot=profile_slot();if(!slot)return;
    struct WaitSlot* w=&waits[slot-1];uint64_t now=cordial_menu_profile_clock();
    atomic_fetch_add(&w->read_calls,1);if(result>0)atomic_fetch_add(&w->read_bytes,result);
    atomic_fetch_add(&w->read_us,now>=start?now-start:0);
}
uint64_t cordial_menu_profile_allocator_begin(void){
    if(!atomic_load_explicit(&enabled,memory_order_relaxed)||allocation_counter++%256)return 0;
    return profile_slot()?cordial_menu_profile_clock():0;
}
void cordial_menu_profile_allocator_end(uint64_t start,uint64_t acquired){
    if(!start||!acquired||!local_slot||local_slot>SLOTS)return;
    uint64_t now=cordial_menu_profile_clock();struct WaitSlot* w=&waits[local_slot-1];
    atomic_fetch_add(&w->alloc_samples,1);
    atomic_fetch_add(&w->alloc_wait_us,acquired>=start?acquired-start:0);
    atomic_fetch_add(&w->alloc_hold_us,now>=acquired?now-acquired:0);
}

uint64_t cordial_menu_profile_clock(void){
    int saved=errno;struct timespec t;
#ifdef CORDIAL_ORBIS
    int rc=clock_gettime(4,&t);
#else
    int rc=clock_gettime(CLOCK_MONOTONIC,&t);
#endif
    errno=saved;return rc?0:(uint64_t)t.tv_sec*1000000u+t.tv_nsec/1000u;
}
void cordial_menu_profile_start(FILE* stream){
    if(!stream || atomic_load(&enabled) || output)return;
    output=stream;fprintf(output,"MENU_PROFILE version=3 clock=monotonic_us counters=cumulative decode=unobserved network=all_native_sockets max_reports=1800 wait_event_capacity=256 alloc_sample_every=256\n");
    fflush(output);atomic_store(&enabled,1);
}
uint64_t cordial_menu_profile_begin(void){return atomic_load_explicit(&enabled,memory_order_relaxed)?cordial_menu_profile_clock():0;}
void cordial_menu_profile_network(int receive,uint64_t start,long result,int error){
    if(!start)return;
    struct Traffic* t=&traffic[receive!=0];uint64_t now=cordial_menu_profile_clock();
    unsigned slot=profile_slot();if(slot){atomic_fetch_add(&waits[slot-1].net_calls,1);atomic_fetch_add(&waits[slot-1].net_us,now>=start?now-start:0);}
    atomic_fetch_add_explicit(&t->calls,1,memory_order_relaxed);
    atomic_fetch_add_explicit(&t->us,now>=start?now-start:0,memory_order_relaxed);
    if(result>0)atomic_fetch_add_explicit(&t->bytes,(uint64_t)result,memory_order_relaxed);
    if(result<0){atomic_fetch_add_explicit(&t->errors,1,memory_order_relaxed);
        if(error==EAGAIN || error==EWOULDBLOCK)atomic_fetch_add_explicit(&t->again,1,memory_order_relaxed);}
}
unsigned cordial_menu_profile_wait_begin(void){
    unsigned slot=profile_slot();if(!slot){if(atomic_load(&enabled))atomic_fetch_add(&dropped,1);return 0;}
    struct WaitSlot* w=&waits[slot-1];
    atomic_store(&w->sequence,atomic_fetch_add(&sequence,1)+1);
    atomic_store(&w->key,0);atomic_store(&w->operation,0);atomic_store(&w->timed,0);atomic_store(&w->timeout_ns,0);
    atomic_store(&w->current_wake,0);atomic_store(&w->current_waker,0);atomic_store(&w->waker_tid,0);
    atomic_store(&w->since,cordial_menu_profile_clock());return slot;
}
void cordial_menu_profile_wait_context(unsigned slot,uintptr_t key,unsigned operation,int timed,uint64_t timeout_ns){
    if(!slot||slot>SLOTS)return;
    struct WaitSlot* w=&waits[slot-1];
    atomic_store(&w->key,key);atomic_store(&w->operation,operation);atomic_store(&w->timed,!!timed);atomic_store(&w->timeout_ns,timeout_ns);
}
void cordial_menu_profile_wait_end(unsigned slot,int ready){
    if(!slot || slot>SLOTS)return;
    struct WaitSlot* w=&waits[slot-1];uint64_t start=atomic_exchange(&w->since,0),now=cordial_menu_profile_clock();
    uint64_t elapsed=now>=start?now-start:0;
    atomic_fetch_add(&w->calls,1);atomic_fetch_add(&w->us,elapsed);
    if(elapsed>atomic_load(&w->maximum))atomic_store(&w->maximum,elapsed);
    if(ready)atomic_fetch_add(&w->notified,1);
    uint64_t wake=atomic_load(&w->current_wake);
    if(elapsed>=100000 || (wake&&now>=wake&&now-wake>=5000)){
        struct WaitEvent event={atomic_load(&w->sequence),atomic_load(&w->thread),atomic_load(&w->tid),atomic_load(&w->key),atomic_load(&w->operation),atomic_load(&w->timed),atomic_load(&w->timeout_ns),start,wake,now,atomic_load(&w->current_waker),atomic_load(&w->waker_tid),!!ready};
        record_event(event);
    }
}
void cordial_menu_profile_wake_target(unsigned slot){
    if(!slot || slot>SLOTS || !atomic_load_explicit(&enabled,memory_order_relaxed))return;
    atomic_store(&waits[slot-1].last_waker,(uint64_t)(uintptr_t)pthread_self());
    uint64_t now=cordial_menu_profile_clock();
    atomic_store(&waits[slot-1].wake_at,now);
    atomic_store(&waits[slot-1].current_wake,now);
    atomic_store(&waits[slot-1].current_waker,(uint64_t)(uintptr_t)pthread_self());
    unsigned source=profile_slot();
    atomic_store(&waits[slot-1].waker_tid,source?atomic_load(&waits[source-1].tid):0);
}
void cordial_menu_profile_wake(unsigned count){
    if(!atomic_load_explicit(&enabled,memory_order_relaxed))return;
    atomic_fetch_add(&wakes,1);atomic_fetch_add(&notified,count);
}
void cordial_menu_profile_report(unsigned presentations,unsigned input_events){
    if(!atomic_load(&enabled))return;
    int saved=errno;uint64_t now=cordial_menu_profile_clock();
    if(now<next_report){errno=saved;return;}next_report=now+1000000;
    fprintf(output,"MENU_PROGRESS at_us=%" PRIu64 " presentations=%u input_events=%u wakes=%" PRIuFAST64 " notified=%" PRIuFAST64 " dropped_waits=%" PRIuFAST64 "\n",now,presentations,input_events,atomic_load(&wakes),atomic_load(&notified),atomic_load(&dropped));
    for(unsigned i=0;i<2;++i){struct Traffic* t=&traffic[i];
        fprintf(output,"MENU_NET at_us=%" PRIu64 " receive=%u calls=%" PRIuFAST64 " bytes=%" PRIuFAST64 " call_us=%" PRIuFAST64 " errors=%" PRIuFAST64 " again=%" PRIuFAST64 "\n",now,i,atomic_load(&t->calls),atomic_load(&t->bytes),atomic_load(&t->us),atomic_load(&t->errors),atomic_load(&t->again));}
    unsigned n=atomic_load(&next_slot);if(n>SLOTS)n=SLOTS;
    for(unsigned i=0;i<n;++i){struct WaitSlot* w=&waits[i];uint64_t since=atomic_load(&w->since);
        fprintf(output,"MENU_WAIT at_us=%" PRIu64 " slot=%u thread=%" PRIuFAST64 " completed=%" PRIuFAST64 " wait_us=%" PRIuFAST64 " max_us=%" PRIuFAST64 " notified=%" PRIuFAST64 " last_waker=%" PRIuFAST64 " wake_at_us=%" PRIuFAST64 " active_us=%" PRIu64 "\n",now,i,atomic_load(&w->thread),atomic_load(&w->calls),atomic_load(&w->us),atomic_load(&w->maximum),atomic_load(&w->notified),atomic_load(&w->last_waker),atomic_load(&w->wake_at),since&&now>=since?now-since:0);}
    for(unsigned i=0;i<n;++i){struct WaitSlot* w=&waits[i];
        fprintf(output,"MENU_THREAD at_us=%" PRIu64 " slot=%u thread=%" PRIuFAST64 " tid=%" PRIuFAST64 " wait_id=%" PRIuFAST64 " wait_key=%" PRIuFAST64 " since_us=%" PRIuFAST64 " current_wake_us=%" PRIuFAST64 " waker_tid=%" PRIuFAST64 " read_calls=%" PRIuFAST64 " read_bytes=%" PRIuFAST64 " read_us=%" PRIuFAST64 " net_calls=%" PRIuFAST64 " net_us=%" PRIuFAST64 " alloc_samples=%" PRIuFAST64 " alloc_wait_us=%" PRIuFAST64 " alloc_hold_us=%" PRIuFAST64 "\n",now,i,atomic_load(&w->thread),atomic_load(&w->tid),atomic_load(&w->sequence),atomic_load(&w->key),atomic_load(&w->since),atomic_load(&w->current_wake),atomic_load(&w->waker_tid),atomic_load(&w->read_calls),atomic_load(&w->read_bytes),atomic_load(&w->read_us),atomic_load(&w->net_calls),atomic_load(&w->net_us),atomic_load(&w->alloc_samples),atomic_load(&w->alloc_wait_us),atomic_load(&w->alloc_hold_us));
    }
    // Copy under a try-lock; all formatting/I/O happens after releasing it.
    struct WaitEvent batch[EVENTS];unsigned count=0;
    if(!atomic_flag_test_and_set_explicit(&event_lock,memory_order_acquire)){
        count=event_count;for(unsigned i=0;i<count;++i)batch[i]=events[i];event_count=0;
        atomic_flag_clear_explicit(&event_lock,memory_order_release);
    }
    for(unsigned i=0;i<count;++i){struct WaitEvent* e=&batch[i];
        fprintf(output,"MENU_WAIT_CHAIN id=%" PRIu64 " thread=%" PRIu64 " tid=%" PRIu64 " key=%" PRIu64 " operation=%" PRIu64 " timed=%" PRIu64 " timeout_ns=%" PRIu64 " start_us=%" PRIu64 " wake_us=%" PRIu64 " return_us=%" PRIu64 " waker=%" PRIu64 " waker_tid=%" PRIu64 " notified=%u\n",e->sequence,e->thread,e->tid,e->key,e->operation,e->timed,e->timeout_ns,e->start,e->wake,e->end,e->waker,e->waker_tid,e->notified);
    }
    fprintf(output,"MENU_CHAIN_STATUS at_us=%" PRIu64 " dropped=%" PRIuFAST64 "\n",now,atomic_load(&event_drops));
    asset_report(now);
    fflush(output);if(++reports==1800)atomic_store(&enabled,0);errno=saved;
}
