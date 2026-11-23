#!/usr/bin/env python3
"""Adapt bounded vertex input and swapchain readback without changing the donor."""
import sys
import hashlib
import json
from pathlib import Path
source, output = map(Path, sys.argv[1:])
manifest = json.loads(Path(__file__).with_name("vertex-driver-origin.json").read_text())
expected = manifest["donor_sources"].get(source.name)
if not expected or hashlib.sha256(source.read_bytes()).hexdigest() != expected:
    raise SystemExit("donor source hash changed; review ABI and adaptation")
text = source.read_text()
def replace(old, new):
    global text
    if text.count(old) != 1:
        raise SystemExit('donor source changed; review: ' + old[:80])
    text = text.replace(old, new)
if source.name == 'vk_ps4_instance.c':
    # Keep per-command Vulkan breadcrumb logging strictly opt-in via
    # /app0/client-vulkan-diagnostic in gl_bridge.c instead of auto-opening
    # /data/vk_ps4_breadcrumb.log with synchronous fflush() on every instance.
    replace('''    /* Open breadcrumb log on first instance creation if not already open */
    if (!vk_ps4_log_is_open()) {
        vk_ps4_log_open(NULL);
        vk_ps4_log_raw("CreateInstance: log opened");
    }''', '''    /* Breadcrumb log is opened explicitly by client-vulkan-diagnostic only. */''')
    output.write_text(text)
    raise SystemExit(0)
if source.name == 'drawcommandbuffer.c':
    # GNM context register addresses are bytes, not register indices. The
    # donor's +rtindex rewrites BLEND0 for slots 1..3 after its >>2 packing.
    replace('R_028780_CB_BLEND0_CONTROL + rtindex, ctrlflags',
            'R_028780_CB_BLEND0_CONTROL + 4 * rtindex, ctrlflags')
    # Non-volatile GnmTexture descriptors (mtype2=1) need TCL1 invalidation;
    # invalidate TC L2 only when flushing CB/DB render-target writes in GARLIC.
    replace('''\tif (targets & 0x00004000) {
\t\tcpcoherctrl |= S_0301F0_DB_ACTION_ENA(1);
\t}

\tcmd->cmdptr[0] = PKT3(PKT3_ACQUIRE_MEM, 5, 0);
\tcmd->cmdptr[1] = cpcoherctrl | S_0301F0_TCL1_VOL_ACTION_ENA(1) |
\t\t\t S_0301F0_TC_VOL_ACTION_ENA(1) |
\t\t\t S_0301F0_TC_WB_ACTION_ENA(1);''',
            '''\tif (targets & 0x00004000) {
\t\tcpcoherctrl |= S_0301F0_DB_ACTION_ENA(1);
\t}
\tif (targets & 0x00007fc0) {
\t\tcpcoherctrl |= S_0301F0_TC_ACTION_ENA(1);
\t}

\tcmd->cmdptr[0] = PKT3(PKT3_ACQUIRE_MEM, 5, 0);
\tcmd->cmdptr[1] = cpcoherctrl | S_0301F0_TCL1_ACTION_ENA(1) |
\t\t\t S_0301F0_TCL1_VOL_ACTION_ENA(1) |
\t\t\t S_0301F0_TC_VOL_ACTION_ENA(1) |
\t\t\t S_0301F0_TC_WB_ACTION_ENA(1);''')
    output.write_text(text)
    raise SystemExit(0)
if source.name == 'vk_ps4_queue.c':
    # Labels reserve 512 bytes in the matching sync overlay. The packet is
    # immutable until that fence completes; no shared device scratch ownership.
    begin = text.index('static uint32_t vk_ps4_queue_emit_eop(')
    end = text.index('/* Emit a WAIT_REG_MEM', begin)
    helper = text[begin:end].replace('vk_ps4_queue_emit_eop(', 'cordial_fence_emit_eop(').replace(
        'VkPs4Device *dev, uint64_t gpuaddr, uint32_t signal_value',
        'VkPs4Fence *f, uint64_t gpuaddr, uint32_t signal_value').replace(
        'dev->gnm_epilogue_cmd_dwords * sizeof(uint32_t)', '256').replace(
        'dev->gnm_epilogue_cmd,', '(char *)f->label + 256,')
    text = text[:end] + helper + text[end:]
    begin = text.index('    /* Signal fence —')
    prefix, tail = text[:begin], text[begin:]
    tail = tail.replace('if (dev && dev->gnm_epilogue_cmd && f->label)', 'if (dev && f->label)', 1)
    tail = tail.replace('vk_ps4_queue_emit_eop(\n                dev, label_addr, f->signal_value',
                        'cordial_fence_emit_eop(\n                f, label_addr, f->signal_value', 1)
    tail = tail.replace('void *eop_addr = dev->gnm_epilogue_cmd;', 'void *eop_addr = (char *)f->label + 256;', 1)
    tail = tail.replace('/* EOP submit failed — fall back to CPU signaling. */\n                f->signaled = true;\n                *f->label = f->signal_value;',
                        '/* Keep ownership and an unsignaled label on failure. */\n                return VK_ERROR_DEVICE_LOST;', 1)
    text = prefix + tail
    output.write_text(text)
    raise SystemExit(0)
if source.name == 'vk_ps4_sync.c':
    replace('mem, 4, alignment,', 'mem, 512, alignment,')
    # A fresh/reset fence must not match its GPU completion label. Reserve
    # an expected value even before its first submission; queue increments it.
    replace('fence->signal_value = fence->signaled ? 1u : 0u;', 'fence->signal_value = 1u;')
    replace('*fence->label = fence->signal_value;', '*fence->label = fence->signaled ? fence->signal_value : fence->signal_value - 1u;')
    replace('*f->label = 0;', '*f->label = f->signal_value - 1u;')
    replace('    if (f->label) {\n        done = (*f->label == f->signal_value);',
            '    if (!done && f->label) {\n        done = (*f->label == f->signal_value);')
    output.write_text(text)
    raise SystemExit(0)
