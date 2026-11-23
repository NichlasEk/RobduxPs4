/* Generated command/GNM code: non-HTILE depth+stencil clear and CB/DB/TC flush. */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vk_ps4_internal.h"
#include <pm4/sid.h>
#include <pm4/amdgfxregs.h>

void *vk_ps4_alloc(const VkAllocationCallbacks *a, size_t n, size_t align) { (void)a; (void)align; return calloc(1, n); }
void *vk_ps4_alloc_zero(const VkAllocationCallbacks *a, size_t n, size_t align) { (void)a; (void)align; return calloc(1, n); }
void vk_ps4_free(const VkAllocationCallbacks *a, void *p) { (void)a; free(p); }
void vk_ps4_log(const char *f, ...) { (void)f; }
void vk_ps4_log_raw(const char *s) { (void)s; }
bool vk_ps4_operation_diagnostic(void) { return false; }
void sceGnmWriteMsg(GnmMessageSeverity s, const char *m) { (void)s; (void)m; assert(!"unexpected GNM error message"); }
void sceGnmWriteMsgf(GnmMessageSeverity s, const char *f, ...) { (void)s; (void)f; assert(!"unexpected GNM formatted error"); }
GnmGpuMode sceGnmGpuMode(void) { return GNM_GPU_BASE; }
GnmError PS4_SYSV_ABI sceGnmDirectMemoryAllocate(GnmDirectMemory *m, uint64_t n, uint64_t a, int32_t t, int32_t p) {
    (void)a; (void)t; (void)p;
    m->mapped = calloc(1, n ? n : 4);
    m->size = n;
    m->allocated = m->mapped != NULL;
    return m->allocated ? GNM_ERROR_OK : GNM_ERROR_INTERNAL_FAILURE;
}
void PS4_SYSV_ABI sceGnmDirectMemoryRelease(GnmDirectMemory *m) { free(m->mapped); memset(m, 0, sizeof(*m)); }
void *sceGnmDrtGetZReadAddress(const GnmDepthRenderTarget *d) { return (void *)(uintptr_t)(d->zreadbase256b << 8); }
void *sceGnmDrtGetStencilReadAddress(const GnmDepthRenderTarget *d) { return (void *)(uintptr_t)(d->stencilreadbase256b << 8); }
uint32_t PS4_SYSV_ABI sceGnmDrawInitDefaultHardwareState350(uint32_t *cmd, uint32_t n) { (void)n; cmd[0] = PKT3(PKT3_NOP, 0, 0); cmd[1] = 0; return 2; }
int32_t sceGnmDriverSetVsShader(uint32_t *cmd, uint32_t n, const void *r, uint32_t m) { (void)r; (void)m; assert(n >= 29); cmd[0] = PKT3(PKT3_NOP, 27, 0); memset(cmd + 1, 0, 28 * 4); return 0; }
int32_t sceGnmDriverSetPsShader350(uint32_t *cmd, uint32_t n, const void *r) { (void)r; assert(n >= 40); cmd[0] = PKT3(PKT3_NOP, 38, 0); memset(cmd + 1, 0, 39 * 4); return 0; }
int32_t sceGnmDriverDrawIndexAuto(uint32_t *cmd, uint32_t n, uint32_t count, SceGnmDrawFlags f) {
    (void)f; assert(n >= 7);
    cmd[0] = PKT3(PKT3_DRAW_INDEX_AUTO, 1, 0); cmd[1] = count; cmd[2] = 2;
    cmd[3] = PKT3(PKT3_NOP, 2, 0); cmd[4] = cmd[5] = cmd[6] = 0;
    return 0;
}
int32_t sceGnmDriverDrawIndex(uint32_t *c, uint32_t n, uint32_t ic, const void *ia, SceGnmDrawFlags f) { (void)c; (void)n; (void)ic; (void)ia; (void)f; return 0; }
int32_t sceGnmDriverDrawIndexIndirect(uint32_t *c, uint32_t n, uint32_t d, uint32_t s, uint8_t v, uint8_t i, SceGnmDrawFlags f) { (void)c; (void)n; (void)d; (void)s; (void)v; (void)i; (void)f; return 0; }
int32_t sceGnmDriverDrawIndirect(uint32_t *c, uint32_t n, uint32_t d, uint32_t s, uint8_t v, uint8_t i, SceGnmDrawFlags f) { (void)c; (void)n; (void)d; (void)s; (void)v; (void)i; (void)f; return 0; }
int32_t sceGnmDriverDrawIndexIndirectMulti(uint32_t *c, uint32_t n, uint32_t d, uint32_t m, uint32_t s, uint8_t v, uint8_t i, SceGnmDrawFlags f) { (void)c; (void)n; (void)d; (void)m; (void)s; (void)v; (void)i; (void)f; return 0; }
int32_t sceGnmDriverDrawIndirectMulti(uint32_t *c, uint32_t n, uint32_t d, uint32_t m, uint32_t s, uint8_t v, uint8_t i, SceGnmDrawFlags f) { (void)c; (void)n; (void)d; (void)m; (void)s; (void)v; (void)i; (void)f; return 0; }
int32_t sceGnmDriverDrawIndexIndirectCountMulti(uint32_t *c, uint32_t n, uint32_t d, uint32_t m, uint64_t ca, uint32_t s, uint8_t v, uint8_t i, SceGnmDrawFlags f) { (void)c; (void)n; (void)d; (void)m; (void)ca; (void)s; (void)v; (void)i; (void)f; return 0; }
int32_t PS4_SYSV_ABI sceGnmDrawIndexOffset(uint32_t *c, uint32_t n, uint32_t o, uint32_t ic, uint32_t f) { (void)c; (void)n; (void)o; (void)ic; (void)f; return 0; }
int32_t sceGnmDriverSetEmbeddedPsShader(uint32_t *c, uint32_t n, int32_t s) { (void)c; (void)n; (void)s; assert(!"embedded PS must not be used for non-HTILE depth clear"); return -1; }
int32_t sceGnmDriverSetEmbeddedVsShader(uint32_t *c, uint32_t n, int32_t s, uint32_t m) { (void)c; (void)n; (void)s; (void)m; assert(!"embedded VS must not be used for non-HTILE depth clear"); return -1; }
int32_t sceGnmDriverInsertWaitFlipDone(uint32_t *c, uint32_t n, int32_t h, uint32_t b) { (void)c; (void)n; (void)h; (void)b; return 0; }
GnmDataFormat vk_ps4_vk_format_to_gnm_buffer(VkFormat f) { (void)f; GnmDataFormat d = {0}; return d; }
uint32_t sceGnmDfGetBitsPerElement(const GnmDataFormat df) { (void)df; return 32; }
GnmError sceGnmRtCalcByteSize(uint64_t *s, uint32_t *a, const GnmRenderTarget *r) { (void)r; *s = 64; *a = 64; return GNM_ERROR_OK; }
GnmError sceGnmTexCalcByteSize(uint64_t *s, uint32_t *a, const GnmTexture *t) { (void)t; *s = 64; *a = 64; return GNM_ERROR_OK; }
bool vk_ps4_emit_resource_table(VkPs4CommandBuffer *cmd) { (void)cmd; return true; }
GnmPrimitiveType vk_topology_to_gnm(VkPrimitiveTopology t) { return t == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST ? GNM_PT_TRILIST : GNM_PT_TRISTRIP; }

