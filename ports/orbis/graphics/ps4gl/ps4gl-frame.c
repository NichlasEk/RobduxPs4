#include "ps4gl-frame.h"
#include "../flip-defer.h"
#include "ps4gl-recording.h"
#include "ps4gl-present-trace.h"
#include <string.h>
#include <sys/time.h>
#include <stdio.h>
static int frame_result(PS4GLFrameOwner *f, VkResult r) {
  f->last_result=r;
  if(r!=VK_SUCCESS) { f->failed=1; return -1; }
  return 0;
}
/* Submitted recordings own their handles even while the GL context is idle.
 * The internal overlap mode uses per-recording cache/target/query pins. */
static int frame_detach_resources(PS4GLFrameOwner *f) {
  if(f->resources_detached)return 0;
  if(!f->context || (f->context->detached_recordings && !f->allow_overlap) || !ps4glMoveRecordingResources(&f->resources,&f->context->recording)) {
    f->failed=1;return -1;
  }
  ++f->context->detached_recordings;f->resources_detached=1;return 0;
}
static int frame_restore_resources(PS4GLFrameOwner *f) {
  if(!f->resources_detached)return 0;
  if(!f->context || !f->context->detached_recordings || (!f->allow_overlap && f->context->detached_recordings!=1) || !ps4glMoveRecordingResources(&f->context->recording,&f->resources)) {
    f->failed=1;return -1;
  }
  --f->context->detached_recordings;f->resources_detached=0;return 0;
}
#define FRAME_TRY(call) do { if(frame_result(f,(call))) return -1; } while(0)
static void frame_barrier(PS4GLFrameOwner *f, int end, int resume) {
  VkImageMemoryBarrier b={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
    .srcAccessMask=(end || resume) ? VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT : 0,
    .dstAccessMask=end ? 0 : VK_ACCESS_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
    .oldLayout=end ? VK_IMAGE_LAYOUT_GENERAL : resume ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_UNDEFINED,
    .newLayout=end ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_GENERAL,
    .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
    .image=f->images[f->image],.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
  vkCmdPipelineBarrier(f->command,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,NULL,0,NULL,1,&b);
}
int ps4glFrameInit(PS4GLFrameOwner *f, VkDevice device, VkQueue queue, VkSwapchainKHR swap,
                   VkRenderPass pass,const VkImage images[2],const VkFramebuffer targets[2],int w,int h) {
  if(!f || f->device || !device || !queue || !swap || !pass || !images || !targets || !images[0] || !images[1] ||
     !targets[0] || !targets[1] || w<=0 || h<=0) return -1;
  *f=(PS4GLFrameOwner){.device=device,.queue=queue,.swap=swap,.pass=pass,.width=w,.height=h};
  memcpy(f->images,images,sizeof(f->images)); memcpy(f->targets,targets,sizeof(f->targets));
  VkCommandPoolCreateInfo pool={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,.queueFamilyIndex=0};
  VkCommandBufferAllocateInfo alloc={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
  VkFenceCreateInfo fence={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  if(frame_result(f,vkCreateCommandPool(device,&pool,NULL,&f->pool))) goto fail;
  alloc.commandPool=f->pool;
  if(frame_result(f,vkAllocateCommandBuffers(device,&alloc,&f->command)) ||
     frame_result(f,vkCreateFence(device,&fence,NULL,&f->fence))) goto fail;
  return 0;
fail:
  if(f->pool) vkDestroyCommandPool(device,f->pool,NULL);
  f->pool=VK_NULL_HANDLE; f->command=VK_NULL_HANDLE; return -1;
}
int ps4glFrameBegin(void *data) {
  PS4GLFrameOwner *f=data; PS4GLContext *c=ps4glCurrentContext();
  if(!f || f->failed || !f->command || !c || c->command || c->program_device!=f->device || c->program_pass!=f->pass) return -1;
  if(f->state && f->context!=c)return -1;
  if(f->resource_context && f->resource_context!=c)return -1;
  if(c->active_query && f->allow_overlap)return -1;
  if(c->detached_recordings && !f->allow_overlap && (!f->resources_detached || f->context!=c))return -1;
  if(f->state==3)FRAME_TRY(ps4glFrameWait(f,5000000000ULL));
  if(f->state!=0 && f->state!=2) return -1;
  PS4GL_PROFILE(&c->timing,PS4GL_TIME_BEGIN);
  int resume=f->state==2;
  if(resume) {
    if(f->context!=c)return -1;
    /* Completion is established before resetting or retiring resources
     * referenced by that recording, while retaining the acquired image. */
    FRAME_TRY(vkResetCommandBuffer(f->command,0));
    if(f->allow_overlap){
      ps4glRetireRecordingResources(c,&f->resources);
      if(frame_restore_resources(f))return -1;
    }else{
      if(frame_restore_resources(f))return -1;
      ps4glReleaseVertexSnapshots(c);
    }
  } else {
    FRAME_TRY(vkResetFences(f->device,1,&f->fence));
    {PS4GL_PROFILE(&c->timing,PS4GL_TIME_ACQUIRE);
     FRAME_TRY(vkAcquireNextImageKHR(f->device,f->swap,1000000000ULL,VK_NULL_HANDLE,f->fence,&f->image));}
    {PS4GL_PROFILE(&c->timing,PS4GL_TIME_ACQUIRE_WAIT);
     FRAME_TRY(vkWaitForFences(f->device,1,&f->fence,VK_TRUE,1000000000ULL));}
  }
  if(f->image>=2) { f->failed=1; return -1; }
  if(!resume && f->allow_overlap && f->resources.upload_page_count && !ps4glMoveRecordingResources(&c->recording,&f->resources)){f->failed=1;return -1;}
  f->resource_context=c;
  VkCommandBufferBeginInfo begin={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  FRAME_TRY(vkBeginCommandBuffer(f->command,&begin));
  f->context=c; f->state=1; frame_barrier(f,0,resume);
  if(f->depth_images[f->image]) {
    VkImageMemoryBarrier depth={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
      .oldLayout=resume ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED,.newLayout=VK_IMAGE_LAYOUT_GENERAL,
      .srcAccessMask=resume ? VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT : 0,
      .dstAccessMask=VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
      .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
      .image=f->depth_images[f->image],.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT,0,1,0,1}};
    vkCmdPipelineBarrier(f->command,resume ? VK_PIPELINE_STAGE_ALL_COMMANDS_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,NULL,0,NULL,1,&depth);
  }
  ps4glBeginFrame(f->command,f->pass,f->targets[f->image],f->width,f->height);
  c->default_image=f->images[f->image];
  if(c->command!=f->command || !c->managed_frame) { f->failed=1; return -1; }
  return 0;
}
static void end_managed(PS4GLFrameOwner *f) {
  if(f->context && f->context->managed_frame && f->context->command==f->command) {
    PS4GLContext *previous=ps4glCurrentContext(); ps4glMakeCurrent(f->context);
    ps4glEndFrame(); ps4glMakeCurrent(previous);
  }
}
static int frame_enqueue(PS4GLFrameOwner *f, int replay) {
  if(!f || f->failed || !f->state || !f->context) return -1;
  if(f->state==3 || (f->state==2 && !replay))return 0;
  if(f->allow_overlap && f->context->active_query)return -1;
  if(f->submitted_serial==UINT64_MAX){f->failed=1;return -1;}
  if(f->state==1) {
    PS4GL_PROFILE(&f->context->timing,PS4GL_TIME_COMMAND_END);
    end_managed(f); frame_barrier(f,1,0);
    FRAME_TRY(vkEndCommandBuffer(f->command)); f->state=2;
  }
  if(frame_detach_resources(f))return -1;
  FRAME_TRY(cordialSwapchainPrepareRender(f->swap,f->image));
  FRAME_TRY(vkResetFences(f->device,1,&f->fence));
  VkSubmitInfo submit={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&f->command};
  {PS4GL_PROFILE(&f->context->timing,PS4GL_TIME_QUEUE_SUBMIT);
   FRAME_TRY(vkQueueSubmit(f->queue,1,&submit,f->fence));}
  ++f->submitted_serial;f->state=3;
  if(f->context->timing.enabled){
    VkResult status=vkGetFenceStatus(f->device,f->fence);
    if(status==VK_SUCCESS)++f->context->fence_ready_before_wait;
    else if(status==VK_NOT_READY)++f->context->fence_pending_before_wait;
    else ++f->context->fence_status_errors;
  }
  return 0;
}
int ps4glFrameSubmitPending(PS4GLFrameOwner *f) {
  return frame_enqueue(f,0);
}
static void frame_complete(PS4GLFrameOwner *f) {
  f->completed_serial=f->submitted_serial;f->state=2;
  if(f->context->complete_queries) {
    PS4GL_PROFILE(&f->context->timing,PS4GL_TIME_QUERY_COMPLETE);
    f->context->complete_queries(f->context,&f->resources);
  }
}
VkResult ps4glFrameWait(PS4GLFrameOwner *f,uint64_t timeout) {
  if(!f || f->failed || !f->context || (f->state!=2 && f->state!=3))return VK_ERROR_INITIALIZATION_FAILED;
  if(f->state==2)return VK_SUCCESS;
  VkResult result;
  {PS4GL_PROFILE(&f->context->timing,PS4GL_TIME_WAIT);
   result=vkWaitForFences(f->device,1,&f->fence,VK_TRUE,timeout);}
  /* Polling is not a failure and cannot retire anything. The owner keeps the
   * recording, snapshots and fence intact until actual completion. */
  f->last_result=result;
  if(result==VK_TIMEOUT)return result;
  if(frame_result(f,result))return result;
  frame_complete(f);
  return VK_SUCCESS;
}
int ps4glFrameSubmit(PS4GLFrameOwner *f) {
  PS4GL_PROFILE(f&&f->context?&f->context->timing:NULL,PS4GL_TIME_SUBMIT);
  /* Preserve the synchronous API's explicit completed-recording replay. */
  if(frame_enqueue(f,1))return -1;
  FRAME_TRY(ps4glFrameWait(f,5000000000ULL));
  return 0;
}
static int frame_discard(PS4GLFrameOwner *f) {
  PS4GL_PROFILE(f->context?&f->context->timing:NULL,PS4GL_TIME_RETIRE);
  FRAME_TRY(vkResetCommandBuffer(f->command,0));
  if(f->allow_overlap){
    if(f->state && !f->resources_detached && frame_detach_resources(f))return -1;
    if(f->resources_detached){
      ps4glRetireRecordingResources(f->context,&f->resources);
      --f->context->detached_recordings;f->resources_detached=0;
    }
  }else{
    if(frame_restore_resources(f))return -1;
    if(f->context)ps4glReleaseVertexSnapshots(f->context);
  }
  f->state=0; f->context=NULL; return 0;
}
int ps4glFramePresent(void *data) {
  PS4GLFrameOwner *f=data;
  if(!f || f->failed) return -1;
  /* Empty swaps preserve the last displayed image, without acquiring a new one. */
  if(!f->state) return 0;
  PS4GL_PROFILE(f->context?&f->context->timing:NULL,PS4GL_TIME_PRESENT);
  if(f->state==1) {
    PS4GL_PROFILE(&f->context->timing,PS4GL_TIME_PRESENT_SUBMIT);
    if(ps4glFrameSubmit(f)) return -1;
  }
  if(f->state==3)FRAME_TRY(ps4glFrameWait(f,5000000000ULL));
  if(!f->allow_overlap && frame_restore_resources(f))return -1;
  VkPresentInfoKHR present={.sType=VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,.swapchainCount=1,.pSwapchains=&f->swap,.pImageIndices=&f->image};
  {PS4GL_PROFILE(&f->context->timing,PS4GL_TIME_QUEUE_PRESENT);
   PS4GLPresentTrace trace;ps4glPresentTraceBegin(&trace,f->context);
   VkResult result=vkQueuePresentKHR(f->queue,&present);
   ps4glPresentTraceEnd();FRAME_TRY(result);}
  static double last_time; static unsigned last_uploads,last_reuses;
  if(f->frames%120==0) {
    struct timeval now;gettimeofday(&now,NULL);double t=now.tv_sec+now.tv_usec/1000000.;
    fprintf(stderr,"HPL frame %u elapsed=%.3f draws=%u bytes=%zu textures=%zu uploads=%u reuses=%u\n",(unsigned)f->frames,last_time?t-last_time:0,f->context->recording.snapshot_count,f->context->recording.snapshot_bytes,f->context->texture_bytes,f->context->texture_snapshot_uploads-last_uploads,f->context->texture_snapshot_reuses-last_reuses);
    last_time=t;last_uploads=f->context->texture_snapshot_uploads;last_reuses=f->context->texture_snapshot_reuses;
  }
  if(frame_discard(f)) return -1;
  ++f->frames; return 0;
}
int ps4glFrameQuiesce(void *data) {
  PS4GLFrameOwner *f=data;
  if(!f || !f->device || !f->command) return -1;
  FRAME_TRY(vkDeviceWaitIdle(f->device));
  if(f->state==3)frame_complete(f);
  if(f->state==1) end_managed(f);
  /* Discarding an acquired, unpresented image prevents further acquisition on
   * this swapchain. Parent recreation is needed after aborting a live frame. */
  if(f->state) f->failed=1;
  return frame_discard(f);
}
int ps4glFrameDestroy(PS4GLFrameOwner *f) {
  if(!f || !f->device) return -1;
  if(f->command && ps4glFrameQuiesce(f)) return -1;
  if(f->resource_context && f->allow_overlap)ps4glDiscardRecordingResources(f->resource_context,&f->resources);
  if(f->fence) vkDestroyFence(f->device,f->fence,NULL);
  if(f->pool) vkDestroyCommandPool(f->device,f->pool,NULL);
  memset(f,0,sizeof(*f)); return 0;
}
