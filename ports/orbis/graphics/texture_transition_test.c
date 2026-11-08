/* Commit delayed barriers only after all fallible draw preparation succeeds. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ps4gl/ps4gl-texture-transition.h"
#define H(t,n) ((t)(uintptr_t)(n))
static PS4GLContext ctx;
static unsigned pass_open,ended,begun,barriers,memory_barriers,expect_fallback,fallbacks;
static VkImage images[4];
static unsigned levels[4];
VKAPI_ATTR void VKAPI_CALL vkCmdEndRenderPass(VkCommandBuffer c){assert(c==ctx.command&&pass_open);pass_open=0;++ended;}
VKAPI_ATTR void VKAPI_CALL vkCmdBeginRenderPass(VkCommandBuffer c,const VkRenderPassBeginInfo* b,VkSubpassContents s){
 assert(c==ctx.command&&!pass_open&&s==VK_SUBPASS_CONTENTS_INLINE);
 assert(b->framebuffer==ctx.active_framebuffer&&b->renderPass==ctx.active_pass);
 assert(b->renderArea.extent.width==64&&b->renderArea.extent.height==32);pass_open=1;++begun;
}
VKAPI_ATTR void VKAPI_CALL vkCmdPipelineBarrier(VkCommandBuffer c,VkPipelineStageFlags src,VkPipelineStageFlags dst,VkDependencyFlags f,uint32_t mn,const VkMemoryBarrier* m,uint32_t bn,const VkBufferMemoryBarrier* b,uint32_t n,const VkImageMemoryBarrier* i){
 (void)f;(void)b;assert(c==ctx.command&&!pass_open&&!bn);
 if(mn){assert(mn==1&&m&&src==VK_PIPELINE_STAGE_ALL_COMMANDS_BIT&&dst==VK_PIPELINE_STAGE_ALL_COMMANDS_BIT&&!n);++memory_barriers;return;}
 assert(n==1&&barriers<4&&src==VK_PIPELINE_STAGE_HOST_BIT&&dst==VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
 assert(i->oldLayout==VK_IMAGE_LAYOUT_PREINITIALIZED&&i->newLayout==VK_IMAGE_LAYOUT_GENERAL);
 assert(i->srcAccessMask==VK_ACCESS_HOST_WRITE_BIT&&i->dstAccessMask==VK_ACCESS_SHADER_READ_BIT);
 images[barriers]=i->image;levels[barriers++]=i->subresourceRange.levelCount;
}
/* The serial fallback is verified by the native fixture. Link stubs here reject
 * reaching any uploader work when the owned preparation predicate holds. */
