#ifndef CORDIAL_FLIP_DEFER_H
#define CORDIAL_FLIP_DEFER_H
#include <vulkan/vulkan.h>
#ifdef __cplusplus
extern "C" {
#endif
VkResult cordialSwapchainDeferredFlip(VkSwapchainKHR,unsigned);
int cordialSwapchainDeferredFlipState(VkSwapchainKHR);
VkResult cordialSwapchainDrainFlip(VkSwapchainKHR);
VkResult cordialSwapchainPrepareRender(VkSwapchainKHR,uint32_t);
#ifdef __cplusplus
}
#endif
#endif