VKAPI_ATTR VkResult VKAPI_CALL vk_ps4_CreateShaderModule(VkDevice d, const VkShaderModuleCreateInfo *ci, const VkAllocationCallbacks *a, VkShaderModule *out) {
    (void)d; (void)a;
    VkPs4ShaderModule *m = calloc(1, sizeof(*m));
    m->binary_size = ci->codeSize;
    *out = (VkShaderModule)m;
    return VK_SUCCESS;
}
VKAPI_ATTR void VKAPI_CALL vk_ps4_DestroyShaderModule(VkDevice d, VkShaderModule m, const VkAllocationCallbacks *a) { (void)d; (void)a; free((void *)m); }
VKAPI_ATTR VkResult VKAPI_CALL vk_ps4_CreatePipelineLayout(VkDevice d, const VkPipelineLayoutCreateInfo *ci, const VkAllocationCallbacks *a, VkPipelineLayout *out) {
    (void)d; (void)ci; (void)a;
    *out = (VkPipelineLayout)calloc(1, sizeof(VkPs4PipelineLayout));
    return VK_SUCCESS;
}
VKAPI_ATTR void VKAPI_CALL vk_ps4_DestroyPipelineLayout(VkDevice d, VkPipelineLayout l, const VkAllocationCallbacks *a) { (void)d; (void)a; free((void *)l); }
VKAPI_ATTR VkResult VKAPI_CALL vk_ps4_CreateGraphicsPipelines(VkDevice d, VkPipelineCache c, uint32_t n, const VkGraphicsPipelineCreateInfo *ci, const VkAllocationCallbacks *a, VkPipeline *out) {
    (void)c; (void)a; assert(n == 1);
    VkPs4Pipeline *p = calloc(1, sizeof(*p));
    p->device = (VkPs4Device *)d;
    p->bind_point = VK_PIPELINE_BIND_POINT_GRAPHICS;
    p->input_assembly_state = *ci->pInputAssemblyState;
    p->rasterization_state = *ci->pRasterizationState;
    p->has_ps = true;
    p->dynamic_viewport = true;
    p->dynamic_scissor = true;
    p->has_blend_state = true;
    p->blend_control_count = 1;
    p->color_write_mask = ci->pColorBlendState->pAttachments[0].colorWriteMask & 0xFu;
    p->has_depth_stencil_state = ci->pDepthStencilState != NULL;
    if (ci->pDepthStencilState) {
        const VkPipelineDepthStencilStateCreateInfo *ds = ci->pDepthStencilState;
        p->depth_stencil_control.depthenable = ds->depthTestEnable;
        p->depth_stencil_control.zwrite = ds->depthWriteEnable;
        p->depth_stencil_control.zfunc = (GnmDepthCompare)ds->depthCompareOp;
        p->depth_stencil_control.stencilenable = ds->stencilTestEnable;
        p->depth_stencil_control.stencilfunc = (GnmDepthCompare)ds->front.compareOp;
        if (ds->stencilTestEnable) {
            p->stencil_control = S_02842C_STENCILFAIL(V_02842C_STENCIL_REPLACE_TEST) |
                                 S_02842C_STENCILZPASS(V_02842C_STENCIL_REPLACE_TEST) |
                                 S_02842C_STENCILZFAIL(V_02842C_STENCIL_REPLACE_TEST);
            p->stencil_refmask = S_028430_STENCILTESTVAL(ds->front.reference) |
                                 S_028430_STENCILMASK(ds->front.compareMask) |
                                 S_028430_STENCILWRITEMASK(ds->front.writeMask);
        }
    }
    *out = (VkPipeline)p;
    return VK_SUCCESS;
}
VKAPI_ATTR void VKAPI_CALL vk_ps4_DestroyPipeline(VkDevice d, VkPipeline p, const VkAllocationCallbacks *a) { (void)d; (void)a; free((void *)p); }

