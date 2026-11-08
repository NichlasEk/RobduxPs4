#ifndef PS4GL_FRAME_H
#define PS4GL_FRAME_H
#include "ps4gl.h"
/* Borrowed device/swapchain/attachments; owned command pool, buffer, fence
 * and detached recording resources after submit.
 * Zero-initialize before Init; destroy before reinitializing.
 * One thread and one queue. LOAD/STORE RGBA8 GENERAL default render pass required.
 * Overlap requires pinned per-recording resources and ordered bridge scheduling.
 * Parent objects must outlive this owner. A failed Vulkan operation poisons it:
 * quiesce/destroy it and recreate the parent swapchain before resuming. */
typedef struct PS4GLFrameOwner {
  VkDevice device; VkQueue queue; VkSwapchainKHR swap;
  VkRenderPass pass; VkImage images[2],depth_images[2]; VkFramebuffer targets[2];
  VkCommandPool pool; VkCommandBuffer command; VkFence fence;
  PS4GLContext *context;
  PS4GLRecordingResources resources;
  unsigned resources_detached;
  unsigned allow_overlap; /* Internal experiment; scheduler must own queue/image ordering. */
  PS4GLContext *resource_context; /* Retained pages outlive an individual frame. */
  uint32_t image; int width,height;
  unsigned state,failed,frames; /* 0 idle, 1 recording, 2 completed submission, 3 pending submission */
  uint64_t submitted_serial,completed_serial;
  VkResult last_result;
} PS4GLFrameOwner;
int ps4glFrameInit(PS4GLFrameOwner *, VkDevice, VkQueue, VkSwapchainKHR, VkRenderPass,
                   const VkImage[2], const VkFramebuffer[2], int, int);
int ps4glFrameBegin(void *); /* Acquire when idle; wait if pending, then resume the same image. */
int ps4glFrameSubmit(PS4GLFrameOwner *); /* May replay the completed recording before present. */
/* Internal owner submission. Its detached GPU resources cannot be mutated or
 * reused before completion. This does not create a GL sync token.
 * Repeated pending submits are idempotent; completed recordings are not replayed. */
int ps4glFrameSubmitPending(PS4GLFrameOwner *);
VkResult ps4glFrameWait(PS4GLFrameOwner *, uint64_t timeout); /* VK_TIMEOUT preserves pending ownership. */
int ps4glFramePresent(void *);
int ps4glFrameQuiesce(void *); /* Wait, discard recording, release snapshots; no presentation. */
int ps4glFrameDestroy(PS4GLFrameOwner *); /* Failure retains resources for retry. */
#endif