if source.name == 'vk_ps4_swapchain.c':
    replace('#include "vk_ps4_internal.h"', '#include "vk_ps4_internal.h"\n#include "swapchain-ownership.h"')
    replace('VkPs4Swapchain *sc = vk_ps4_alloc_zero(alloc, sizeof(*sc), 16);',
            'VkPs4Swapchain *sc = vk_ps4_alloc_zero(alloc, sizeof(CordialSwapchain), 16);')
    replace('    vk_ps4_DeviceWaitIdle(device);\n\n    if (sc->images)', '    if(cordial_drain_flip((CordialSwapchain *)sc)!=VK_SUCCESS)return;\n    vk_ps4_DeviceWaitIdle(device);\n\n    if (sc->images)')
    begin = text.index('VKAPI_ATTR VkResult VKAPI_CALL\nvk_ps4_AcquireNextImageKHR(')
    text = text[:begin] + """VKAPI_ATTR VkResult VKAPI_CALL
vk_ps4_AcquireNextImageKHR(VkDevice device, VkSwapchainKHR swapchain, uint64_t timeout,
                           VkSemaphore semaphore, VkFence fence, uint32_t *pImageIndex) {
    return cordial_acquire_image(device, swapchain, timeout, semaphore, fence, pImageIndex);
}

VKAPI_ATTR VkResult VKAPI_CALL
vk_ps4_QueuePresentKHR(VkQueue queue, const VkPresentInfoKHR *info) {
    return cordial_present_images(queue, info);
}
VkResult cordialSwapchainDrainFlip(VkSwapchainKHR swap){return cordial_drain_flip((CordialSwapchain *)swap);}
int cordialSwapchainDeferredFlipState(VkSwapchainKHR swap){
    CordialSwapchain *sc=(CordialSwapchain *)swap;
    return !sc || sc->lost?-1:(int)sc->defer_flip;
}
VkResult cordialSwapchainDeferredFlip(VkSwapchainKHR swap,unsigned enabled){
    CordialSwapchain *sc=(CordialSwapchain *)swap;
    VkResult result=cordial_drain_flip(sc);if(result!=VK_SUCCESS)return result;
    sc->defer_flip=enabled!=0;return VK_SUCCESS;
}
VkResult cordialSwapchainPrepareRender(VkSwapchainKHR swap,uint32_t image){
    CordialSwapchain *sc=(CordialSwapchain *)swap;
    if(!sc || sc->lost || image>=sc->base.image_count || !sc->base.image_in_flight[image])return VK_ERROR_SURFACE_LOST_KHR;
    return sc->flip_pending && sc->pending_index==image?cordial_drain_flip(sc):VK_SUCCESS;
}
"""
    output.write_text(text)
    raise SystemExit(0)
if source.name == 'vk_ps4_pipeline.c':
    # Keep UBO offsets in the original 256-byte bank. Textures may extend to
    # binding 31; table allocation and compiler validation must agree.
    replace('pCreateInfo->bindingCount > 16', 'pCreateInfo->bindingCount > 32')
    replace('b->binding >= 16 || b->descriptorCount != 1',
            'b->binding >= 32 || (b->descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER && b->binding >= 16) || b->descriptorCount != 1')
    replace('sceGnmDirectMemoryAllocate(&set->resource_table, 1280, 65536,',
            'sceGnmDirectMemoryAllocate(&set->resource_table, 2304, 65536,')
    replace('memset(set->resource_table.mapped, 0, 1280);',
            'memset(set->resource_table.mapped, 0, 2304);')
    replace('        if (ci->pRasterizationState)\n            pipe->rasterization_state = *ci->pRasterizationState;', """        if (ci->pRasterizationState) {
            pipe->rasterization_state = *ci->pRasterizationState;
            /* Consume the caller chain now; retain only an immutable owned value. */
            static const VkPipelineRasterizationProvokingVertexStateCreateInfoEXT last = {
                .sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_PROVOKING_VERTEX_STATE_CREATE_INFO_EXT,
                .provokingVertexMode=VK_PROVOKING_VERTEX_MODE_LAST_VERTEX_EXT};
            pipe->rasterization_state.pNext = NULL;
            for (const VkBaseInStructure *next=ci->pRasterizationState->pNext; next; next=next->pNext)
                if(next->sType==VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_PROVOKING_VERTEX_STATE_CREATE_INFO_EXT &&
                   ((const VkPipelineRasterizationProvokingVertexStateCreateInfoEXT*)next)->provokingVertexMode==VK_PROVOKING_VERTEX_MODE_LAST_VERTEX_EXT)
                    pipe->rasterization_state.pNext = &last;
        }""")
    replace('            fetch_ci.numinputusages = pipe->vs_input_usage_slot_count;', """            fetch_ci.numinputusages = pipe->vs_input_usage_slot_count;
            /* Sonic: rates are indexed by shader semantic, not buffer binding. */
            GnmFetchShaderInstancingMode rates[VK_PS4_MAX_VERTEX_BINDINGS] = {0};
            const VkPipelineVertexInputStateCreateInfo *vi = &pipe->vertex_input_state;
            for (uint32_t n = 0; n < pipe->vs_input_semantic_count; ++n) {
                for (uint32_t a = 0; a < vi->vertexAttributeDescriptionCount; ++a) {
                    const VkVertexInputAttributeDescription *attr = &vi->pVertexAttributeDescriptions[a];
                    if (attr->location != pipe->vs_input_semantics[n].semantic) continue;
                    for (uint32_t b = 0; b < vi->vertexBindingDescriptionCount; ++b)
                        if (vi->pVertexBindingDescriptions[b].binding == attr->binding &&
                            vi->pVertexBindingDescriptions[b].inputRate == VK_VERTEX_INPUT_RATE_INSTANCE)
                            rates[n] = GNM_FETCH_MODE_INSTANCEID;
                }
            }
            fetch_ci.instancedata = rates;
            fetch_ci.numinstancedata = pipe->vs_input_semantic_count;""")
    output.write_text(text)
    raise SystemExit(0)
# GLES requests last-vertex flat shading explicitly; ordinary Vulkan remains first.
needle = "vk_topology_to_gnm(pipe->input_assembly_state.topology));"
if text.count(needle) != 2:
    raise SystemExit("review primitive-state bind/restore sites")