static float u2f(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }

typedef struct DecodedState {
    uint32_t regs[0x4000];
    uint32_t draw_cull_mode;
    uint32_t draw_db_render_ctrl;
    uint32_t draw_db_depth_ctrl;
    uint32_t draw_stencil_ctrl;
    uint32_t draw_stencil_refmask;
    uint32_t draw_cb_target_mask;
    float draw_vp_yscale;
    float draw_vp_zscale;
    float draw_vp_zoffset;
    float draw_vp_dmin;
    float draw_vp_dmax;
    uint32_t draw_count;
    uint32_t acquire_coher;
    uint32_t eop_count;
} DecodedState;

static void decode_pm4(const uint32_t *stream, uint32_t words, DecodedState *st) {
    memset(st, 0, sizeof(*st));
    uint32_t pos = 0;
    while (pos < words) {
        uint32_t hdr = stream[pos];
        uint32_t type = hdr >> 30;
        assert(type == 3);
        uint32_t count = ((hdr >> 16) & 0x3fff) + 1;
        uint32_t op = (hdr >> 8) & 0xff;
        if (op == PKT3_SET_CONTEXT_REG) {
            uint32_t reg_idx = stream[pos + 1];
            for (uint32_t i = 0; i < count - 1; ++i)
                if (reg_idx + i < 0x4000) st->regs[reg_idx + i] = stream[pos + 2 + i];
        } else if (op == PKT3_DRAW_INDEX_AUTO) {
            st->draw_count++;
            uint32_t su = st->regs[(R_028814_PA_SU_SC_MODE_CNTL - SI_CONTEXT_REG_OFFSET) >> 2];
            st->draw_cull_mode = su & 3u;
            st->draw_db_render_ctrl = st->regs[(R_028000_DB_RENDER_CONTROL - SI_CONTEXT_REG_OFFSET) >> 2];
            st->draw_db_depth_ctrl = st->regs[(R_028800_DB_DEPTH_CONTROL - SI_CONTEXT_REG_OFFSET) >> 2];
            st->draw_stencil_ctrl = st->regs[(R_02842C_DB_STENCIL_CONTROL - SI_CONTEXT_REG_OFFSET) >> 2];
            st->draw_stencil_refmask = st->regs[(R_028430_DB_STENCILREFMASK - SI_CONTEXT_REG_OFFSET) >> 2];
            st->draw_cb_target_mask = st->regs[(R_028238_CB_TARGET_MASK - SI_CONTEXT_REG_OFFSET) >> 2];
            st->draw_vp_dmin = u2f(st->regs[(R_0282D0_PA_SC_VPORT_ZMIN_0 - SI_CONTEXT_REG_OFFSET) >> 2]);
            st->draw_vp_dmax = u2f(st->regs[(R_0282D0_PA_SC_VPORT_ZMIN_0 + 4 - SI_CONTEXT_REG_OFFSET) >> 2]);
            st->draw_vp_yscale = u2f(st->regs[(R_028444_PA_CL_VPORT_YSCALE - SI_CONTEXT_REG_OFFSET) >> 2]);
            st->draw_vp_zscale = u2f(st->regs[(R_02844C_PA_CL_VPORT_ZSCALE - SI_CONTEXT_REG_OFFSET) >> 2]);
            st->draw_vp_zoffset = u2f(st->regs[(R_028450_PA_CL_VPORT_ZOFFSET - SI_CONTEXT_REG_OFFSET) >> 2]);
        } else if (op == PKT3_ACQUIRE_MEM) {
            st->acquire_coher = stream[pos + 1];
        } else if (op == PKT3_EVENT_WRITE_EOP) {
            uint64_t addr = (uint64_t)stream[pos + 2] | ((uint64_t)(stream[pos + 3] & 0xffffu) << 32);
            assert(addr != 0);
            st->eop_count++;
        }
        pos += count + 1;
    }
}