#define BAD() assert(!"unexpected serial uploader call")
VKAPI_ATTR VkResult VKAPI_CALL vkCreateCommandPool(VkDevice d,const VkCommandPoolCreateInfo* i,const VkAllocationCallbacks* a,VkCommandPool* p){(void)d;(void)i;(void)a;(void)p;assert(expect_fallback);++fallbacks;return VK_ERROR_DEVICE_LOST;}
VKAPI_ATTR VkResult VKAPI_CALL vkAllocateCommandBuffers(VkDevice d,const VkCommandBufferAllocateInfo* i,VkCommandBuffer* b){(void)d;(void)i;(void)b;BAD();return VK_ERROR_DEVICE_LOST;}
VKAPI_ATTR VkResult VKAPI_CALL vkCreateFence(VkDevice d,const VkFenceCreateInfo* i,const VkAllocationCallbacks* a,VkFence* f){(void)d;(void)i;(void)a;(void)f;BAD();return VK_ERROR_DEVICE_LOST;}
VKAPI_ATTR VkResult VKAPI_CALL vkResetCommandBuffer(VkCommandBuffer c,VkCommandBufferResetFlags f){(void)c;(void)f;BAD();return VK_ERROR_DEVICE_LOST;}
VKAPI_ATTR VkResult VKAPI_CALL vkResetFences(VkDevice d,uint32_t n,const VkFence* f){(void)d;(void)n;(void)f;BAD();return VK_ERROR_DEVICE_LOST;}
VKAPI_ATTR VkResult VKAPI_CALL vkBeginCommandBuffer(VkCommandBuffer c,const VkCommandBufferBeginInfo* b){(void)c;(void)b;BAD();return VK_ERROR_DEVICE_LOST;}
VKAPI_ATTR VkResult VKAPI_CALL vkEndCommandBuffer(VkCommandBuffer c){(void)c;BAD();return VK_ERROR_DEVICE_LOST;}
VKAPI_ATTR void VKAPI_CALL vkGetDeviceQueue(VkDevice d,uint32_t f,uint32_t i,VkQueue* q){(void)d;(void)f;(void)i;(void)q;BAD();}
VKAPI_ATTR VkResult VKAPI_CALL vkQueueSubmit(VkQueue q,uint32_t n,const VkSubmitInfo* s,VkFence f){(void)q;(void)n;(void)s;(void)f;BAD();return VK_ERROR_DEVICE_LOST;}
VKAPI_ATTR VkResult VKAPI_CALL vkWaitForFences(VkDevice d,uint32_t n,const VkFence* f,VkBool32 all,uint64_t t){(void)d;(void)n;(void)f;(void)all;(void)t;BAD();return VK_ERROR_DEVICE_LOST;}
VKAPI_ATTR VkResult VKAPI_CALL vkDeviceWaitIdle(VkDevice d){(void)d;BAD();return VK_ERROR_DEVICE_LOST;}
VKAPI_ATTR void VKAPI_CALL vkDestroyFence(VkDevice d,VkFence f,const VkAllocationCallbacks* a){(void)d;(void)f;(void)a;BAD();}
VKAPI_ATTR void VKAPI_CALL vkDestroyCommandPool(VkDevice d,VkCommandPool p,const VkAllocationCallbacks* a){(void)d;(void)p;(void)a;BAD();}
int main(void){
 ctx.texture_owned_transitions=ctx.managed_frame=ctx.pass_open=pass_open=1;
 ctx.command=H(VkCommandBuffer,1);ctx.active_pass=H(VkRenderPass,2);ctx.active_framebuffer=H(VkFramebuffer,3);ctx.width=64;ctx.height=32;
 PS4GLSnapshot snap={0};snap.textures[0].image=H(VkImage,4);snap.textures[2].image=H(VkImage,5);
 assert(ps4glPrepareTextureTransition(&ctx,&snap.textures[0],3));
 assert(!ended&&!barriers); /* A later failed texture can free this unrecorded image. */
 memset(&snap,0,sizeof(snap));assert(!ended&&!barriers);
 snap.textures[0].image=H(VkImage,4);snap.textures[2].image=H(VkImage,5);
 assert(ps4glPrepareTextureTransition(&ctx,&snap.textures[0],3));assert(ps4glPrepareTextureTransition(&ctx,&snap.textures[2],1));
 snap.textures[1]=snap.textures[0];snap.textures[1].borrowed_snapshot=1;
 ps4glCommitTextureTransitions(&ctx,&snap);
 assert(ended==1&&begun==1&&memory_barriers==1&&barriers==2&&pass_open);
 assert(images[0]==H(VkImage,4)&&images[1]==H(VkImage,5)&&levels[0]==3&&levels[1]==1);
 for(unsigned i=0;i<3;++i)assert(!snap.textures[i].pending_transition_levels);
 ps4glCommitTextureTransitions(&ctx,&snap);assert(ended==1&&barriers==2);
 ctx.pass_open=pass_open=0;assert(ps4glPrepareTextureTransition(&ctx,&snap.textures[0],2));ps4glCommitTextureTransitions(&ctx,&snap);
 assert(ended==1&&begun==1&&barriers==3&&!pass_open);
 expect_fallback=1;ctx.active_query=1;assert(!ps4glPrepareTextureTransition(&ctx,&snap.textures[0],1));assert(fallbacks==1&&!snap.textures[0].pending_transition_levels);
 ctx.active_query=0;ctx.texture_owned_transitions=0;assert(!ps4glPrepareTextureTransition(&ctx,&snap.textures[0],1));assert(fallbacks==2);
 puts("PASS owned texture transitions: deferred commit, failed preparation, duplicate borrow, exact pass resume and no upload submission/wait");return 0;
}
