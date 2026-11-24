#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum ResourceStage {
    CACHE_MISS=1,CACHE_OPEN,CACHE_READ,CACHE_PUBLISH,APK_REQUEST,APK_READY,
    GL_PIXELS,GL_DECODE,GL_SNAPSHOT,ENGINE_LOAD,ENGINE_FAILURE,ENGINE_DISCONNECT,JOIN_PHASE,GL_ERROR_SITE
};
void cordial_resource_event(unsigned stage,uint64_t id,uint64_t revision,int status,
                           const void* payload,size_t bytes) __attribute__((weak));
#ifdef __cplusplus
}
#endif
