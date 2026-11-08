/* Actual generated sync entry points; only memory allocation is substituted. */
#undef NDEBUG
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include "vk_ps4_internal.h"
void *vk_ps4_alloc_zero(const VkAllocationCallbacks *a,size_t size,size_t align){(void)a;(void)align;return calloc(1,size);}
void vk_ps4_free(const VkAllocationCallbacks *a,void *p){(void)a;free(p);}
GnmError PS4_SYSV_ABI sceGnmDirectMemoryAllocate(GnmDirectMemory *m,uint64_t size,uint64_t alignment,int32_t type,int32_t protection){
    (void)alignment;(void)type;(void)protection;
    m->mapped=calloc(1,size);assert(m->mapped);m->allocated=true;return GNM_ERROR_OK;
}
void PS4_SYSV_ABI sceGnmDirectMemoryRelease(GnmDirectMemory *m){free(m->mapped);m->mapped=NULL;m->allocated=false;}
static void check(VkDevice d,VkFence f,bool done){
    assert(vk_ps4_GetFenceStatus(d,f)==(done?VK_SUCCESS:VK_NOT_READY));
    assert(vk_ps4_WaitForFences(d,1,&f,VK_TRUE,0)==(done?VK_SUCCESS:VK_TIMEOUT));
}
int main(void){
    VkPs4Device dev={0};VkDevice d=(VkDevice)&dev;
    for(unsigned signaled=0;signaled<2;++signaled){
        VkFenceCreateInfo ci={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,.flags=signaled?VK_FENCE_CREATE_SIGNALED_BIT:0};
        VkFence f=VK_NULL_HANDLE;assert(vk_ps4_CreateFence(d,&ci,NULL,&f)==VK_SUCCESS);
        VkPs4Fence *state=(VkPs4Fence*)f;check(d,f,signaled);
        for(unsigned i=0;i<3;++i){
            assert(vk_ps4_ResetFences(d,1,&f)==VK_SUCCESS);check(d,f,false);
            /* Acquisition completion is CPU-only, without an EOP write. */
            state->signaled=true;check(d,f,true);
            assert(vk_ps4_ResetFences(d,1,&f)==VK_SUCCESS);check(d,f,false);
            ++state->signal_value;check(d,f,false);
            *state->label=state->signal_value;check(d,f,true);
        }
        /* Reset must remain unmatched even after the 32-bit counter wraps. */
        state->signal_value=0;state->signaled=false;*state->label=0;check(d,f,true);
        assert(vk_ps4_ResetFences(d,1,&f)==VK_SUCCESS);check(d,f,false);
        ++state->signal_value;check(d,f,false);*state->label=state->signal_value;check(d,f,true);
        vk_ps4_DestroyFence(d,f,NULL);
    }
    puts("PASS fence fresh/reset/CPU acquisition/GPU completion/wrapped counter");return 0;
}
