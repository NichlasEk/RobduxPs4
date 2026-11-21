#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <pthread.h>
static int initialized=1;
#include "ps4gl/ps4gl-compiler-worker.h"
static pthread_t owner;
static unsigned ticks,completed;
static void progress(void){assert(pthread_equal(owner,pthread_self()));++ticks;}
static int compile_vulkan_sync(int stage,const char *source,uint32_t **words,
                              size_t *bytes,char *log,size_t capacity){
    assert(!pthread_equal(owner,pthread_self()));
    usleep(20000); /* Keep job pending long enough to exercise UI pumping. */
    assert(stage==1 && !strcmp(source,"owned source"));
    *words=malloc(sizeof(uint32_t));assert(*words);**words=42;*bytes=4;
    snprintf(log,capacity,"result from worker");++completed;return 1;
}
int main(void){
    owner=pthread_self();
    for(unsigned round=0;round<3;++round){
        assert(ps4glGLSLStartWorker(progress));
        for(unsigned i=0;i<4;++i){
            uint32_t *words=NULL;size_t bytes=0;char log[64];
            assert(ps4glCompileVulkanGLSL(1,"owned source",&words,&bytes,log,sizeof(log)));
            assert(bytes==4 && *words==42 && !strcmp(log,"result from worker"));free(words);
        }
        compiler_worker_stop();assert(!compiler_worker.active);
    }
    assert(ticks && completed==12);
    initialized=0;assert(!ps4glGLSLStartWorker(progress));
    puts("PASS worker thread identity, owner UI pump, result visibility, join and restart");
}