text=text.replace(needle,needle+"""
        GnmPrimitiveSetup primitive_setup = {0};
        primitive_setup.frontmode = primitive_setup.backmode = GNM_FILL_SOLID;
        primitive_setup.cullmode = (GnmCullMode)(((pipe->rasterization_state.cullMode & VK_CULL_MODE_FRONT_BIT) ? GNM_CULL_FRONT : 0) |
            ((pipe->rasterization_state.cullMode & VK_CULL_MODE_BACK_BIT) ? GNM_CULL_BACK : 0));
        primitive_setup.frontface = pipe->rasterization_state.frontFace==VK_FRONT_FACE_CLOCKWISE ? GNM_FACE_CW : GNM_FACE_CCW;
        primitive_setup.provokemode = pipe->rasterization_state.pNext ? 1 : 0;
        sceGnmDrawCmdSetPrimitiveSetup(&cmd->gnm_cmd, &primitive_setup);
""")
# These transfer paths copy raw 32-bit words; A2B10 has the same byte width.
for obj in ('dst', 'image'):
    old = f'({obj}->create_info.format != VK_FORMAT_R8G8B8A8_UNORM && {obj}->create_info.format != VK_FORMAT_R8G8B8A8_SRGB)'
    replace(old, old[:-1] + f' && {obj}->create_info.format != VK_FORMAT_A2B10G10R10_UNORM_PACK32)')
replace('(img->create_info.format != VK_FORMAT_R8G8B8A8_UNORM &&\n             img->create_info.format != VK_FORMAT_R8G8B8A8_SRGB)',
        '(img->create_info.format != VK_FORMAT_R8G8B8A8_UNORM &&\n             img->create_info.format != VK_FORMAT_R8G8B8A8_SRGB &&\n             img->create_info.format != VK_FORMAT_A2B10G10R10_UNORM_PACK32)')
old = '\n'.join(f'        case VK_FORMAT_{name}_SFLOAT: bytes = {width}; break;' for name, width in [('R32',4),('R32G32',8),('R32G32B32',12),('R32G32B32A32',16)])
new = '\n'.join(f'        case VK_FORMAT_{name}_SINT:\n        case VK_FORMAT_{name}_UINT:\n        case VK_FORMAT_{name}_SFLOAT: bytes = {width}; break;' for name, width in [('R32',4),('R32G32',8),('R32G32B32',12),('R32G32B32A32',16)])
if text.count(old) != 1:
    raise SystemExit('donor vertex format switch changed; review adaptation')
for bits,width in [(8,1),(16,2)]:
    for components,name in [(1,f'R{bits}'),(2,f'R{bits}G{bits}'),(4,f'R{bits}G{bits}B{bits}A{bits}')]:
        new += '\n' + '\n'.join(f'        case VK_FORMAT_{name}_{kind}:' for kind in ['UNORM','SNORM','UINT','SINT','USCALED','SSCALED']) + f' bytes = {width*components}; break;'
replace(old, new)
# Only the command overlay needs scaled vertex formats; keep donor image tables.
scaled_cases=[]
for bits in (8,16):
    for shape in (f'R{bits}',f'R{bits}G{bits}',f'R{bits}G{bits}B{bits}A{bits}'):
        for kind in ('U','S'):
            scaled_cases.append(f'    case VK_FORMAT_{shape}_{kind}SCALED: base=VK_FORMAT_{shape}_UNORM; channel=GNM_IMG_NUM_FORMAT_{kind}SCALED; break;')
helper="""static GnmDataFormat cordial_vertex_format(VkFormat format) {
    VkFormat base; unsigned channel;
    switch(format) {
"""+'\n'.join(scaled_cases)+"""
    default:return vk_ps4_vk_format_to_gnm_buffer(format);
    }
    GnmDataFormat result=vk_ps4_vk_format_to_gnm_buffer(base);
    result.chantype=channel;
    return result;
}
"""
replace('static bool vk_ps4_emit_vertex_table(',helper+'static bool vk_ps4_emit_vertex_table(')
replace('vk_ps4_vk_format_to_gnm_buffer(attr->format)','cordial_vertex_format(attr->format)')
replace('binding->inputRate != VK_VERTEX_INPUT_RATE_VERTEX ||', '(binding->inputRate != VK_VERTEX_INPUT_RATE_VERTEX && binding->inputRate != VK_VERTEX_INPUT_RATE_INSTANCE) ||')
replace('(firstVertex || firstInstance || instanceCount != 1)', '(firstVertex || firstInstance)')
replace('(vertexOffset || firstInstance || instanceCount != 1)', '(vertexOffset || firstInstance)')
# Sonic's GFX7 ABI adjustment: shader InstanceID and fetch InstanceID agree.
old = '    sceGnmDrawCmdSetNumInstances(&cmd->gnm_cmd, instanceCount);'
if text.count(old) != 2:
    raise SystemExit('draw instance setup changed')
text = text.replace(old, '    sceGnmDrawCmdSetInstanceStepRate(&cmd->gnm_cmd, 1, 1);\n' + old)
# VideoOut owns swapchain storage; unlike ordinary images it has no VkDeviceMemory.
# Keep the existing bounded GPU readback, resolving only its source allocation.
start = text.index('vk_ps4_CmdCopyImageToBuffer(VkCommandBuffer')
end = text.index('/* === Render pass commands === */', start)
copy = text[start:end]
old = '''    if (!buffer || !image || !buffer->memory || !image->memory) return;
    if (!buffer->memory->gnm_mem.mapped || !image->memory->gnm_mem.mapped) return;'''
new = '''    if (!buffer || !image || !buffer->memory) return;
    if (!buffer->memory->gnm_mem.mapped) return;
    const void *source_address = image->is_swapchain_image ? image->swapchain_address :
        image->memory ? image->memory->gnm_mem.mapped : NULL;
    uint64_t source_size = image->is_swapchain_image ? image->swapchain_size :
        image->memory ? image->memory->size : 0;
    uint64_t source_offset = image->is_swapchain_image ? 0 : image->memory_offset;
    if (!source_address || !source_size) {
        cmd->resource_error = VK_ERROR_INITIALIZATION_FAILED; return;
    }'''
if copy.count(old) != 1:
    raise SystemExit('readback source guard changed; review adaptation')
copy = copy.replace(old, 'SOURCE_ALLOCATION_GUARD')
copy = copy.replace('image->memory->size', 'source_size').replace('image->memory_offset', 'source_offset').replace('image->memory->gnm_mem.mapped', 'source_address')
copy = copy.replace('SOURCE_ALLOCATION_GUARD', new)
text = text[:start] + copy + text[end:]
# Upload into a complete tiled scratch image, then publish its full backing.
# Partial DMA writes into a render-target alias otherwise leave stale image data
# in shadPS4. Preserve all pixels outside the requested regions on the GPU.
start = text.index('vk_ps4_CmdCopyBufferToImage(VkCommandBuffer')
end = text.index('VKAPI_ATTR void VKAPI_CALL\nvk_ps4_CmdCopyImageToBuffer', start)
copy = text[start:end]
old = """    if (!src || !dst || !src->memory || !dst->memory) return;
    if (!src->memory->gnm_mem.mapped || !dst->memory->gnm_mem.mapped) return;"""
