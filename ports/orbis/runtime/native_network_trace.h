#pragma once
#ifdef CORDIAL_ORBIS
#ifdef __cplusplus
#include <atomic>
extern "C" void cordial_native_network_note(const char*,long,int);
#define NET_NOTE(kind,value,error) do {static std::atomic<unsigned> notes{0}; if(notes.fetch_add(1,std::memory_order_relaxed)<16)cordial_native_network_note(kind,value,error);}while(0)
#else
#include <stdatomic.h>
void cordial_native_network_note(const char*,long,int);
#define NET_NOTE(kind,value,error) do {static atomic_uint notes; if(atomic_fetch_add(&notes,1)<16)cordial_native_network_note(kind,value,error);}while(0)
#endif
#else
#define NET_NOTE(kind,value,error) ((void)0)
#endif
