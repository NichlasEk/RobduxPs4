/* Private extension of the pinned donor allocation. Existing members retain
 * their offsets; only this replacement translation unit allocates swapchains. */
#ifndef CORDIAL_SWAPCHAIN_OWNERSHIP_H
#define CORDIAL_SWAPCHAIN_OWNERSHIP_H
#ifdef __ORBIS__
#include <orbis/libkernel.h>
#else
#include <time.h>
#endif
typedef struct CordialSwapchain {
    VkPs4Swapchain base;
    bool lost;
} CordialSwapchain;

static uint64_t cordial_swapchain_now_ns(void) {
#ifdef __ORBIS__
    return sceKernelGetProcessTime() * 1000ULL;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
#endif
}
static void cordial_swapchain_sleep(uint64_t ns) {
    uint32_t us = (uint32_t)((ns + 999) / 1000);
    if (!us) us = 1;
#ifdef __ORBIS__
    sceKernelUsleep(us);
#else
    struct timespec ts = {.tv_sec=0, .tv_nsec=(long)us * 1000};
    nanosleep(&ts, NULL);
#endif
}
static VkResult cordial_acquire_image(VkDevice device, VkSwapchainKHR swapchain,
    uint64_t timeout, VkSemaphore semaphore, VkFence fence, uint32_t *index) {
    if (!device || !swapchain || !index || (!semaphore && !fence))
        return VK_ERROR_INITIALIZATION_FAILED;
    VkPs4Swapchain *sc = (VkPs4Swapchain *)swapchain;
    if (sc->device != (VkPs4Device *)device)
        return VK_ERROR_INITIALIZATION_FAILED;
    if (((CordialSwapchain *)sc)->lost || !sc->image_count ||
        sc->image_count > GNM_VIDEO_OUT_MAX_BUFFERS)
        return VK_ERROR_SURFACE_LOST_KHR;
    uint64_t start = timeout ? cordial_swapchain_now_ns() : 0;
    for (;;) {
        for (uint32_t attempt=0; attempt<sc->image_count; ++attempt) {
            uint32_t next = (sc->current_image + attempt) % sc->image_count;
            if (sc->image_in_flight[next]) continue;
            sc->image_in_flight[next] = true;
            /* An acquisition signal grants ownership; it cannot release it.
             * Do not retain the caller's fence after signalling acquisition. */
            sc->image_fences[next] = VK_NULL_HANDLE;
            sc->current_image = (next + 1) % sc->image_count;
            *index = next;
            if (semaphore) ((VkPs4Semaphore *)semaphore)->signaled = true;
            if (fence) ((VkPs4Fence *)fence)->signaled = true;
            return VK_SUCCESS;
        }
        if (!timeout) return VK_NOT_READY;
        uint64_t sleep_ns = 1000000;
        if (timeout != UINT64_MAX) {
            uint64_t elapsed = cordial_swapchain_now_ns() - start;
            if (elapsed >= timeout) return VK_TIMEOUT;
            if (sleep_ns > timeout - elapsed) sleep_ns = timeout - elapsed;
        }
        /* The current backend presents synchronously. No GPU fence or idle
         * operation is evidence that an unpresented image was returned. */
        cordial_swapchain_sleep(sleep_ns);
    }
}
static VkResult cordial_present_images(VkQueue queue, const VkPresentInfoKHR *info) {
    if (!queue || !info || !info->pSwapchains || !info->pImageIndices ||
        (info->waitSemaphoreCount && !info->pWaitSemaphores))
        return VK_ERROR_INITIALIZATION_FAILED;
    VkPs4Queue *q = (VkPs4Queue *)queue;
    VkResult result = VK_SUCCESS;
    /* Preflight before consuming signals or making a partially valid request
     * visible. A rejected request leaves all acquired images owned. */
    for (uint32_t i=0; i<info->swapchainCount; ++i) {
        VkPs4Swapchain *sc = (VkPs4Swapchain *)info->pSwapchains[i];
        if (!sc || sc->device != q->device) result = VK_ERROR_INITIALIZATION_FAILED;
        else if (((CordialSwapchain *)sc)->lost) result = VK_ERROR_SURFACE_LOST_KHR;
        else if (info->pImageIndices[i] >= sc->image_count ||
                 !sc->image_in_flight[info->pImageIndices[i]])
            result = VK_ERROR_INITIALIZATION_FAILED;
        if (result != VK_SUCCESS) break;
    }
    for (uint32_t i=0; result==VK_SUCCESS && i<info->waitSemaphoreCount; ++i) {
        VkPs4Semaphore *sem = (VkPs4Semaphore *)info->pWaitSemaphores[i];
        if (!sem || sem->is_timeline) result = VK_ERROR_INITIALIZATION_FAILED;
    }
    if (result != VK_SUCCESS) {
        if (info->pResults)
            for (uint32_t i=0; i<info->swapchainCount; ++i) info->pResults[i] = result;
        return result;
    }
    /* QueueSubmit returns before GPU signal writes complete. This backend is
     * still synchronous: establish readiness before submitting the CPU flip. */
    for (uint32_t i=0; i<info->waitSemaphoreCount; ++i) {
        VkPs4Semaphore *sem = (VkPs4Semaphore *)info->pWaitSemaphores[i];
        while (!sem->signaled && (!sem->label || *sem->label != sem->signal_value))
            cordial_swapchain_sleep(1000000);
        sem->signaled = false;
    }
    for (uint32_t i=0; i<info->swapchainCount; ++i) {
        VkPs4Swapchain *sc = (VkPs4Swapchain *)info->pSwapchains[i];
        uint32_t index = info->pImageIndices[i];
        vk_ps4_log("QueuePresent: flip img=%u frame=%lld", index, (long long)sc->video_out.frame);
        GnmError flip = sceGnmVideoOutSubmitFlipAndWait(&sc->video_out, index,
            (int64_t)sc->video_out.frame, GNM_VIDEO_OUT_FLIP_VSYNC);
        VkResult one = VK_SUCCESS;
        if (flip != GNM_ERROR_OK) {
            /* Submit or completion may have failed. Ownership is unknown;
             * keep the image held and prevent later acquisitions/presents. */
            ((CordialSwapchain *)sc)->lost = true;
            one = VK_ERROR_SURFACE_LOST_KHR;
            result = one;
        } else {
            /* The helper advances frame once and retains native safe-render
             * waits. Flip completion does not itself prove scanout has ended. */
            sc->image_in_flight[index] = false;
            sc->image_fences[index] = VK_NULL_HANDLE;
        }
        if (info->pResults) info->pResults[i] = one;
    }
    return result;
}
#endif