new = """    if (!src || !dst || !src->memory || !src->memory->gnm_mem.mapped) return;
    void *destination_address = dst->is_swapchain_image ? dst->swapchain_address :
        dst->memory ? dst->memory->gnm_mem.mapped : NULL;
    uint64_t destination_size = dst->is_swapchain_image ? dst->swapchain_size :
        dst->memory ? dst->memory->size : 0;
    uint64_t destination_offset = dst->is_swapchain_image ? 0 : dst->memory_offset;
    if (!destination_address || !destination_size) {cmd->resource_error=VK_ERROR_INITIALIZATION_FAILED;return;}"""
if copy.count(old)!=1: raise SystemExit('upload destination guard changed')
copy=copy.replace(old,'DESTINATION_ALLOCATION_GUARD')
copy=copy.replace('dst->memory->size','destination_size').replace('dst->memory_offset','destination_offset').replace('dst->memory->gnm_mem.mapped','destination_address')
copy=copy.replace('DESTINATION_ALLOCATION_GUARD',new)
needle='    for (uint32_t i = 0; i < regionCount; ++i) {'
setup="""    uint64_t surface_size=0;uint32_t alignment=0;
    GnmError err=dst->is_render_target ? sceGnmRtCalcByteSize(&surface_size,&alignment,&dst->gnm_rt) : sceGnmTexCalcByteSize(&surface_size,&alignment,&dst->gnm_texture);
    if(err!=GNM_ERROR_OK || !surface_size || surface_size>16*1024*1024 || surface_size>available || (surface_size&3) || cmd->readback_count==VK_PS4_MAX_READBACK_SCRATCH){cmd->resource_error=VK_ERROR_FEATURE_NOT_PRESENT;return;}
    GnmDirectMemory* scratch=&cmd->readback_scratch[cmd->readback_count++];
    if(scratch->allocated && scratch->size<surface_size)sceGnmDirectMemoryRelease(scratch);
    if(!scratch->allocated && sceGnmDirectMemoryAllocate(scratch,surface_size,65536,GNM_DIRECT_MEMORY_TYPE_WC_GARLIC,GNM_PROT_CPU_GPU_RW)!=GNM_ERROR_OK){cmd->resource_error=VK_ERROR_OUT_OF_DEVICE_MEMORY;return;}
    if(!sceGnmDrawCmdCopyMemory(&cmd->gnm_cmd,(uint64_t)scratch->mapped,(uint64_t)destination_address+destination_offset,(uint32_t)surface_size)){cmd->resource_error=VK_ERROR_OUT_OF_DEVICE_MEMORY;return;}
"""
if copy.count(needle)!=1:raise SystemExit('upload region loop changed')
copy=copy.replace(needle,setup+needle)
copy=copy.replace('uint64_t dstbase = (uint64_t)destination_address + destination_offset;', 'uint64_t dstbase = (uint64_t)scratch->mapped;')
pos=copy.rfind('}')
copy=copy[:pos]+"""    if(!sceGnmDrawCmdCopyMemory(&cmd->gnm_cmd,(uint64_t)destination_address+destination_offset,(uint64_t)scratch->mapped,(uint32_t)surface_size))cmd->resource_error=VK_ERROR_OUT_OF_DEVICE_MEMORY;
"""+copy[pos:]
text=text[:start]+copy+text[end:]
# Non-HTILE depth/stencil targets on physical GCN require explicit uncompressed
# Z/stencil raster writes with CULL_NONE, positive full-surface viewport, and
# all four scissor registers updated, plus full CB/DB/TC flush at pass/barrier end.
replace('''typedef struct VkPs4MetaClear {
    struct VkPs4MetaClear *next;
    uint32_t color[4];
    VkFormat format;
    VkPipeline pipeline;
    VkPipelineLayout layout;
} VkPs4MetaClear;''', '''typedef struct VkPs4MetaClear {
    struct VkPs4MetaClear *next;
    uint32_t color[4];
    VkFormat format;
    uint32_t ds_mask;
    VkPipeline pipeline;
    VkPipelineLayout layout;
} VkPs4MetaClear;''')
replace('if (e->format==img->create_info.format && !memcmp(e->color,color->float32,16)) {',
        'if (!e->ds_mask && e->format==img->create_info.format && !memcmp(e->color,color->float32,16)) {')
