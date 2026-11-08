/* Real frame-owner code with deterministic Vulkan completion/failure injection.
 * Native tests separately verify the GPU pixels; this checks forbidden reuse. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ps4gl/ps4gl-frame.h"
#include "ps4gl/ps4gl-present-trace.h"
#define HANDLE(t,n) ((t)(uintptr_t)(n))
static PS4GLContext context;
static PS4GLContext* current=&context;
static unsigned submits,waits,resets,releases,presents,queries,pending;
static VkResult wait_result=VK_SUCCESS,submit_result=VK_SUCCESS,idle_result=VK_SUCCESS;
PS4GLContext* ps4glCurrentContext(void){return current;}
void ps4glMakeCurrent(PS4GLContext* c){current=c;}
void ps4glBeginFrame(VkCommandBuffer c,VkRenderPass p,VkFramebuffer f,GLint w,GLint h){
 (void)p;(void)f;(void)w;(void)h;assert(!pending);context.command=c;context.managed_frame=1;
}
void ps4glEndFrame(void){context.command=VK_NULL_HANDLE;context.managed_frame=0;}
void ps4glReleaseVertexSnapshots(PS4GLContext* c){assert(!pending);++releases;c->snapshot_count=0;}
void ps4glPresentTraceBegin(PS4GLPresentTrace* t,PS4GLContext* c){(void)t;(void)c;}
void ps4glPresentTraceEnd(void){}
static void complete(PS4GLContext* c){(void)c;assert(!pending);++queries;}
VKAPI_ATTR VkResult VKAPI_CALL vkQueueSubmit(VkQueue q,uint32_t n,const VkSubmitInfo* s,VkFence f){
 (void)q;(void)n;(void)s;(void)f;assert(!pending);++submits;if(submit_result==VK_SUCCESS)pending=1;return submit_result;
}
VKAPI_ATTR VkResult VKAPI_CALL vkWaitForFences(VkDevice d,uint32_t n,const VkFence* f,VkBool32 all,uint64_t t){
 (void)d;(void)n;(void)f;(void)all;(void)t;++waits;if(wait_result==VK_SUCCESS)pending=0;return wait_result;
}
VKAPI_ATTR VkResult VKAPI_CALL vkGetFenceStatus(VkDevice d,VkFence f){(void)d;(void)f;return pending?VK_NOT_READY:VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkResetFences(VkDevice d,uint32_t n,const VkFence* f){(void)d;(void)n;(void)f;assert(!pending);return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkResetCommandBuffer(VkCommandBuffer c,VkCommandBufferResetFlags f){(void)c;(void)f;assert(!pending);++resets;return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkBeginCommandBuffer(VkCommandBuffer c,const VkCommandBufferBeginInfo* b){(void)c;(void)b;assert(!pending);return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkEndCommandBuffer(VkCommandBuffer c){(void)c;return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkDeviceWaitIdle(VkDevice d){(void)d;if(idle_result==VK_SUCCESS)pending=0;return idle_result;}
VKAPI_ATTR VkResult VKAPI_CALL vkQueuePresentKHR(VkQueue q,const VkPresentInfoKHR* p){(void)q;(void)p;assert(!pending);++presents;return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkAcquireNextImageKHR(VkDevice d,VkSwapchainKHR s,uint64_t t,VkSemaphore m,VkFence f,uint32_t* i){(void)d;(void)s;(void)t;(void)m;(void)f;*i=0;return VK_SUCCESS;}
VKAPI_ATTR void VKAPI_CALL vkCmdPipelineBarrier(VkCommandBuffer c,VkPipelineStageFlags a,VkPipelineStageFlags b,VkDependencyFlags f,uint32_t n,const VkMemoryBarrier* m,uint32_t bn,const VkBufferMemoryBarrier* bm,uint32_t in,const VkImageMemoryBarrier* im){(void)c;(void)a;(void)b;(void)f;(void)n;(void)m;(void)bn;(void)bm;(void)in;(void)im;}
/* Init/destroy linkage; these tests start with an already initialised owner. */
VKAPI_ATTR VkResult VKAPI_CALL vkCreateCommandPool(VkDevice d,const VkCommandPoolCreateInfo* p,const VkAllocationCallbacks* a,VkCommandPool* o){(void)d;(void)p;(void)a;*o=HANDLE(VkCommandPool,1);return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkAllocateCommandBuffers(VkDevice d,const VkCommandBufferAllocateInfo* a,VkCommandBuffer* o){(void)d;(void)a;*o=HANDLE(VkCommandBuffer,1);return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkCreateFence(VkDevice d,const VkFenceCreateInfo* f,const VkAllocationCallbacks* a,VkFence* o){(void)d;(void)f;(void)a;*o=HANDLE(VkFence,1);return VK_SUCCESS;}
VKAPI_ATTR void VKAPI_CALL vkDestroyCommandPool(VkDevice d,VkCommandPool p,const VkAllocationCallbacks* a){(void)d;(void)p;(void)a;assert(!pending);}
VKAPI_ATTR void VKAPI_CALL vkDestroyFence(VkDevice d,VkFence f,const VkAllocationCallbacks* a){(void)d;(void)f;(void)a;assert(!pending);}
static PS4GLFrameOwner fresh(void){
 assert(!pending);memset(&context,0,sizeof(context));submits=waits=resets=releases=presents=queries=0;
 wait_result=submit_result=idle_result=VK_SUCCESS;
 context.command=HANDLE(VkCommandBuffer,1);context.managed_frame=1;context.snapshot_count=5;context.complete_queries=complete;
 context.program_device=HANDLE(VkDevice,1);context.program_pass=HANDLE(VkRenderPass,1);
 return (PS4GLFrameOwner){.device=context.program_device,.queue=HANDLE(VkQueue,1),.pass=context.program_pass,
  .command=context.command,.fence=HANDLE(VkFence,1),.context=&context,.state=1,.frames=1,.width=16,.height=16};
}
int main(void){
 PS4GLFrameOwner f=fresh();assert(!ps4glFrameSubmitPending(&f));
 assert(f.state==3&&submits==1&&!waits&&!resets&&!releases&&context.snapshot_count==5&&!context.command);
 assert(f.submitted_serial==1&&f.completed_serial==0);
 assert(!ps4glFrameSubmitPending(&f)&&submits==1&&f.submitted_serial==1);
 PS4GLContext other={0};other.program_device=context.program_device;other.program_pass=context.program_pass;
 current=&other;assert(ps4glFrameBegin(&f)<0&&!waits&&!queries&&!f.failed&&pending);current=&context;
 wait_result=VK_TIMEOUT;assert(ps4glFrameWait(&f,0)==VK_TIMEOUT&&!f.failed&&f.state==3&&pending);
 assert(!queries&&!releases&&context.snapshot_count==5);
 wait_result=VK_SUCCESS;assert(ps4glFrameWait(&f,1)==VK_SUCCESS&&f.state==2&&queries==1);
 assert(f.completed_serial==1);
 unsigned before=waits;assert(ps4glFrameWait(&f,0)==VK_SUCCESS&&waits==before&&queries==1);
 assert(!ps4glFrameSubmitPending(&f)&&submits==1);assert(!ps4glFrameSubmit(&f)&&submits==2&&queries==2&&f.submitted_serial==2&&f.completed_serial==2);
 f=fresh();assert(!ps4glFrameSubmitPending(&f));assert(!ps4glFrameBegin(&f));
 assert(f.state==1&&waits==1&&resets==1&&releases==1&&queries==1);
 f=fresh();assert(!ps4glFrameSubmitPending(&f));assert(!ps4glFramePresent(&f));
 assert(!f.state&&submits==1&&waits==1&&presents==1&&resets==1&&releases==1);
 f=fresh();assert(!ps4glFrameSubmitPending(&f));wait_result=VK_TIMEOUT;
 assert(ps4glFrameBegin(&f)<0&&f.failed&&pending&&!resets&&!releases);
 idle_result=VK_ERROR_DEVICE_LOST;assert(ps4glFrameQuiesce(&f)<0&&pending&&!releases);
 idle_result=VK_SUCCESS;assert(!ps4glFrameQuiesce(&f)&&!pending&&releases==1&&queries==1);
 f=fresh();assert(!ps4glFrameSubmitPending(&f));wait_result=VK_ERROR_DEVICE_LOST;
 assert(ps4glFrameWait(&f,1)==VK_ERROR_DEVICE_LOST&&f.failed&&!releases&&pending);
 assert(!ps4glFrameQuiesce(&f)&&!pending&&releases==1);
 f=fresh();submit_result=VK_ERROR_DEVICE_LOST;assert(ps4glFrameSubmitPending(&f)<0&&f.failed&&!pending&&!releases);
 assert(!ps4glFrameQuiesce(&f)&&releases==1);
 f=fresh();f.submitted_serial=f.completed_serial=UINT64_MAX;assert(ps4glFrameSubmitPending(&f)<0&&f.failed&&!submits&&!pending);
 assert(!ps4glFrameQuiesce(&f));
 puts("PASS pending owner: timeout, idempotence, replay, completion, reuse/present guards and failure cleanup");
 return 0;
}
