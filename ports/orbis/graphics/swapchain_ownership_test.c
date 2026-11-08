/* Executes the generated donor entry points with deterministic native flip,
 * GPU-label and clock behaviour. No Vulkan ownership logic is mocked. */
#undef NDEBUG
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vk_ps4_internal.h"
#include "swapchain-ownership.h"
#include "flip-defer.h"
static VkPs4Device device;
static VkPs4Queue queue;
static uint64_t now_ns;
static unsigned sleeps,flips,idles,fence_waits,fail_flip;
static volatile uint32_t *pending_label,*required_label;
static uint32_t required_value;
static unsigned deferred_submits,deferred_waits,fail_deferred_submit,fail_deferred_wait;
int cordial_test_clock_gettime(clockid_t clock,struct timespec *t) {
    assert(clock==CLOCK_MONOTONIC);t->tv_sec=now_ns/1000000000ULL;t->tv_nsec=now_ns%1000000000ULL;return 0;
}
int cordial_test_nanosleep(const struct timespec *t,struct timespec *remaining) {
    (void)remaining;++sleeps;now_ns+=(uint64_t)t->tv_sec*1000000000ULL+t->tv_nsec;
    if(pending_label){*pending_label=required_value;pending_label=NULL;}return 0;
}
void vk_ps4_log(const char *format,...) {(void)format;}
void vk_ps4_log_raw(const char *text) {(void)text;}
VKAPI_ATTR VkResult VKAPI_CALL vk_ps4_DeviceWaitIdle(VkDevice d){(void)d;++idles;return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vk_ps4_WaitForFences(VkDevice d,uint32_t n,const VkFence *f,VkBool32 all,uint64_t timeout){
    (void)d;(void)n;(void)f;(void)all;(void)timeout;++fence_waits;return VK_SUCCESS;
}
GnmError PS4_SYSV_ABI sceGnmVideoOutSubmitFlipAndWait(GnmVideoOut *vo,uint32_t image,int64_t argument,int32_t mode) {
    assert(image<2&&argument==vo->frame&&mode==GNM_VIDEO_OUT_FLIP_VSYNC);
    if(required_label)assert(*required_label==required_value);
    ++flips;if(flips==fail_flip)return GNM_ERROR_INVALID_ARGS;
    ++vo->frame;return GNM_ERROR_OK;
}
GnmError cordial_flip_submit(GnmVideoOut *vo,uint32_t image,int64_t arg){
    assert(image<2 && arg==(int64_t)vo->frame);++deferred_submits;
    return fail_deferred_submit?GNM_ERROR_INVALID_ARGS:GNM_ERROR_OK;
}
GnmError cordial_flip_wait(GnmVideoOut *vo,uint32_t image,int64_t arg){
    assert(image<2 && arg==(int64_t)vo->frame-1);++deferred_waits;
    return fail_deferred_wait?GNM_ERROR_INVALID_ARGS:GNM_ERROR_OK;
}
static CordialSwapchain fresh(void) {
    deferred_submits=deferred_waits=fail_deferred_submit=fail_deferred_wait=0;
    queue.device=&device;now_ns=0;sleeps=flips=idles=fence_waits=fail_flip=0;
    pending_label=required_label=NULL;required_value=0;
    CordialSwapchain sc={0};sc.base.device=&device;sc.base.image_count=2;sc.base.video_out.numbuffers=2;return sc;
}
static VkResult acquire(CordialSwapchain *sc,uint64_t timeout,VkPs4Semaphore *s,VkPs4Fence *f,uint32_t *index) {
    return vk_ps4_AcquireNextImageKHR((VkDevice)&device,(VkSwapchainKHR)sc,timeout,(VkSemaphore)s,(VkFence)f,index);
}
static VkResult present(CordialSwapchain *sc,uint32_t index,VkPs4Semaphore *s,VkResult *one) {
    VkSwapchainKHR swap=(VkSwapchainKHR)sc;VkSemaphore sem=(VkSemaphore)s;
    VkPresentInfoKHR info={.sType=VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,.swapchainCount=1,
        .pSwapchains=&swap,.pImageIndices=&index,.pResults=one,.waitSemaphoreCount=s?1:0,.pWaitSemaphores=s?&sem:NULL};
    return vk_ps4_QueuePresentKHR((VkQueue)&queue,&info);
}
int main(void) {
    for(unsigned use_fence=0;use_fence<2;++use_fence) {
        CordialSwapchain sc=fresh();VkPs4Fence f[4]={0};VkPs4Semaphore s[4]={0};uint32_t idx[4]={99,99,99,99};
        for(unsigned i=0;i<2;++i)assert(acquire(&sc,0,use_fence?NULL:&s[i],use_fence?&f[i]:NULL,&idx[i])==VK_SUCCESS);
        assert(idx[0]!=idx[1]&&sc.base.image_in_flight[0]&&sc.base.image_in_flight[1]);
        assert(!sc.base.image_fences[0]&&!sc.base.image_fences[1]);
        assert(acquire(&sc,0,&s[2],&f[2],&idx[2])==VK_NOT_READY);
        assert(!sleeps&&idx[2]==99&&!s[2].signaled&&!f[2].signaled&&!idles&&!fence_waits);
        assert(acquire(&sc,2500000,&s[2],&f[2],&idx[2])==VK_TIMEOUT);
        assert(now_ns==2500000&&sleeps==3&&idx[2]==99&&!f[2].signaled&&!s[2].signaled&&!idles&&!fence_waits);
        VkResult one=VK_SUCCESS;
        assert(present(&sc,2,NULL,&one)==VK_ERROR_INITIALIZATION_FAILED&&one==VK_ERROR_INITIALIZATION_FAILED&&!flips);
        assert(present(&sc,idx[0],NULL,&one)==VK_SUCCESS&&one==VK_SUCCESS&&flips==1&&sc.base.video_out.frame==1);
        assert(!sc.base.image_in_flight[idx[0]]&&sc.base.image_in_flight[idx[1]]);
        assert(present(&sc,idx[0],NULL,&one)==VK_ERROR_INITIALIZATION_FAILED&&flips==1);
        assert(acquire(&sc,UINT64_MAX,NULL,&f[3],&idx[3])==VK_SUCCESS&&idx[3]==idx[0]);
    }
    /* Acquisition fences can be destroyed as soon as their signals complete. */
    CordialSwapchain sc=fresh();uint32_t index=99;
    for(unsigned i=0;i<2;++i){VkPs4Fence *f=calloc(1,sizeof(*f));assert(f);assert(acquire(&sc,0,NULL,f,&index)==VK_SUCCESS&&f->signaled);free(f);}
    VkPs4Fence f={0};index=99;assert(acquire(&sc,0,NULL,&f,&index)==VK_NOT_READY&&index==99);
    /* Queue completion, not CPU submission, must precede the flip. */
    sc=fresh();assert(acquire(&sc,0,NULL,&f,&index)==VK_SUCCESS);
    uint32_t label=0;VkPs4Semaphore sem={0};sem.label=&label;sem.signal_value=7;
    pending_label=required_label=&label;required_value=7;VkResult one=VK_SUCCESS;
    assert(present(&sc,index,&sem,&one)==VK_SUCCESS&&sleeps==1&&flips==1&&!sem.signaled&&label==7);
    /* A flip error cannot silently recycle or allow retries on uncertain state. */
    sc=fresh();f.signaled=false;assert(acquire(&sc,0,NULL,&f,&index)==VK_SUCCESS);fail_flip=1;
    assert(present(&sc,index,NULL,&one)==VK_ERROR_SURFACE_LOST_KHR&&one==VK_ERROR_SURFACE_LOST_KHR);
    assert(sc.lost&&sc.base.image_in_flight[index]&&sc.base.video_out.frame==0);
    f.signaled=false;index=99;assert(acquire(&sc,0,NULL,&f,&index)==VK_ERROR_SURFACE_LOST_KHR&&index==99&&!f.signaled);
    assert(present(&sc,0,NULL,&one)==VK_ERROR_SURFACE_LOST_KHR&&flips==1);
    /* Multiple results describe actual flips, including after one fails. */
    CordialSwapchain a=fresh(),b=fresh();uint32_t indices[2];VkPs4Fence fences[2]={0};
    assert(acquire(&a,0,NULL,&fences[0],&indices[0])==VK_SUCCESS);
    assert(acquire(&b,0,NULL,&fences[1],&indices[1])==VK_SUCCESS);
    VkSwapchainKHR swaps[2]={(VkSwapchainKHR)&a,(VkSwapchainKHR)&b};VkResult results[2];
    VkPresentInfoKHR info={.sType=VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,.swapchainCount=2,.pSwapchains=swaps,.pImageIndices=indices,.pResults=results};
    fail_flip=1;assert(vk_ps4_QueuePresentKHR((VkQueue)&queue,&info)==VK_ERROR_SURFACE_LOST_KHR);
    assert(results[0]==VK_ERROR_SURFACE_LOST_KHR&&results[1]==VK_SUCCESS&&a.lost&&!b.lost);
    assert(a.base.image_in_flight[indices[0]]&&!b.base.image_in_flight[indices[1]]&&flips==2);
    sc=fresh();assert(cordialSwapchainDeferredFlipState((VkSwapchainKHR)&sc)==0);
    assert(cordialSwapchainDeferredFlipState(VK_NULL_HANDLE)==-1);
    assert(cordialSwapchainDeferredFlip((VkSwapchainKHR)&sc,1)==VK_SUCCESS);
    assert(cordialSwapchainDeferredFlipState((VkSwapchainKHR)&sc)==1);
    CordialSwapchain replacement=fresh();
    assert(cordialSwapchainDeferredFlipState((VkSwapchainKHR)&replacement)==0);
    assert(acquire(&sc,0,NULL,&f,&index)==VK_SUCCESS&&index==0);
    uint32_t other;assert(acquire(&sc,0,NULL,&f,&other)==VK_SUCCESS&&other==1);
    assert(present(&sc,index,NULL,&one)==VK_SUCCESS&&sc.flip_pending&&!sc.base.image_in_flight[index]);
    assert(deferred_submits==1&&!deferred_waits&&sc.base.video_out.frame==1);
    assert(acquire(&sc,0,NULL,&f,&index)==VK_SUCCESS&&index==0&&!deferred_waits);
    assert(cordialSwapchainPrepareRender((VkSwapchainKHR)&sc,other)==VK_SUCCESS&&!deferred_waits);
    assert(cordialSwapchainPrepareRender((VkSwapchainKHR)&sc,index)==VK_SUCCESS&&deferred_waits==1&&!sc.flip_pending&&sc.base.image_in_flight[index]);
    assert(present(&sc,other,NULL,&one)==VK_SUCCESS&&deferred_submits==2&&deferred_waits==1);
    assert(present(&sc,index,NULL,&one)==VK_SUCCESS&&deferred_submits==3&&deferred_waits==2);
    assert(cordialSwapchainDeferredFlip((VkSwapchainKHR)&sc,0)==VK_SUCCESS&&deferred_waits==3&&!sc.flip_pending&&!sc.defer_flip);
    sc=fresh();assert(cordialSwapchainDeferredFlip((VkSwapchainKHR)&sc,1)==VK_SUCCESS);
    assert(acquire(&sc,0,NULL,&f,&index)==VK_SUCCESS);fail_deferred_submit=1;
    assert(present(&sc,index,NULL,&one)==VK_ERROR_SURFACE_LOST_KHR&&sc.lost&&sc.base.image_in_flight[index]&&!sc.flip_pending&&sc.base.video_out.frame==0);
    sc=fresh();assert(cordialSwapchainDeferredFlip((VkSwapchainKHR)&sc,1)==VK_SUCCESS);
    assert(acquire(&sc,0,NULL,&f,&index)==VK_SUCCESS);assert(present(&sc,index,NULL,&one)==VK_SUCCESS);
    fail_deferred_wait=1;assert(cordialSwapchainDrainFlip((VkSwapchainKHR)&sc)==VK_ERROR_SURFACE_LOST_KHR&&sc.lost&&sc.flip_pending);
    assert(cordialSwapchainDeferredFlip((VkSwapchainKHR)&sc,0)==VK_ERROR_SURFACE_LOST_KHR&&sc.defer_flip);
    puts("PASS deferred flip: CPU reacquire, wait before matching GPU reuse, ordered single pending flip, disable drain and error retention");
    puts("PASS swapchain ownership: no early reuse, exact timeout/signals, fence lifetime, GPU wait, presentation failure and per-swapchain results");
    return 0;
}