replace('''/* Draw-based depth/stencil clear using embedded fullscreen VS + dummy PS.
 * Triggers the GCN lazy clear by doing a draw that accesses depth.
 * Temporarily enables depth write to guarantee the lazy clear fires,
 * even if the currently bound pipeline has depth disabled. */
static void vk_ps4_clear_depth_draw(GnmCommandBuffer *cmd, bool write_depth) {
    /* Temporarily enable depth write so the draw accesses the depth buffer.
     * This guarantees the lazy clear fires regardless of the bound pipeline's
     * depth state. DB_DEPTH_CONTROL is restored by the next CmdBindPipeline. */
    GnmDepthStencilControl ds_write;
    memset(&ds_write, 0, sizeof(ds_write));
    ds_write.depthenable = 1;
    ds_write.zwrite = write_depth;
    ds_write.zfunc = GNM_DEPTH_COMPARE_ALWAYS;
    ds_write.stencilenable = 0;
    ds_write.depthboundsenable = 0;
    sceGnmDrawCmdSetDepthStencilControl(cmd, &ds_write);

    /* Use embedded fullscreen VS + dummy PS */
    sceGnmDrawCmdSetEmbeddedVsShader(cmd, GNM_EMBEDDED_VSH_FULLSCREEN, 0);
    sceGnmDrawCmdSetEmbeddedPsShader(cmd, GNM_EMBEDDED_PSH_DUMMY);

    /* Cover both halves using all four embedded VS corners.
     * Reset instance count to 1 — VGT_INSTANCE_COUNT is sticky and may
     * have been set to a large value by a previous draw. */
    sceGnmDrawCmdSetPrimitiveType(cmd, GNM_PT_TRISTRIP);
    sceGnmDrawCmdSetNumInstances(cmd, 1);
    sceGnmDrawCmdDrawIndexAuto(cmd, 4);
}''', '''static void vk_ps4_bind_subpass_targets(VkPs4CommandBuffer *cmd);
VKAPI_ATTR void VKAPI_CALL vk_ps4_CmdSetStencilReference(VkCommandBuffer, VkStencilFaceFlags, uint32_t);

/* Generated SPIR-V: #version 450 / void main() {} */
static const uint32_t cordial_meta_depth_clear_frag[] = {
    0x7230203,0x10000,0x8000b,0x6,0x0,0x20011,0x1,0x6000b,0x1,0x4c534c47,
    0x6474732e,0x3035342e,0x0,0x3000e,0x0,0x1,0x5000f,0x4,0x4,0x6e69616d,
    0x0,0x30010,0x4,0x7,0x30003,0x2,0x1c2,0x40005,0x4,0x6e69616d,0x0,
    0x20013,0x2,0x30021,0x3,0x2,0x50036,0x2,0x4,0x0,0x3,0x200f8,0x5,
    0x100fd,0x10038
};

static VkResult cordial_get_meta_depth_clear_unlocked(VkPs4CommandBuffer *cmd,
        uint32_t ds_mask, VkPipeline *out) {
    VkPs4Device *dev = cmd->device;
    for (VkPs4MetaClear *e = dev->meta_clear_cache; e; e = e->next)
        if (e->ds_mask == ds_mask) {
            *out = e->pipeline;
            return VK_SUCCESS;
        }
    VkPs4MetaClear *e = vk_ps4_alloc_zero(&dev->allocator, sizeof(*e), 16);
    if (!e) return VK_ERROR_OUT_OF_HOST_MEMORY;
    VkDevice device = (VkDevice)dev;
    VkShaderModule modules[2] = {0};
    VkShaderModuleCreateInfo sm = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = sizeof(meta_clear_vert), .pCode = meta_clear_vert};
    VkResult result = vk_ps4_CreateShaderModule(device, &sm, NULL, &modules[0]);
    if (result != VK_SUCCESS) goto done;
    sm.codeSize = sizeof(cordial_meta_depth_clear_frag);
    sm.pCode = cordial_meta_depth_clear_frag;
    result = vk_ps4_CreateShaderModule(device, &sm, NULL, &modules[1]);
    if (result != VK_SUCCESS) goto done;
    VkPipelineLayoutCreateInfo li = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    result = vk_ps4_CreatePipelineLayout(device, &li, NULL, &e->layout);
    if (result != VK_SUCCESS) goto done;
    VkPipelineShaderStageCreateInfo stages[2] = {
        {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = modules[0], .pName = "main"},
        {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = modules[1], .pName = "main"}};
    VkPipelineVertexInputStateCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia = {.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkPipelineViewportStateCreateInfo vp = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1};
    VkPipelineRasterizationStateCreateInfo rs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL, .cullMode = VK_CULL_MODE_NONE, .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, .lineWidth = 1.f};
    VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
    VkPipelineColorBlendAttachmentState ba = {.colorWriteMask = 0};
    VkPipelineColorBlendStateCreateInfo cb = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &ba};
    VkStencilOpState sop = {.failOp = VK_STENCIL_OP_REPLACE, .passOp = VK_STENCIL_OP_REPLACE, .depthFailOp = VK_STENCIL_OP_REPLACE,
        .compareOp = VK_COMPARE_OP_ALWAYS, .compareMask = 0xFFu, .writeMask = 0xFFu, .reference = 0};
    VkPipelineDepthStencilStateCreateInfo ds = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
        .depthTestEnable = !!(ds_mask & 1u), .depthWriteEnable = !!(ds_mask & 1u), .depthCompareOp = VK_COMPARE_OP_ALWAYS,
        .stencilTestEnable = !!(ds_mask & 2u), .front = sop, .back = sop};
    VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_STENCIL_REFERENCE};
    VkPipelineDynamicStateCreateInfo dy = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 3, .pDynamicStates = states};
    VkGraphicsPipelineCreateInfo pi = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .stageCount = 2, .pStages = stages,
        .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pViewportState = &vp, .pRasterizationState = &rs,
        .pMultisampleState = &ms, .pDepthStencilState = &ds, .pColorBlendState = &cb, .pDynamicState = &dy, .layout = e->layout,
        .renderPass = (VkRenderPass)cmd->current_render_pass.pass};
    result = vk_ps4_CreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pi, NULL, &e->pipeline);
    if (result == VK_SUCCESS) {
        e->ds_mask = ds_mask;
        e->next = dev->meta_clear_cache;
        dev->meta_clear_cache = e;
        *out = e->pipeline;
    }
done:
    for (unsigned i = 0; i < 2; ++i) if (modules[i]) vk_ps4_DestroyShaderModule(device, modules[i], NULL);
    if (result != VK_SUCCESS) {
        if (e->pipeline) vk_ps4_DestroyPipeline(device, e->pipeline, NULL);
        if (e->layout) vk_ps4_DestroyPipelineLayout(device, e->layout, NULL);
        vk_ps4_free(&dev->allocator, e);
    }
    return result;
}

static void cordial_meta_clear_depth_rect(VkPs4CommandBuffer *cmd, VkPs4Image *img,
        uint32_t aspect_mask, float clear_depth, uint32_t clear_stencil, const VkRect2D *rect) {
    if (!img || !img->is_depth_target || !rect->extent.width || !rect->extent.height) return;
    uint32_t ds_mask = 0;
    if ((aspect_mask & VK_IMAGE_ASPECT_DEPTH_BIT) && vk_format_has_depth(img->create_info.format)) ds_mask |= 1u;
    if ((aspect_mask & VK_IMAGE_ASPECT_STENCIL_BIT) && vk_format_has_stencil(img->create_info.format)) ds_mask |= 2u;
    if (!ds_mask) return;
    if (!(clear_depth > 0.f)) clear_depth = 0.f;
    if (clear_depth > 1.f) clear_depth = 1.f;
    VkPipeline pipeline = VK_NULL_HANDLE;
    while (__atomic_exchange_n(&cmd->device->meta_clear_lock, 1, __ATOMIC_ACQUIRE))
        __asm__ volatile("pause");
    VkResult result = cordial_get_meta_depth_clear_unlocked(cmd, ds_mask, &pipeline);
    __atomic_store_n(&cmd->device->meta_clear_lock, 0, __ATOMIC_RELEASE);
    if (result != VK_SUCCESS) { cmd->resource_error = result; return; }
    VkPs4Pipeline *saved = cmd->current_pipeline;
    VkPs4DescriptorSet *set = cmd->graphics_set0;
    VkViewport vp_saved = cmd->viewport0; bool vp_valid = cmd->viewport0_valid;
    VkRect2D sc_saved = cmd->screen_scissor; bool sc_valid = cmd->screen_scissor_valid;
    uint32_t front = cmd->stencil_refmask_front, back = cmd->stencil_refmask_back;
    bool stencil_valid = cmd->stencil_shadow_valid;
    VkCommandBuffer handle = (VkCommandBuffer)cmd;
    GnmDbRenderControl db_ctrl = {0};
    sceGnmDrawCmdSetDbRenderControl(&cmd->gnm_cmd, &db_ctrl);
    cmd->graphics_set0 = NULL;
    vk_ps4_CmdBindPipeline(handle, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    sceGnmDrawCmdSetDepthRenderTarget(&cmd->gnm_cmd, &img->gnm_drt);
    if (ds_mask & 2u)
        vk_ps4_CmdSetStencilReference(handle, VK_STENCIL_FACE_FRONT_BIT | VK_STENCIL_FACE_BACK_BIT, clear_stencil & 0xFFu);
    VkViewport vp = {0.f, 0.f, (float)img->create_info.extent.width, (float)img->create_info.extent.height, clear_depth, clear_depth};
    vk_ps4_CmdSetViewport(handle, 0, 1, &vp);
    vk_ps4_CmdSetScissor(handle, 0, 1, rect);
    vk_ps4_CmdDraw(handle, 3, 1, 0, 0);
    if (cmd->current_render_pass.pass) vk_ps4_bind_subpass_targets(cmd);
    cmd->graphics_set0 = set;
    cmd->current_pipeline = saved;
    if (saved) vk_ps4_CmdBindPipeline(handle, saved->bind_point, (VkPipeline)saved);
    if (vp_valid) vk_ps4_CmdSetViewport(handle, 0, 1, &vp_saved);
    if (sc_valid) vk_ps4_CmdSetScissor(handle, 0, 1, &sc_saved);
    cmd->viewport0 = vp_saved; cmd->viewport0_valid = vp_valid;
    cmd->screen_scissor = sc_saved; cmd->screen_scissor_valid = sc_valid;
    cmd->stencil_refmask_front = front; cmd->stencil_refmask_back = back; cmd->stencil_shadow_valid = stencil_valid;
    if (stencil_valid) {
        vk_ps4_emit_context_reg(&cmd->gnm_cmd, R_028430_DB_STENCILREFMASK, front);
        vk_ps4_emit_context_reg(&cmd->gnm_cmd, R_028434_DB_STENCILREFMASK_BF, back);
    }
    if (saved && saved->bind_point == VK_PIPELINE_BIND_POINT_GRAPHICS) {
        for (unsigned stage = 0; stage < 2; ++stage)
            for (unsigned word = 0; word < 32; ++word)
                if (cmd->graphics_push_valid[stage] & (1u << word))
                    vk_ps4_CmdPushConstants(handle, VK_NULL_HANDLE,
                        stage ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT,
                        word * 4, 4, &cmd->graphics_push_values[stage][word]);
    }
}''')
replace('''            if (view->image->is_depth_target) {
                /* Depth/stencil clear — only enable clear bits for planes
                 * that exist in the attachment format. */
                const VkClearDepthStencilValue *ds =
                    &cmd->current_render_pass.clear_values[i].depthStencil;
                VkFormat ds_fmt = view->image->create_info.format;
                bool has_depth = vk_format_has_depth(ds_fmt);
                bool has_stencil = vk_format_has_stencil(ds_fmt);

                if (has_depth) {
                    sceGnmDrawCmdSetDepthClearValue(&cmd->gnm_cmd, ds->depth);
                }
                if (has_stencil) {
                    vk_ps4_emit_context_reg(&cmd->gnm_cmd,
                        R_028028_DB_STENCIL_CLEAR, S_028028_CLEAR(ds->stencil));
                }

                /* Enable only the relevant clear bits in DB_RENDER_CONTROL */
                GnmDbRenderControl db_ctrl;
                memset(&db_ctrl, 0, sizeof(db_ctrl));
                db_ctrl.depthclearenable = has_depth ? 1 : 0;
                db_ctrl.stencilclearenable = has_stencil ? 1 : 0;
                sceGnmDrawCmdSetDbRenderControl(&cmd->gnm_cmd, &db_ctrl);

                /* Trigger the lazy clear with a fullscreen draw. */
                vk_ps4_clear_depth_draw(&cmd->gnm_cmd, true);

            }''', '''            if (view->image->is_depth_target) {
                const VkClearDepthStencilValue *ds =
                    &cmd->current_render_pass.clear_values[i].depthStencil;
                uint32_t mask = VK_IMAGE_ASPECT_DEPTH_BIT |
                    (rp->attachments[i].stencilLoadOp == VK_ATTACHMENT_LOAD_OP_CLEAR ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
                cordial_meta_clear_depth_rect(cmd, view->image, mask, ds->depth, ds->stencil,
                    &cmd->current_render_pass.render_area);
            }''')
