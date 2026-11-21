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
if source.name == 'drawcommandbuffer.c':
    # GNM context register addresses are bytes, not register indices. The
    # donor's +rtindex rewrites BLEND0 for slots 1..3 after its >>2 packing.
    replace('R_028780_CB_BLEND0_CONTROL + rtindex, ctrlflags',
            'R_028780_CB_BLEND0_CONTROL + 4 * rtindex, ctrlflags')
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
output.write_text(text)