void vk_ps4_finish_meta_clear(VkPs4Device *dev);

int main(void) {
    VkPs4Device dev = {0};
    uint32_t pm4[4096] = {0};
    VkPs4CommandBuffer cmd = {0};
    cmd.device = &dev;
    cmd.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmd.pm4_buffer = pm4;
    cmd.pm4_buffer_size = 4096;
    cmd.gnm_cmd.beginptr = pm4;
    cmd.gnm_cmd.cmdptr = pm4;
    cmd.gnm_cmd.endptr = pm4 + 4096;

    VkPs4Image color_img = {.device = &dev, .is_render_target = true,
        .create_info = {.imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM, .extent = {1280, 720, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT}};
    VkPs4Image depth_img = {.device = &dev, .is_depth_target = true,
        .create_info = {.imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_D32_SFLOAT_S8_UINT, .extent = {1280, 720, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT}};
    depth_img.gnm_drt.zreadbase256b = 0x1000;
    depth_img.gnm_drt.zinfo.format = GNM_Z_32_FLOAT;
    depth_img.gnm_drt.stencilreadbase256b = 0x2000;
    depth_img.gnm_drt.stencilinfo.format = GNM_STENCIL_8;

    VkPs4ImageView color_view = {.device = &dev, .image = &color_img};
    VkPs4ImageView depth_view = {.device = &dev, .image = &depth_img};
    VkPs4ImageView *views[2] = {&color_view, &depth_view};
    VkAttachmentDescription atts[2] = {
        {.format = VK_FORMAT_R8G8B8A8_UNORM, .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD},
        {.format = VK_FORMAT_D32_SFLOAT_S8_UINT, .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD}};
    VkAttachmentReference cref = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference dref = {1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass = {.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS, .colorAttachmentCount = 1, .pColorAttachments = &cref, .pDepthStencilAttachment = &dref};
    VkPs4RenderPass rp = {.attachment_count = 2, .attachments = atts, .subpass_count = 1, .subpasses = &subpass};
    VkPs4Framebuffer fb = {.render_pass = &rp, .attachment_count = 2, .attachments = views, .width = 1280, .height = 720, .layers = 1};

    VkRenderPassBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = (VkRenderPass)&rp, .framebuffer = (VkFramebuffer)&fb, .renderArea = {{0, 0}, {1280, 720}}};
    vk_ps4_CmdBeginRenderPass((VkCommandBuffer)&cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);

    /* Simulate Roblox Reverse-Z offscreen pipeline: back-face culling + negative Y viewport. */
    VkPs4Pipeline app_pipe = {.device = &dev, .bind_point = VK_PIPELINE_BIND_POINT_GRAPHICS,
        .input_assembly_state = {.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST},
        .rasterization_state = {.cullMode = VK_CULL_MODE_BACK_BIT, .frontFace = VK_FRONT_FACE_CLOCKWISE},
        .dynamic_viewport = true, .dynamic_scissor = true, .has_ps = true,
        .has_blend_state = true, .blend_control_count = 1, .color_write_mask = 0xFu,
        .has_depth_stencil_state = true,
        .depth_stencil_control = {.depthenable = 1, .zwrite = 1, .zfunc = (GnmDepthCompare)VK_COMPARE_OP_GREATER_OR_EQUAL}};
    vk_ps4_CmdBindPipeline((VkCommandBuffer)&cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, (VkPipeline)&app_pipe);
    VkViewport neg_vp = {0.f, 720.f, 1280.f, -720.f, 0.f, 1.f};
    VkRect2D app_sc = {{0, 0}, {1280, 720}};
    vk_ps4_CmdSetViewport((VkCommandBuffer)&cmd, 0, 1, &neg_vp);
    vk_ps4_CmdSetScissor((VkCommandBuffer)&cmd, 0, 1, &app_sc);

    uint32_t before_clear = (uint32_t)(cmd.gnm_cmd.cmdptr - cmd.gnm_cmd.beginptr);
    VkClearAttachment ds_clear = {
        .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT,
        .clearValue = {.depthStencil = {.depth = 0.0f, .stencil = 0x5Au}}};
    VkClearRect clear_rect = {.rect = {{0, 0}, {1280, 720}}, .baseArrayLayer = 0, .layerCount = 1};
    vk_ps4_CmdClearAttachments((VkCommandBuffer)&cmd, 1, &ds_clear, 1, &clear_rect);
    assert(cmd.resource_error == VK_SUCCESS);

    vk_ps4_CmdEndRenderPass((VkCommandBuffer)&cmd);
    assert(cmd.resource_error == VK_SUCCESS);

    /* Host texture upload barrier must only invalidate TCL1 without EOP wait or TC L2 flush. */
    uint32_t before_host = (uint32_t)(cmd.gnm_cmd.cmdptr - cmd.gnm_cmd.beginptr);
    VkImageMemoryBarrier host_bar = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_HOST_WRITE_BIT, .dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_PREINITIALIZED, .newLayout = VK_IMAGE_LAYOUT_GENERAL,
        .image = (VkImage)&color_img, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    vk_ps4_CmdPipelineBarrier((VkCommandBuffer)&cmd, VK_PIPELINE_STAGE_HOST_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, NULL, 0, NULL, 1, &host_bar);

    /* Pure CB/DB attachment-to-attachment memory barrier must elide EOP wait. */
    uint32_t before_att_only = (uint32_t)(cmd.gnm_cmd.cmdptr - cmd.gnm_cmd.beginptr);
    VkMemoryBarrier att_mem = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                         VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
    vk_ps4_CmdPipelineBarrier((VkCommandBuffer)&cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
        VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &att_mem, 0, NULL, 0, NULL);
    assert((uint32_t)(cmd.gnm_cmd.cmdptr - cmd.gnm_cmd.beginptr) == before_att_only);

    /* Offscreen RT -> shader sampling barrier must emit full EOP + CB/DB/TCL1/TC acquire. */
    uint32_t before_rt_bar = (uint32_t)(cmd.gnm_cmd.cmdptr - cmd.gnm_cmd.beginptr);
    VkImageMemoryBarrier rt_bar = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, .newLayout = VK_IMAGE_LAYOUT_GENERAL,
        .image = (VkImage)&color_img, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    vk_ps4_CmdPipelineBarrier((VkCommandBuffer)&cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
        VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &rt_bar);
    assert(cmd.resource_error == VK_SUCCESS);

    DecodedState st;
    decode_pm4(pm4 + before_clear, before_host - before_clear, &st);
    assert(st.draw_count == 1);
    assert(st.eop_count == 0);
    assert(st.draw_cull_mode == 0);
    assert(st.draw_db_render_ctrl == 0);
    assert(st.draw_cb_target_mask == 0);
    assert(fabsf(st.draw_vp_yscale - 360.f) < 1e-4f);
    assert(fabsf(st.draw_vp_zscale - 0.f) < 1e-4f);
    assert(fabsf(st.draw_vp_zoffset - 0.f) < 1e-4f);
    assert(fabsf(st.draw_vp_dmin - 0.f) < 1e-4f);
    assert(fabsf(st.draw_vp_dmax - 0.f) < 1e-4f);
    assert((st.draw_stencil_refmask & 0xFFu) == 0x5Au);
    assert(((st.draw_stencil_refmask >> 16) & 0xFFu) == 0xFFu);

    /* Verify saved offscreen pipeline cull mode and negative viewport were restored after clear. */
    uint32_t final_su = st.regs[(R_028814_PA_SU_SC_MODE_CNTL - SI_CONTEXT_REG_OFFSET) >> 2];
    float final_yscale = u2f(st.regs[(R_028444_PA_CL_VPORT_YSCALE - SI_CONTEXT_REG_OFFSET) >> 2]);
    assert((final_su & 3u) == 2u);
    assert(fabsf(final_yscale - (-360.f)) < 1e-4f);

    DecodedState host_st;
    decode_pm4(pm4 + before_host, before_att_only - before_host, &host_st);
    assert(host_st.eop_count == 0);
    assert(host_st.acquire_coher == (S_0301F0_TCL1_ACTION_ENA(1) |
        S_0301F0_TCL1_VOL_ACTION_ENA(1) | S_0301F0_TC_VOL_ACTION_ENA(1) | S_0301F0_TC_WB_ACTION_ENA(1)));

    DecodedState rt_st;
    decode_pm4(pm4 + before_rt_bar, (uint32_t)(cmd.gnm_cmd.cmdptr - (pm4 + before_rt_bar)), &rt_st);
    assert(rt_st.eop_count == 1);
    uint32_t expected_coher = 0x00007fc0u |
        S_0301F0_CB_ACTION_ENA(1) | S_0301F0_DB_ACTION_ENA(1) |
        S_0301F0_TCL1_ACTION_ENA(1) | S_0301F0_TC_ACTION_ENA(1) |
        S_0301F0_TCL1_VOL_ACTION_ENA(1) | S_0301F0_TC_VOL_ACTION_ENA(1) |
        S_0301F0_TC_WB_ACTION_ENA(1);
    assert(rt_st.acquire_coher == expected_coher);

    if (cmd.barrier_label.allocated) sceGnmDirectMemoryRelease(&cmd.barrier_label);
    vk_ps4_finish_meta_clear(&dev);
    puts("PASS depth clear + barrier packets: CULL_NONE positive-Y non-HTILE clear, state restore, and full CB/DB/TC acquire");
    return 0;
}