for subpass_ds_block in (
'''                } else if (view->image->is_depth_target) {
                    if (att_idx < cmd->current_render_pass.clear_value_count) {
                        const VkClearDepthStencilValue *ds =
                            &cmd->current_render_pass.clear_values[att_idx].depthStencil;
                        VkFormat ds_fmt = view->image->create_info.format;
                        bool has_depth = vk_format_has_depth(ds_fmt);
                        bool has_stencil = vk_format_has_stencil(ds_fmt);
                        if (has_depth)
                            sceGnmDrawCmdSetDepthClearValue(&cmd->gnm_cmd, ds->depth);
                        if (has_stencil)
                            vk_ps4_emit_context_reg(&cmd->gnm_cmd,
                                R_028028_DB_STENCIL_CLEAR, S_028028_CLEAR(ds->stencil));
                        GnmDbRenderControl db_ctrl;
                        memset(&db_ctrl, 0, sizeof(db_ctrl));
                        db_ctrl.depthclearenable = has_depth ? 1 : 0;
                        db_ctrl.stencilclearenable = has_stencil ? 1 : 0;
                        sceGnmDrawCmdSetDbRenderControl(&cmd->gnm_cmd, &db_ctrl);
                        vk_ps4_clear_depth_draw(&cmd->gnm_cmd, true);
                    }
                }''',
'''                if (view && view->image && view->image->is_depth_target) {
                    if (att_idx < cmd->current_render_pass.clear_value_count) {
                        const VkClearDepthStencilValue *ds =
                            &cmd->current_render_pass.clear_values[att_idx].depthStencil;
                        VkFormat ds_fmt = view->image->create_info.format;
                        bool has_depth = vk_format_has_depth(ds_fmt);
                        bool has_stencil = vk_format_has_stencil(ds_fmt);
                        if (has_depth)
                            sceGnmDrawCmdSetDepthClearValue(&cmd->gnm_cmd, ds->depth);
                        if (has_stencil)
                            vk_ps4_emit_context_reg(&cmd->gnm_cmd,
                                R_028028_DB_STENCIL_CLEAR, S_028028_CLEAR(ds->stencil));
                        GnmDbRenderControl db_ctrl;
                        memset(&db_ctrl, 0, sizeof(db_ctrl));
                        db_ctrl.depthclearenable = has_depth ? 1 : 0;
                        db_ctrl.stencilclearenable = has_stencil ? 1 : 0;
                        sceGnmDrawCmdSetDbRenderControl(&cmd->gnm_cmd, &db_ctrl);
                        vk_ps4_clear_depth_draw(&cmd->gnm_cmd, true);
                    }
                }'''):
    prefix = subpass_ds_block.splitlines()[0]
    replace(subpass_ds_block, prefix + '''
                    if (att_idx < cmd->current_render_pass.clear_value_count) {
                        const VkClearDepthStencilValue *ds =
                            &cmd->current_render_pass.clear_values[att_idx].depthStencil;
                        uint32_t mask = VK_IMAGE_ASPECT_DEPTH_BIT |
                            (rp->attachments[att_idx].stencilLoadOp == VK_ATTACHMENT_LOAD_OP_CLEAR ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
                        cordial_meta_clear_depth_rect(cmd, view->image, mask, ds->depth, ds->stencil,
                            &cmd->current_render_pass.render_area);
                    }
                }''')
