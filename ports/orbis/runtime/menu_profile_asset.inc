/* Included by menu_profile.c: bounded metadata only, no resource names/data. */
#define ASSET_PHASES 7
#define ASSET_EVENTS 256
#define ASSET_RESOURCES 512
struct AssetActive {
    atomic_uint_fast64_t key,kind,start,phase,phase_at,bytes,compressed;
    atomic_uint_fast64_t elapsed[ASSET_PHASES];
};
struct AssetEvent {uint64_t key,tid,kind,start,end,bytes,compressed,elapsed[ASSET_PHASES];unsigned status;};
struct AssetResource {
    atomic_uint_fast64_t key,opens,descriptors,failures,bytes,total_us,elapsed[ASSET_PHASES];
};
static struct AssetActive asset_active[SLOTS];
static struct AssetResource asset_resources[ASSET_RESOURCES];
static uint64_t asset_reported[ASSET_RESOURCES];
static struct AssetEvent asset_events[ASSET_EVENTS];
static unsigned asset_event_count;
static atomic_flag asset_event_lock=ATOMIC_FLAG_INIT;
static atomic_uint_fast64_t asset_event_drops,asset_resource_drops,asset_nested_drops;
static const char* asset_phase_names[ASSET_PHASES]={"other","lock","lookup","allocate","extract","crc","descriptor"};
uint64_t cordial_menu_profile_asset_id(const char* name){
    if(!atomic_load_explicit(&enabled,memory_order_relaxed)||!name)return 0;
    uint64_t h=UINT64_C(14695981039346656037);
    for(unsigned i=0;i<4000&&name[i];++i){h^=(unsigned char)name[i];h*=UINT64_C(1099511628211);}
    return h?h:1;
}
unsigned cordial_menu_profile_asset_begin(uint64_t key,unsigned kind){
    if(!key)return 0;
    unsigned slot=profile_slot();if(!slot)return 0;struct AssetActive* a=&asset_active[slot-1];
    if(atomic_load(&a->key)){atomic_fetch_add(&asset_nested_drops,1);return 0;}
    uint64_t now=cordial_menu_profile_clock();
    for(unsigned i=0;i<ASSET_PHASES;++i)atomic_store(&a->elapsed[i],0);
    atomic_store(&a->bytes,0);atomic_store(&a->compressed,0);atomic_store(&a->kind,kind);
    atomic_store(&a->start,now);atomic_store(&a->phase,1);atomic_store(&a->phase_at,now);
    atomic_store(&a->key,key);return slot;
}
void cordial_menu_profile_asset_size(unsigned slot,uint64_t bytes,uint64_t compressed){
    if(!slot||slot>SLOTS)return;
    struct AssetActive* a=&asset_active[slot-1];
    atomic_store(&a->bytes,bytes);atomic_store(&a->compressed,compressed);
}
void cordial_menu_profile_asset_phase(unsigned slot,unsigned phase){
    if(!slot||slot>SLOTS||phase>=ASSET_PHASES)return;
    struct AssetActive* a=&asset_active[slot-1];
    uint64_t now=cordial_menu_profile_clock(),previous=atomic_load(&a->phase),at=atomic_load(&a->phase_at);
    if(previous<ASSET_PHASES&&now>=at)atomic_fetch_add(&a->elapsed[previous],now-at);
    atomic_store(&a->phase_at,now);atomic_store(&a->phase,phase);
}
void cordial_menu_profile_asset_end(unsigned slot,unsigned status){
    if(!slot||slot>SLOTS)return;
    struct AssetActive* a=&asset_active[slot-1];
    cordial_menu_profile_asset_phase(slot,0);
    struct AssetEvent event={.key=atomic_load(&a->key),.tid=atomic_load(&waits[slot-1].tid),.kind=atomic_load(&a->kind),.start=atomic_load(&a->start),.end=atomic_load(&a->phase_at),.bytes=atomic_load(&a->bytes),.compressed=atomic_load(&a->compressed),.status=status};
    for(unsigned i=0;i<ASSET_PHASES;++i)event.elapsed[i]=atomic_load(&a->elapsed[i]);
    atomic_store(&a->key,0);if(!event.key)return;
    unsigned bucket=(unsigned)(event.key^(event.key>>32))%ASSET_RESOURCES;struct AssetResource* found=NULL;
    for(unsigned i=0;i<ASSET_RESOURCES;++i){struct AssetResource* r=&asset_resources[(bucket+i)%ASSET_RESOURCES];uint_fast64_t empty=0;
        atomic_compare_exchange_strong(&r->key,&empty,event.key);
        if(atomic_load(&r->key)==event.key){found=r;break;}
    }
    if(found){
        atomic_store(&found->bytes,event.bytes);
        if(status)atomic_fetch_add(&found->failures,1);
        atomic_fetch_add(&found->total_us,event.end>=event.start?event.end-event.start:0);
        for(unsigned i=0;i<ASSET_PHASES;++i)atomic_fetch_add(&found->elapsed[i],event.elapsed[i]);
        atomic_fetch_add(event.kind?&found->descriptors:&found->opens,1);
    }else atomic_fetch_add(&asset_resource_drops,1);
    if(event.end<event.start||event.end-event.start<10000)return;
    if(atomic_flag_test_and_set_explicit(&asset_event_lock,memory_order_acquire)){atomic_fetch_add(&asset_event_drops,1);return;}
    if(asset_event_count<ASSET_EVENTS)asset_events[asset_event_count++]=event;else atomic_fetch_add(&asset_event_drops,1);
    atomic_flag_clear_explicit(&asset_event_lock,memory_order_release);
}
static void asset_report(uint64_t now){
    unsigned count=atomic_load(&next_slot);if(count>SLOTS)count=SLOTS;
    for(unsigned i=0;i<count;++i){struct AssetActive* a=&asset_active[i];uint64_t key=atomic_load(&a->key);if(!key)continue;
        fprintf(output,"MENU_ASSET_ACTIVE at_us=%" PRIu64 " tid=%" PRIuFAST64 " key=%" PRIu64 " kind=%" PRIuFAST64 " phase=%" PRIuFAST64 " start_us=%" PRIuFAST64 " phase_at_us=%" PRIuFAST64 " bytes=%" PRIuFAST64 " compressed=%" PRIuFAST64 "\n",now,atomic_load(&waits[i].tid),key,atomic_load(&a->kind),atomic_load(&a->phase),atomic_load(&a->start),atomic_load(&a->phase_at),atomic_load(&a->bytes),atomic_load(&a->compressed));
    }
    struct AssetEvent batch[ASSET_EVENTS];count=0;
    if(!atomic_flag_test_and_set_explicit(&asset_event_lock,memory_order_acquire)){
        count=asset_event_count;for(unsigned i=0;i<count;++i)batch[i]=asset_events[i];asset_event_count=0;
        atomic_flag_clear_explicit(&asset_event_lock,memory_order_release);
    }
    for(unsigned i=0;i<count;++i){struct AssetEvent* e=&batch[i];
        fprintf(output,"MENU_ASSET tid=%" PRIu64 " key=%" PRIu64 " kind=%" PRIu64 " start_us=%" PRIu64 " end_us=%" PRIu64 " bytes=%" PRIu64 " compressed=%" PRIu64 " status=%u",e->tid,e->key,e->kind,e->start,e->end,e->bytes,e->compressed,e->status);
        for(unsigned j=0;j<ASSET_PHASES;++j)fprintf(output," %s_us=%" PRIu64,asset_phase_names[j],e->elapsed[j]);
        fputc('\n',output);
    }
    for(unsigned i=0;i<ASSET_RESOURCES;++i){struct AssetResource* r=&asset_resources[i];uint64_t opens=atomic_load(&r->opens),descriptors=atomic_load(&r->descriptors),calls=opens+descriptors;
        if(!calls||calls==asset_reported[i])continue;
        asset_reported[i]=calls;
        fprintf(output,"MENU_ASSET_TOTAL at_us=%" PRIu64 " key=%" PRIuFAST64 " opens=%" PRIu64 " descriptors=%" PRIu64 " failures=%" PRIuFAST64 " bytes=%" PRIuFAST64 " total_us=%" PRIuFAST64,now,atomic_load(&r->key),opens,descriptors,atomic_load(&r->failures),atomic_load(&r->bytes),atomic_load(&r->total_us));
        for(unsigned j=0;j<ASSET_PHASES;++j)fprintf(output," %s_us=%" PRIuFAST64,asset_phase_names[j],atomic_load(&r->elapsed[j]));
        fputc('\n',output);
    }
    fprintf(output,"MENU_ASSET_STATUS at_us=%" PRIu64 " event_drops=%" PRIuFAST64 " resource_drops=%" PRIuFAST64 " nested_drops=%" PRIuFAST64 "\n",now,atomic_load(&asset_event_drops),atomic_load(&asset_resource_drops),atomic_load(&asset_nested_drops));
}
