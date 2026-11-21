#pragma once
#ifdef CORDIAL_ORBIS
#include <stdatomic.h>
void cordial_native_network_note(const char*,long,int);
#define NET_NOTE(kind,value,error) do {static atomic_uint notes; if(atomic_fetch_add(&notes,1)<16)cordial_native_network_note(kind,value,error);}while(0)
#else
#define NET_NOTE(kind,value,error) ((void)0)
#endif