replace('''    VkFormat ds_fmt = img->create_info.format;
    bool has_depth = vk_format_has_depth(ds_fmt);
    bool has_stencil = vk_format_has_stencil(ds_fmt);

    /* Set depth + stencil clear values and enable clear in DB_RENDER_CONTROL. */
    if (has_depth) {
        sceGnmDrawCmdSetDepthClearValue(&cmd->gnm_cmd, pDepthStencil->depth);
    }
    if (has_stencil) {
        vk_ps4_emit_context_reg(&cmd->gnm_cmd,
            R_028028_DB_STENCIL_CLEAR, S_028028_CLEAR(pDepthStencil->stencil));
    }

    GnmDbRenderControl db_ctrl;
    memset(&db_ctrl, 0, sizeof(db_ctrl));
    db_ctrl.depthclearenable = has_depth ? 1 : 0;
    db_ctrl.stencilclearenable = has_stencil ? 1 : 0;
    sceGnmDrawCmdSetDbRenderControl(&cmd->gnm_cmd, &db_ctrl);

    /* Bind the depth target and draw to trigger the lazy clear. */
    sceGnmDrawCmdSetDepthRenderTarget(&cmd->gnm_cmd, &img->gnm_drt);
    sceGnmDrawCmdSetScreenScissor(&cmd->gnm_cmd,
        0, 0,
        img->create_info.extent.width,
        img->create_info.extent.height);
    vk_ps4_clear_depth_draw(&cmd->gnm_cmd, true);''', '''    uint32_t aspect_mask = 0;
    for (uint32_t r = 0; r < rangeCount; ++r)
        aspect_mask |= pRanges[r].aspectMask;
    VkRect2D rect = {{0, 0}, {img->create_info.extent.width, img->create_info.extent.height}};
    cordial_meta_clear_depth_rect(cmd, img, aspect_mask, pDepthStencil->depth, pDepthStencil->stencil, &rect);''')
replace('''            for (uint32_t r=0;r<rectCount;++r) {
                const VkRect2D *rect=&pRects[r].rect;
                if (pRects[r].baseArrayLayer || pRects[r].layerCount!=1 || rect->offset.x<0 || rect->offset.y<0 ||
                    (uint64_t)rect->offset.x+rect->extent.width>img->create_info.extent.width ||
                    (uint64_t)rect->offset.y+rect->extent.height>img->create_info.extent.height) goto unsupported;
                sceGnmDrawCmdSetDepthRenderTarget(&cmd->gnm_cmd,&img->gnm_drt);
                sceGnmDrawCmdSetDepthClearValue(&cmd->gnm_cmd,att->clearValue.depthStencil.depth);
                vk_ps4_emit_context_reg(&cmd->gnm_cmd,R_028028_DB_STENCIL_CLEAR,S_028028_CLEAR(att->clearValue.depthStencil.stencil));
                GnmDbRenderControl ctrl={0};
                ctrl.depthclearenable=!!(att->aspectMask&VK_IMAGE_ASPECT_DEPTH_BIT);
                ctrl.stencilclearenable=!!(att->aspectMask&VK_IMAGE_ASPECT_STENCIL_BIT);
                sceGnmDrawCmdSetDbRenderControl(&cmd->gnm_cmd,&ctrl);
                sceGnmDrawCmdSetScreenScissor(&cmd->gnm_cmd,rect->offset.x,rect->offset.y,rect->offset.x+rect->extent.width,rect->offset.y+rect->extent.height);
                sceGnmDrawCmdSetRenderTargetMask(&cmd->gnm_cmd,0);
                vk_ps4_clear_depth_draw(&cmd->gnm_cmd, ctrl.depthclearenable);
                memset(&ctrl,0,sizeof(ctrl)); sceGnmDrawCmdSetDbRenderControl(&cmd->gnm_cmd,&ctrl);
            }
            if (cmd->current_pipeline) vk_ps4_CmdBindPipeline(commandBuffer,VK_PIPELINE_BIND_POINT_GRAPHICS,(VkPipeline)cmd->current_pipeline);''', '''            for (uint32_t r=0;r<rectCount;++r) {
                const VkRect2D *rect=&pRects[r].rect;
                if (pRects[r].baseArrayLayer || pRects[r].layerCount!=1 || rect->offset.x<0 || rect->offset.y<0 ||
                    (uint64_t)rect->offset.x+rect->extent.width>img->create_info.extent.width ||
                    (uint64_t)rect->offset.y+rect->extent.height>img->create_info.extent.height) goto unsupported;
            }
            for (uint32_t r=0;r<rectCount;++r) {
                cordial_meta_clear_depth_rect(cmd, img, att->aspectMask,
                    att->clearValue.depthStencil.depth, att->clearValue.depthStencil.stencil, &pRects[r].rect);
                if (cmd->resource_error != VK_SUCCESS) return;
            }''')
