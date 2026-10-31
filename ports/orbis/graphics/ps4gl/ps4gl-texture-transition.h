#ifndef PS4GL_TEXTURE_TRANSITION_H
#define PS4GL_TEXTURE_TRANSITION_H
#include "ps4gl.h"
/* Context-owner thread only. Every submission waits before returning; retained
 * recording storage never owns a texture or outlives the native device. */
static inline void ps4glReleaseTextureUploader(PS4GLContext *ctx) {
  if(ctx->texture_upload_fence)vkDestroyFence(ctx->program_device,ctx->texture_upload_fence,NULL);
  if(ctx->texture_upload_pool)vkDestroyCommandPool(ctx->program_device,ctx->texture_upload_pool,NULL);
  ctx->texture_upload_fence=VK_NULL_HANDLE;
  ctx->texture_upload_command=VK_NULL_HANDLE;
  ctx->texture_upload_pool=VK_NULL_HANDLE;
}
static inline int ps4glTransitionTexture(PS4GLContext *ctx,VkImage image,unsigned levels) {
  VkDevice device=ctx->program_device;
  if(!ctx->texture_upload_pool){
    VkCommandPoolCreateInfo pc={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,.queueFamilyIndex=0};
    if(vkCreateCommandPool(device,&pc,NULL,&ctx->texture_upload_pool)!=VK_SUCCESS)goto fail;
    VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool=ctx->texture_upload_pool,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    if(vkAllocateCommandBuffers(device,&ca,&ctx->texture_upload_command)!=VK_SUCCESS)goto fail;
    VkFenceCreateInfo fc={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    if(vkCreateFence(device,&fc,NULL,&ctx->texture_upload_fence)!=VK_SUCCESS)goto fail;
  }else if(vkResetCommandBuffer(ctx->texture_upload_command,0)!=VK_SUCCESS)goto fail;
  if(vkResetFences(device,1,&ctx->texture_upload_fence)!=VK_SUCCESS)goto fail;
  VkCommandBuffer command=ctx->texture_upload_command;
  VkCommandBufferBeginInfo begin={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
  if(vkBeginCommandBuffer(command,&begin)!=VK_SUCCESS)goto fail;
  VkImageMemoryBarrier barrier={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_HOST_WRITE_BIT,
    .dstAccessMask=VK_ACCESS_SHADER_READ_BIT,.oldLayout=VK_IMAGE_LAYOUT_PREINITIALIZED,.newLayout=VK_IMAGE_LAYOUT_GENERAL,
    .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
    .image=image,.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,levels,0,1}};
  vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,NULL,0,NULL,1,&barrier);
  if(vkEndCommandBuffer(command)!=VK_SUCCESS)goto fail;
  VkQueue queue;vkGetDeviceQueue(device,0,0,&queue);
  VkSubmitInfo submit={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&command};
  if(vkQueueSubmit(queue,1,&submit,ctx->texture_upload_fence)!=VK_SUCCESS)goto fail;
  VkResult waited;
  {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_TEXTURE_WAIT);
   waited=vkWaitForFences(device,1,&ctx->texture_upload_fence,VK_TRUE,UINT64_MAX);}
  if(waited==VK_SUCCESS){
    if(ctx->texture_upload_transient)ps4glReleaseTextureUploader(ctx);
    return 1;
  }
  /* Preserve the existing device-error retirement rule. Never recycle pending
   * storage merely because a finite timeout expired. */
  vkDeviceWaitIdle(device);
fail:
  ps4glReleaseTextureUploader(ctx);return 0;
}
#endif
