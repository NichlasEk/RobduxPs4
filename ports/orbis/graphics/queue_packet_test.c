/* Generated queue/sync code: capture submissions, retaining A while preparing B. */
#undef NDEBUG
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "vk_ps4_internal.h"
static void* packets[8];static unsigned calls,fail_submit;
void *vk_ps4_alloc_zero(const VkAllocationCallbacks* a,size_t n,size_t align){(void)a;(void)align;return calloc(1,n);}
void vk_ps4_free(const VkAllocationCallbacks* a,void* p){(void)a;free(p);}
void vk_ps4_log(const char* f,...){(void)f;}
GnmError PS4_SYSV_ABI sceGnmDirectMemoryAllocate(GnmDirectMemory* m,uint64_t n,uint64_t a,int32_t t,int32_t p){(void)a;(void)t;(void)p;assert(n>=512);m->mapped=calloc(1,n);m->allocated=true;return GNM_ERROR_OK;}
void PS4_SYSV_ABI sceGnmDirectMemoryRelease(GnmDirectMemory* m){free(m->mapped);m->mapped=NULL;m->allocated=false;}
GnmCommandBuffer sceGnmCmdInit(void* p,uint32_t n,GnmCommandCallbackFunc* cb,void* d){(void)cb;(void)d;return (GnmCommandBuffer){.beginptr=p,.cmdptr=p,.endptr=(uint32_t*)p+n/4};}
void sceGnmDrawCmdEventWriteEop(GnmCommandBuffer* c,GnmEventType e,uint64_t addr,GnmEventDataSel sel,uint64_t value){(void)e;(void)sel;assert(c->endptr-c->cmdptr>=6);uint32_t data[]={0xc0044700,0,(uint32_t)addr,(uint32_t)(addr>>32),(uint32_t)value,0};memcpy(c->cmdptr,data,sizeof(data));c->cmdptr+=6;}
void sceGnmDrawCmdWaitMem(GnmCommandBuffer* c,GnmWaitRegMemFunc op,uint64_t addr,uint32_t ref,uint32_t mask){(void)c;(void)op;(void)addr;(void)ref;(void)mask;assert(!"no semaphore path in this test");}
int32_t PS4_SYSV_ABI sceGnmSubmitCommandBuffers(uint32_t n,void* const* a,uint32_t* s,void* const* ca,uint32_t* cs){(void)ca;(void)cs;assert(n==1&&s[0]==24&&calls<8);packets[calls++]=a[0];return fail_submit?-1:0;}
int main(void){
 uint32_t shared[64];memset(shared,0xa5,sizeof(shared));VkPs4Device dev={0};dev.gnm_epilogue_cmd=shared;dev.gnm_epilogue_cmd_dwords=64;VkPs4Queue q={.device=&dev};
 VkFenceCreateInfo ci={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};VkFence a,b;assert(!vk_ps4_CreateFence((VkDevice)&dev,&ci,NULL,&a));assert(!vk_ps4_CreateFence((VkDevice)&dev,&ci,NULL,&b));
 VkPs4Fence *fa=(VkPs4Fence*)a,*fb=(VkPs4Fence*)b;
 assert(!vk_ps4_QueueSubmit((VkQueue)&q,0,NULL,a));assert(packets[0]==(char*)fa->label+256);unsigned char saved[256];memcpy(saved,packets[0],sizeof(saved));
 assert(!vk_ps4_QueueSubmit((VkQueue)&q,0,NULL,b));assert(packets[1]==(char*)fb->label+256&&packets[0]!=packets[1]);assert(!memcmp(saved,packets[0],sizeof(saved)));
 for(unsigned i=0;i<64;++i)assert(shared[i]==UINT32_C(0xa5a5a5a5));
 assert(vk_ps4_ResetFences((VkDevice)&dev,1,&a)==VK_SUCCESS);assert(!memcmp(saved,packets[0],sizeof(saved)));
 fail_submit=1;assert(vk_ps4_QueueSubmit((VkQueue)&q,0,NULL,a)==VK_ERROR_DEVICE_LOST);assert(!fa->signaled&&*fa->label!=fa->signal_value);
 vk_ps4_DestroyFence((VkDevice)&dev,a,NULL);vk_ps4_DestroyFence((VkDevice)&dev,b,NULL);
 puts("PASS queue packets: distinct fence allocations, A immutable across B/reset, shared scratch untouched and failed signal stays unsignaled");return 0;
}