replace('''VKAPI_ATTR void VKAPI_CALL
vk_ps4_CmdEndRenderPass(VkCommandBuffer commandBuffer) {''', '''static void cordial_gpu_attachment_barrier(VkPs4CommandBuffer *cmd) {
    if (!cmd->barrier_label.allocated &&
        sceGnmDirectMemoryAllocate(&cmd->barrier_label, 4, 65536,
            GNM_DIRECT_MEMORY_TYPE_WC_GARLIC, GNM_PROT_CPU_GPU_RW) != GNM_ERROR_OK) {
        cmd->resource_error = VK_ERROR_OUT_OF_DEVICE_MEMORY; return;
    }
    /* Fill(7), EOP(6), WAIT_REG_MEM(7), ACQUIRE_MEM(7). */
    if ((uint32_t)(cmd->gnm_cmd.cmdptr - cmd->gnm_cmd.beginptr) + 32 > cmd->pm4_buffer_size) {
        cmd->resource_error = VK_ERROR_OUT_OF_DEVICE_MEMORY; return;
    }
    uint64_t label = (uint64_t)cmd->barrier_label.mapped;
    sceGnmDrawCmdFillMemory(&cmd->gnm_cmd, label, 4, 0);
    sceGnmDrawCmdEventWriteEop(&cmd->gnm_cmd, GNM_CACHE_FLUSH_AND_INV_TS_EVENT,
        label, GNM_DATA_SEL_SEND_DATA32, 1);
    cmd->gnm_cmd.cmdptr[-3] &= ~(3u << 24); /* Poll instead of CP interrupt. */
    sceGnmDrawCmdWaitMem(&cmd->gnm_cmd, GNM_WAIT_REG_MEM_FUNC_EQUAL, label, 1, 0xffffffff);
    sceGnmDrawCmdWaitGraphicsWrite(&cmd->gnm_cmd, 0x00007fc0);
}

VKAPI_ATTR void VKAPI_CALL
vk_ps4_CmdEndRenderPass(VkCommandBuffer commandBuffer) {''')
replace('''    /* Emit EOP event to signal completion */
    sceGnmDrawCmdEventWriteEop(&cmd->gnm_cmd,
        GNM_CACHE_FLUSH_AND_INV_TS_EVENT, 0,
        GNM_DATA_SEL_DISCARD, 0);''', '''    /* Attachment barriers after EndRenderPass perform any needed CB/DB->TC sync. */''')
replace('''    if (!cmd->barrier_label.allocated &&
        sceGnmDirectMemoryAllocate(&cmd->barrier_label, 4, 65536,
            GNM_DIRECT_MEMORY_TYPE_WC_GARLIC, GNM_PROT_CPU_GPU_RW) != GNM_ERROR_OK) {
        cmd->resource_error = VK_ERROR_OUT_OF_DEVICE_MEMORY; return;
    }
    /* Fill(7), EOP(6), WAIT_REG_MEM(7), ACQUIRE_MEM(7). */
    if ((uint32_t)(cmd->gnm_cmd.cmdptr - cmd->gnm_cmd.beginptr) + 32 > cmd->pm4_buffer_size) {
        cmd->resource_error = VK_ERROR_OUT_OF_DEVICE_MEMORY; return;
    }
    uint64_t label = (uint64_t)cmd->barrier_label.mapped;
    sceGnmDrawCmdFillMemory(&cmd->gnm_cmd, label, 4, 0);
    sceGnmDrawCmdEventWriteEop(&cmd->gnm_cmd, GNM_CACHE_FLUSH_AND_INV_TS_EVENT,
        label, GNM_DATA_SEL_SEND_DATA32, 1);
    cmd->gnm_cmd.cmdptr[-3] &= ~(3u << 24); /* Poll instead of CP interrupt. */
    sceGnmDrawCmdWaitMem(&cmd->gnm_cmd, GNM_WAIT_REG_MEM_FUNC_EQUAL, label, 1, 0xffffffff);
    sceGnmDrawCmdWaitGraphicsWrite(&cmd->gnm_cmd, 0);''', '''    if (srcStageMask == VK_PIPELINE_STAGE_HOST_BIT) {
        /* Host texture writes already completed on CPU in L2-coherent ONION;
         * invalidate TCL1 without stalling the GPU pipeline with an EOP wait. */
        if ((uint32_t)(cmd->gnm_cmd.cmdptr - cmd->gnm_cmd.beginptr) + 8 > cmd->pm4_buffer_size) {
            cmd->resource_error = VK_ERROR_OUT_OF_DEVICE_MEMORY; return;
        }
        sceGnmDrawCmdWaitGraphicsWrite(&cmd->gnm_cmd, 0);
    } else if (memoryBarrierCount == 1 && !bufferMemoryBarrierCount && !imageMemoryBarrierCount &&
               !(pMemoryBarriers[0].srcAccessMask & ~(VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT)) &&
               !(pMemoryBarriers[0].dstAccessMask & ~(VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                                                      VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT))) {
        /* Single-queue GCN CB/DB rasterization is already in-order across passes. */
    } else {
        cordial_gpu_attachment_barrier(cmd);
    }''')
replace('''    sceGnmDrawCmdEventWriteEop(&cmd->gnm_cmd,
        GNM_CACHE_FLUSH_AND_INV_TS_EVENT, 0,
        GNM_DATA_SEL_DISCARD, 0);
    sceGnmDrawCmdWaitGraphicsWrite(&cmd->gnm_cmd, 0);''', '''    cordial_gpu_attachment_barrier(cmd);''')
output.write_text(text)
