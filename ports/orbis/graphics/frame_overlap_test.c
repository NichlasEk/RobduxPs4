/* Real frame owners with independent pending fences and explicit bundle retirement. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ps4gl/ps4gl-frame.h"
#include "ps4gl/ps4gl-present-trace.h"
#define H(t,n) ((t)(uintptr_t)(n))
static PS4GLContext ctx;
static unsigned pending[3],retired[3],resolved[3],presents,timeout_fence;
static PS4GLSnapshot snapshots[3];
static VkResult idle_result=VK_SUCCESS,prepare_result=VK_SUCCESS;
PS4GLContext* ps4glCurrentContext(void){return &ctx;}
void ps4glMakeCurrent(PS4GLContext* c){assert(c==&ctx);}
void ps4glBeginFrame(VkCommandBuffer b,VkRenderPass p,VkFramebuffer f,GLint w,GLint h){(void)p;(void)f;(void)w;(void)h;assert(!ctx.command);ctx.command=b;ctx.managed_frame=1;}
void ps4glEndFrame(void){ctx.command=VK_NULL_HANDLE;ctx.managed_frame=0;}
void ps4glReleaseVertexSnapshots(PS4GLContext* c){(void)c;assert(!"overlap owner used global retirement");}
void ps4glRetireRecordingResources(PS4GLContext* c,PS4GLRecordingResources* r){
 assert(c==&ctx&&r!=&ctx.recording);unsigned id=(unsigned)(uintptr_t)r->upload_pages[0].buffer;
 assert(id&&id<3&&!pending[id]);++retired[id];r->snapshots=NULL;r->snapshot_count=r->snapshot_capacity=0;
 r->upload_pages[0].used=0;r->query_pins[0]=0;
}
void ps4glDiscardRecordingResources(PS4GLContext* c,PS4GLRecordingResources* r){(void)c;memset(r,0,sizeof(*r));}
void ps4glPresentTraceBegin(PS4GLPresentTrace* t,PS4GLContext* c){(void)t;(void)c;}
void ps4glPresentTraceEnd(void){}
static void complete(PS4GLContext* c,const PS4GLRecordingResources* r){assert(c==&ctx);unsigned id=(unsigned)(uintptr_t)r->upload_pages[0].buffer;assert(!pending[id]);++resolved[id];}
VKAPI_ATTR VkResult VKAPI_CALL vkQueueSubmit(VkQueue q,uint32_t n,const VkSubmitInfo* s,VkFence f){(void)q;assert(n==1);unsigned id=(unsigned)(uintptr_t)f;assert((unsigned)(uintptr_t)*s->pCommandBuffers==id&&!pending[id]);pending[id]=1;return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkWaitForFences(VkDevice d,uint32_t n,const VkFence* f,VkBool32 all,uint64_t t){(void)d;(void)n;(void)all;(void)t;unsigned id=(unsigned)(uintptr_t)*f;if(id==timeout_fence)return VK_TIMEOUT;pending[id]=0;return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkGetFenceStatus(VkDevice d,VkFence f){(void)d;return pending[(uintptr_t)f]?VK_NOT_READY:VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkResetFences(VkDevice d,uint32_t n,const VkFence* f){(void)d;(void)n;assert(!pending[(uintptr_t)*f]);return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkResetCommandBuffer(VkCommandBuffer b,VkCommandBufferResetFlags f){(void)f;assert(!pending[(uintptr_t)b]);return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkBeginCommandBuffer(VkCommandBuffer b,const VkCommandBufferBeginInfo* p){(void)p;assert(!pending[(uintptr_t)b]);return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkEndCommandBuffer(VkCommandBuffer b){assert(ctx.command!=b);return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkDeviceWaitIdle(VkDevice d){(void)d;if(idle_result!=VK_SUCCESS)return idle_result;pending[1]=pending[2]=0;return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkQueuePresentKHR(VkQueue q,const VkPresentInfoKHR* p){(void)q;assert(!pending[*p->pImageIndices+1]);++presents;return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkAcquireNextImageKHR(VkDevice d,VkSwapchainKHR s,uint64_t t,VkSemaphore m,VkFence f,uint32_t* i){(void)d;(void)s;(void)t;(void)m;*i=(unsigned)(uintptr_t)f-1;return VK_SUCCESS;}
VKAPI_ATTR void VKAPI_CALL vkCmdPipelineBarrier(VkCommandBuffer c,VkPipelineStageFlags a,VkPipelineStageFlags b,VkDependencyFlags f,uint32_t n,const VkMemoryBarrier* m,uint32_t bn,const VkBufferMemoryBarrier* bm,uint32_t in,const VkImageMemoryBarrier* im){(void)c;(void)a;(void)b;(void)f;(void)n;(void)m;(void)bn;(void)bm;(void)in;(void)im;}
VKAPI_ATTR void VKAPI_CALL vkDestroyCommandPool(VkDevice d,VkCommandPool p,const VkAllocationCallbacks* a){(void)d;(void)p;(void)a;}
VKAPI_ATTR void VKAPI_CALL vkDestroyFence(VkDevice d,VkFence f,const VkAllocationCallbacks* a){(void)d;(void)a;assert(!pending[(uintptr_t)f]);}
static PS4GLFrameOwner owner(unsigned id){return (PS4GLFrameOwner){.device=H(VkDevice,1),.queue=H(VkQueue,1),.swap=H(VkSwapchainKHR,1),.pass=H(VkRenderPass,1),.command=H(VkCommandBuffer,id),.fence=H(VkFence,id),.allow_overlap=1,.width=16,.height=16,.targets={H(VkFramebuffer,1),H(VkFramebuffer,2)}};}
static void record(unsigned id){ctx.recording.snapshots=&snapshots[id];ctx.recording.snapshot_count=ctx.recording.snapshot_capacity=1;ctx.recording.upload_pages[0]=(PS4GLUploadPage){.buffer=H(VkBuffer,id),.used=64};ctx.recording.upload_page_count=1;ctx.recording.query_pins[0]=1u<<id;}
int main(void){
 ctx.program_device=H(VkDevice,1);ctx.program_pass=H(VkRenderPass,1);ctx.complete_queries=complete;
 PS4GLFrameOwner a=owner(1),b=owner(2);assert(!ps4glFrameBegin(&a));record(1);assert(!ps4glFrameSubmitPending(&a));
 timeout_fence=1;assert(ps4glFrameWait(&a,0)==VK_TIMEOUT);assert(ctx.detached_recordings==1);
 assert(!ps4glFrameBegin(&b)&&pending[1]);record(2);PS4GLRecordingResources saved=ctx.recording;
 timeout_fence=0;assert(!ps4glFramePresent(&a));assert(retired[1]==1&&resolved[1]==1&&ctx.command==b.command&&!memcmp(&saved,&ctx.recording,sizeof(saved)));
 assert(!ps4glFrameSubmitPending(&b)&&ctx.detached_recordings==1);
 assert(!ps4glFrameBegin(&a)&&pending[2]&&ctx.recording.upload_pages[0].buffer==H(VkBuffer,1));record(1);
 assert(!ps4glFrameSubmitPending(&a)&&ctx.detached_recordings==2&&pending[1]&&pending[2]);
 assert(ps4glFrameWait(&b,1)==VK_SUCCESS&&pending[1]&&!pending[2]);assert(!ps4glFramePresent(&b)&&ctx.detached_recordings==1&&retired[2]==1);
 assert(!ps4glFramePresent(&a)&&!ctx.detached_recordings&&retired[1]==2);
 assert(!ps4glFrameBegin(&a));record(1);ctx.active_query=1;assert(ps4glFrameSubmitPending(&a)<0&&ctx.command==a.command&&!a.failed);ctx.active_query=0;
 assert(!ps4glFrameQuiesce(&a)&&!ctx.detached_recordings&&retired[1]==3);
 assert(!ps4glFrameDestroy(&a)&&!ps4glFrameDestroy(&b));assert(presents==3);
 a=owner(1);b=owner(2);assert(!ps4glFrameBegin(&a));record(1);assert(!ps4glFrameSubmitPending(&a));assert(!ps4glFrameBegin(&b));record(2);assert(!ps4glFrameSubmitPending(&b));
 unsigned old_a=retired[1],old_b=retired[2];idle_result=VK_ERROR_DEVICE_LOST;
 assert(ps4glFrameQuiesce(&a)<0&&pending[1]&&pending[2]&&ctx.detached_recordings==2&&retired[1]==old_a&&retired[2]==old_b);
 idle_result=VK_SUCCESS;assert(!ps4glFrameQuiesce(&a)&&ctx.detached_recordings==1&&retired[1]==old_a+1&&retired[2]==old_b);
 assert(!ps4glFrameQuiesce(&b)&&!ctx.detached_recordings&&retired[2]==old_b+1);assert(!ps4glFrameDestroy(&a)&&!ps4glFrameDestroy(&b));
 a=owner(1);assert(!ps4glFrameBegin(&a));record(1);prepare_result=VK_ERROR_SURFACE_LOST_KHR;
 assert(ps4glFrameSubmitPending(&a)<0&&a.failed&&a.resources_detached&&ctx.detached_recordings==1&&!pending[1]);
 prepare_result=VK_SUCCESS;assert(!ps4glFrameQuiesce(&a)&&!ctx.detached_recordings);assert(!ps4glFrameDestroy(&a));
 puts("PASS two frame owners: pending A with active B, scoped retirement, retained pages, independent fences, reverse completion and query guard");return 0;
}

VkResult cordialSwapchainPrepareRender(VkSwapchainKHR swap,uint32_t image){(void)swap;(void)image;return prepare_result;}
