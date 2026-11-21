#include "ps4gl-snapshot-pool.h"
#include "ps4gl.h"
#include "ps4gl-native-vertex.h"
#include "ps4gl-buffer-memory.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "ps4gl-reflect.h"
#include "ps4gl-target-recording.h"
#include "ps4gl-texture-vulkan.h"
#include "ps4gl-descriptor-cache.h"
#include "ps4gl-packed-vulkan.h"
static void collect_targets(PS4GLContext *, int);
/* Explicit bootstrap import. The caller supplies a compatible color render pass.
 * Program code is compiled to GCN by the native Vulkan driver, not by the host. */
/* Structural/interface guard only; callers still supply validated Vulkan SPIR-V.
 * Bounded default-uniform blocks and 32-bit float/signed/unsigned vertex inputs. */
static int supported_interface(const uint32_t *code, size_t bytes, unsigned *components, GLenum *types) {
  size_t words=bytes/4;
  for(size_t i=5;i<words;) {
    uint32_t count=code[i]>>16, op=code[i]&0xffff;
    if(!count || count>words-i) return 0;
    i+=count;
    (void)op;
  }
  for(size_t i=5;i<words;i+=code[i]>>16) {
    uint32_t count=code[i]>>16, op=code[i]&0xffff;
    if(op!=59) continue; /* OpVariable */
    if(count<4) return 0;
    uint32_t storage=code[i+3];
    if((storage==0 && components) || storage==9 || storage==12) return 0;
    if(components && storage==1) {
      int builtin=0; unsigned location=PS4GL_MAX_ATTRIBS;
      for(size_t j=5;j<words;j+=code[j]>>16)
        if((code[j]&0xffff)==71 && (code[j]>>16)>=4 &&
            code[j+1]==code[i+2] && code[j+2]==11) builtin=1;
      if(builtin) continue;
      for(size_t j=5;j<words;j+=code[j]>>16)
        if((code[j]&0xffff)==71 && (code[j]>>16)>=4 &&
           code[j+1]==code[i+2] && code[j+2]==30) location=code[j+3];
      if(location>=PS4GL_MAX_ATTRIBS || components[location]) return 0;
      uint32_t type=0, scalar=0; unsigned size=1;
      for(size_t j=5;j<words;j+=code[j]>>16)
        if((code[j]&0xffff)==32 && (code[j]>>16)==4 && code[j+1]==code[i+1]) type=code[j+3];
      if(!type) return 0;
      scalar=type;
      for(size_t j=5;j<words;j+=code[j]>>16)
        if((code[j]&0xffff)==23 && (code[j]>>16)==4 && code[j+1]==type) {
          scalar=code[j+2]; size=code[j+3];
        }
      if(!size || size>4) return 0;
      int is_float=0;
      for(size_t j=5;j<words;j+=code[j]>>16)
        if((code[j]&0xffff)==22 && (code[j]>>16)==3 && code[j+1]==scalar && code[j+2]==32) is_float=1;
      GLenum kind=is_float?GL_FLOAT:0;
      for(size_t j=5;j<words;j+=code[j]>>16)
        if((code[j]&0xffff)==21 && (code[j]>>16)==4 && code[j+1]==scalar && code[j+2]==32 && code[j+3]<=1)
          kind=code[j+3]?GL_INT:GL_UNSIGNED_INT;
      if(!kind) return 0;
      types[location]=kind;
      components[location]=size;
    }
  }
  return 1;
}
static VkBlendFactor native_factor(GLenum factor) {
  switch(factor) {
    case GL_ZERO:return VK_BLEND_FACTOR_ZERO; case GL_ONE:return VK_BLEND_FACTOR_ONE;
    case GL_SRC_COLOR:return VK_BLEND_FACTOR_SRC_COLOR; case GL_ONE_MINUS_SRC_COLOR:return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case GL_DST_COLOR:return VK_BLEND_FACTOR_DST_COLOR; case GL_ONE_MINUS_DST_COLOR:return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    case GL_SRC_ALPHA:return VK_BLEND_FACTOR_SRC_ALPHA; case GL_ONE_MINUS_SRC_ALPHA:return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case GL_DST_ALPHA:return VK_BLEND_FACTOR_DST_ALPHA; default:return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
  }
}
static VkBlendOp native_equation(GLenum equation) {
  switch(equation) {
    case GL_FUNC_SUBTRACT:return VK_BLEND_OP_SUBTRACT; case GL_FUNC_REVERSE_SUBTRACT:return VK_BLEND_OP_REVERSE_SUBTRACT;
    case GL_MIN:return VK_BLEND_OP_MIN; case GL_MAX:return VK_BLEND_OP_MAX; default:return VK_BLEND_OP_ADD;
  }
}
static VkStencilOp native_stencil(GLenum op) {
  switch(op) { case GL_ZERO:return VK_STENCIL_OP_ZERO; case GL_REPLACE:return VK_STENCIL_OP_REPLACE;
  case GL_INCR:return VK_STENCIL_OP_INCREMENT_AND_CLAMP; case GL_DECR:return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
  case GL_INVERT:return VK_STENCIL_OP_INVERT; case GL_INCR_WRAP:return VK_STENCIL_OP_INCREMENT_AND_WRAP;
  case GL_DECR_WRAP:return VK_STENCIL_OP_DECREMENT_AND_WRAP; default:return VK_STENCIL_OP_KEEP; }
}
static VkResult create_pipeline(VkDevice device, VkRenderPass pass, const PS4GLProgram *p,
                                const VkShaderModule *modules, const PS4GLBlend *blend, const PS4GLRaster *raster, VkPipeline *out) {
  const unsigned *components=p->components; unsigned stride=0;
  VkPipelineShaderStageCreateInfo stages[2]={
    {.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=modules[0],.pName="main"},
    {.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=modules[1],.pName="main"}};
  VkPipelineVertexInputStateCreateInfo vi={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkVertexInputAttributeDescription attributes[PS4GL_MAX_ATTRIBS];
  unsigned attribute_count=0;
  VkVertexInputBindingDescription bindings[PS4GL_MAX_ATTRIBS];
  const VkFormat formats[]={VK_FORMAT_UNDEFINED,VK_FORMAT_R32_SFLOAT,VK_FORMAT_R32G32_SFLOAT,
    VK_FORMAT_R32G32B32_SFLOAT,VK_FORMAT_R32G32B32A32_SFLOAT};
  const VkFormat sint[]={VK_FORMAT_UNDEFINED,VK_FORMAT_R32_SINT,VK_FORMAT_R32G32_SINT,VK_FORMAT_R32G32B32_SINT,VK_FORMAT_R32G32B32A32_SINT};
  const VkFormat uint[]={VK_FORMAT_UNDEFINED,VK_FORMAT_R32_UINT,VK_FORMAT_R32G32_UINT,VK_FORMAT_R32G32B32_UINT,VK_FORMAT_R32G32B32A32_UINT};
  for(unsigned i=0;i<PS4GL_MAX_ATTRIBS;++i) if(components[i]) {
    const VkFormat* selected=p->input_types[i]==GL_INT?sint:p->input_types[i]==GL_UNSIGNED_INT?uint:formats;
    bindings[attribute_count]=(VkVertexInputBindingDescription){i,p->vertex_stride,(raster->instance_mask&(1u<<i))?VK_VERTEX_INPUT_RATE_INSTANCE:VK_VERTEX_INPUT_RATE_VERTEX};
    attributes[attribute_count++]=(VkVertexInputAttributeDescription){i,i,raster->native_vertex_formats[i]?raster->native_vertex_formats[i]:selected[components[i]],stride};
    stride+=components[i]*4;
  }
  if(attribute_count) {
    vi.vertexBindingDescriptionCount=attribute_count; vi.pVertexBindingDescriptions=bindings;
    vi.vertexAttributeDescriptionCount=attribute_count; vi.pVertexAttributeDescriptions=attributes;
  }
  VkPipelineInputAssemblyStateCreateInfo ia={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
    .topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
  VkPipelineViewportStateCreateInfo vp={.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,.viewportCount=1,.scissorCount=1};
  VkPipelineRasterizationProvokingVertexStateCreateInfoEXT provoking={
    .sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_PROVOKING_VERTEX_STATE_CREATE_INFO_EXT,
    .provokingVertexMode=VK_PROVOKING_VERTEX_MODE_LAST_VERTEX_EXT};
  /* The GLES shader wrapper flips Y, reversing the native winding. */
  VkPipelineRasterizationStateCreateInfo rs={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,.pNext=&provoking,
    .polygonMode=VK_POLYGON_MODE_FILL,.cullMode=!raster->cull_enabled?VK_CULL_MODE_NONE:raster->cull_face==GL_FRONT?VK_CULL_MODE_FRONT_BIT:raster->cull_face==GL_BACK?VK_CULL_MODE_BACK_BIT:VK_CULL_MODE_FRONT_AND_BACK,.frontFace=raster->front_clockwise?VK_FRONT_FACE_COUNTER_CLOCKWISE:VK_FRONT_FACE_CLOCKWISE,.lineWidth=1};
  VkPipelineMultisampleStateCreateInfo ms={.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT};
  VkPipelineColorBlendAttachmentState ba={.colorWriteMask=raster->color_mask,.blendEnable=blend->enabled,
    .srcColorBlendFactor=native_factor(blend->src_rgb),.dstColorBlendFactor=native_factor(blend->dst_rgb),
    .srcAlphaBlendFactor=native_factor(blend->src_alpha),.dstAlphaBlendFactor=native_factor(blend->dst_alpha),
    .colorBlendOp=native_equation(blend->equation_rgb),.alphaBlendOp=native_equation(blend->equation_alpha)};
  VkPipelineColorBlendAttachmentState attachments[PS4GL_MAX_DRAW_BUFFERS];
  unsigned color_count=raster->color_count?raster->color_count:1;
  for(unsigned i=0;i<color_count;++i){attachments[i]=ba;if(i)attachments[i].colorWriteMask=raster->extra_color_masks[i-1];}
  VkPipelineColorBlendStateCreateInfo bs={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,.attachmentCount=color_count,.pAttachments=attachments};
  VkDynamicState states[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo ds={.sType=VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,.dynamicStateCount=2,.pDynamicStates=states};
  VkStencilOpState stencil={.failOp=native_stencil(raster->stencil_fail),.passOp=native_stencil(raster->stencil_pass),
    .depthFailOp=native_stencil(raster->stencil_depth_fail),.compareOp=(VkCompareOp)(raster->stencil_func-GL_NEVER),
    .compareMask=raster->stencil_mask,.writeMask=raster->stencil_write_mask,.reference=raster->stencil_ref};
  VkStencilOpState back_stencil={.failOp=native_stencil(raster->back_stencil_fail),.passOp=native_stencil(raster->back_stencil_pass),
    .depthFailOp=native_stencil(raster->back_stencil_depth_fail),.compareOp=(VkCompareOp)(raster->back_stencil_func-GL_NEVER),
    .compareMask=raster->back_stencil_mask,.writeMask=raster->back_stencil_write_mask,.reference=raster->back_stencil_ref};
  VkPipelineDepthStencilStateCreateInfo depth={.sType=VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
    .depthTestEnable=raster->depth_enabled,.depthWriteEnable=raster->depth_write,
    .depthCompareOp=(VkCompareOp)(raster->depth_func-GL_NEVER),.stencilTestEnable=raster->stencil_enabled,
    .front=stencil,.back=back_stencil,.maxDepthBounds=1.f};
  VkGraphicsPipelineCreateInfo pci={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.stageCount=2,.pStages=stages,
    .pVertexInputState=&vi,.pInputAssemblyState=&ia,.pViewportState=&vp,.pRasterizationState=&rs,
    .pMultisampleState=&ms,.pDepthStencilState=&depth,.pColorBlendState=&bs,.pDynamicState=&ds,.layout=p->layout,.renderPass=pass};
  return vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&pci,NULL,out);
}
GLuint ps4glCreateProgramSPIRV(VkDevice device, VkRenderPass pass,
                             const uint32_t *vs, size_t vs_size,
                             const uint32_t *fs, size_t fs_size) {
  PS4GLContext *ctx=ps4glCurrentContext();
  if(!ctx) return 0;
  GLenum err=GL_INVALID_OPERATION;
  const char* failure="device/render-pass compatibility";
  if(!device || !pass || (ctx->program_device &&
      (ctx->program_device!=device || (ctx->program_pass && ctx->program_pass!=pass)))) goto fail;
  failure="SPIR-V module validation";
  if(!vs || !fs || vs_size<20 || fs_size<20 || vs_size%4 || fs_size%4 ||
     vs[0]!=0x07230203 || fs[0]!=0x07230203) { err=GL_INVALID_VALUE; goto fail; }
  unsigned components[PS4GL_MAX_ATTRIBS]={0}, stride=0;
  GLenum types[PS4GL_MAX_ATTRIBS]={0};
  failure="vertex interface";
  if(!supported_interface(vs,vs_size,components,types)) goto fail;
  failure="fragment interface";
  if(!supported_interface(fs,fs_size,NULL,NULL)) goto fail;
  PS4GLProgram reflected={0};
  failure="vertex uniforms";
  if(!gl_reflect_uniforms(vs,vs_size,0,&reflected)) goto fail;
  failure="fragment uniforms";
  if(!gl_reflect_uniforms(fs,fs_size,1,&reflected)) goto fail;
  failure="fragment samplers";
  if(!gl_reflect_samplers(fs,fs_size,1,&reflected)) goto fail;
  failure="program slot";
  unsigned slot;
  if(ctx->link_destination) {
    slot=ctx->link_destination-1;
    if(slot>=ctx->program_capacity || ctx->programs[slot].pipeline || !ctx->programs[slot].allocated) goto fail;
  } else {
    int free_slot=ps4glFreeProgramSlot(ctx);
    if(free_slot<0){err=GL_OUT_OF_MEMORY;goto fail;}
    slot=(unsigned)free_slot;
  }
  VkShaderModule modules[2]={VK_NULL_HANDLE,VK_NULL_HANDLE};
  VkPipelineLayout layout=VK_NULL_HANDLE;
  VkPipeline pipeline=VK_NULL_HANDLE;
  VkDescriptorSetLayout descriptors=VK_NULL_HANDLE;
  VkResult result=VK_ERROR_INITIALIZATION_FAILED;
  for(unsigned i=0;i<2;++i) {
    VkShaderModuleCreateInfo ci={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
      .codeSize=i?fs_size:vs_size,.pCode=i?fs:vs};
    failure=i?"fragment shader module":"vertex shader module";
    result=vkCreateShaderModule(device,&ci,NULL,&modules[i]);
    if(result!=VK_SUCCESS) goto cleanup;
  }
  VkPipelineLayoutCreateInfo lci={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  if(reflected.uniform_stages || reflected.sampler_mask || reflected.block_count) {
    VkDescriptorSetLayoutBinding bindings[2+PS4GL_MAX_SAMPLERS+PS4GL_MAX_UNIFORM_BLOCKS]; unsigned count=0;
    for(unsigned stage=0;stage<2;++stage) if(reflected.uniform_stages&(1u<<stage))
      bindings[count++]=(VkDescriptorSetLayoutBinding){.binding=stage,.descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .descriptorCount=1,.stageFlags=stage ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT};
    for(unsigned sampler=0;sampler<PS4GL_MAX_SAMPLERS;++sampler) if(reflected.sampler_mask&(1u<<sampler))
      bindings[count++]=(VkDescriptorSetLayoutBinding){.binding=sampler+PS4GL_SAMPLER_BINDING,.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .descriptorCount=1,.stageFlags=VK_SHADER_STAGE_FRAGMENT_BIT};
    for(unsigned b=0;b<reflected.block_count;++b){
      failure="uniform block stage mask";
      if(!reflected.blocks[b].stages)goto cleanup;
      bindings[count++]=(VkDescriptorSetLayoutBinding){.binding=PS4GL_NAMED_UBO_BINDING+b,.descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,.descriptorCount=1,
        .stageFlags=((reflected.blocks[b].stages&1)?VK_SHADER_STAGE_VERTEX_BIT:0)|((reflected.blocks[b].stages&2)?VK_SHADER_STAGE_FRAGMENT_BIT:0)};
    }
    VkDescriptorSetLayoutCreateInfo dci={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
      .bindingCount=count,.pBindings=bindings};
    failure="descriptor layout";
    result=vkCreateDescriptorSetLayout(device,&dci,NULL,&descriptors);
    if(result!=VK_SUCCESS) goto cleanup;
    lci.setLayoutCount=1; lci.pSetLayouts=&descriptors;
  }
  failure="pipeline layout";
  result=vkCreatePipelineLayout(device,&lci,NULL,&layout);
  if(result!=VK_SUCCESS) goto cleanup;
  /* Read compiler-emitted input names at explicit locations for GL queries. */
  for(size_t i=5;i<vs_size/4;i+=vs[i]>>16) if((vs[i]&0xffff)==59 && (vs[i]>>16)>=4 && vs[i+3]==1) {
    unsigned location=PS4GL_MAX_ATTRIBS; const char *name=NULL;
    for(size_t j=5;j<vs_size/4;j+=vs[j]>>16) {
      if((vs[j]&0xffff)==71 && (vs[j]>>16)>=4 && vs[j+1]==vs[i+2] && vs[j+2]==30) location=vs[j+3];
      if((vs[j]&0xffff)==5 && (vs[j]>>16)>=3 && vs[j+1]==vs[i+2]) {
        const char *candidate=(const char *)&vs[j+2]; size_t bytes=((vs[j]>>16)-2)*4;
        const char *end=memchr(candidate,0,bytes);
        if(end && (size_t)(end-candidate)<64) name=candidate;
      }
    }
    if(location<PS4GL_MAX_ATTRIBS && name) strcpy(reflected.attribute_names[location],name);
  }
  reflected.layout=layout;
  for(unsigned i=0;i<PS4GL_MAX_ATTRIBS;++i) { reflected.components[i]=components[i]; reflected.input_types[i]=types[i]; stride+=components[i]*4; }
  reflected.vertex_stride=stride;
  PS4GLBlend disabled={.src_rgb=GL_ONE,.src_alpha=GL_ONE,.equation_rgb=GL_FUNC_ADD,.equation_alpha=GL_FUNC_ADD};
  const PS4GLRaster raster=PS4GL_RASTER_DEFAULT;
  failure="graphics pipeline";
  result=create_pipeline(device,pass,&reflected,modules,&disabled,&raster,&pipeline);
cleanup:
  if(result!=VK_SUCCESS) {
    for(unsigned i=0;i<2;++i) if(modules[i]) vkDestroyShaderModule(device,modules[i],NULL);
    if(pipeline) vkDestroyPipeline(device,pipeline,NULL);
    if(layout) vkDestroyPipelineLayout(device,layout,NULL);
    if(descriptors) vkDestroyDescriptorSetLayout(device,descriptors,NULL);
    if(result==VK_ERROR_OUT_OF_HOST_MEMORY || result==VK_ERROR_OUT_OF_DEVICE_MEMORY) err=GL_OUT_OF_MEMORY;
    goto fail;
  }
  ctx->program_device=device; ctx->program_pass=pass;
  reflected.pipeline=pipeline; reflected.layout=layout; reflected.vertex_stride=stride; reflected.descriptors=descriptors;
  for(unsigned i=0;i<2;++i) reflected.modules[i]=modules[i];
  ctx->programs[slot]=reflected;
  for(unsigned i=0;i<PS4GL_MAX_ATTRIBS;++i) ctx->programs[slot].components[i]=components[i];
  return slot+1;
fail:
  if(ctx->link_destination && ctx->link_destination<=ctx->program_capacity) {
    PS4GLProgram* destination=&ctx->programs[ctx->link_destination-1];
    if(destination->allocated)snprintf(destination->log,sizeof(destination->log),"Native program import rejected %s (0x%x)",failure,err);
  }
  if(!ctx->error) ctx->error=err;
  return 0;
}
/* Only destroy pages with completed GPU work. Retained unused pages have
 * used==0; every reservation marks its page before any further allocation. */
static void destroy_upload_page(PS4GLContext *ctx, PS4GLRecordingResources *r, unsigned i) {
  PS4GLUploadPage *p=&r->upload_pages[i];
  if(p->mapped)vkUnmapMemory(ctx->program_device,p->memory);
  vkDestroyBuffer(ctx->program_device,p->buffer,NULL);
  vkFreeMemory(ctx->program_device,p->memory,NULL);
  ctx->upload_memory_bytes-=p->allocation_bytes;
  r->upload_pages[i]=r->upload_pages[--r->upload_page_count];
  r->upload_pages[r->upload_page_count]=(PS4GLUploadPage){0};
}
static void retire_upload_pages(PS4GLContext *ctx, PS4GLRecordingResources *r, int all) {
  size_t retained=0;
  for(unsigned i=0;i<r->upload_page_count;){
    PS4GLUploadPage *p=&r->upload_pages[i];
    if(!all && p->size==PS4GL_UPLOAD_PAGE_BYTES &&
       p->allocation_bytes<=PS4GL_UPLOAD_RETAIN_BUDGET-retained){
      retained+=p->allocation_bytes;p->used=0;++i;
    }else destroy_upload_page(ctx,r,i);
  }
}
static void reclaim_unused_upload_pages(PS4GLContext *ctx,size_t required) {
  for(unsigned i=0;i<ctx->recording.upload_page_count &&
      (ctx->recording.upload_page_count==PS4GL_MAX_UPLOAD_PAGES || required>PS4GL_UPLOAD_BUDGET-ctx->upload_memory_bytes);){
    if(!ctx->recording.upload_pages[i].used)destroy_upload_page(ctx,&ctx->recording,i);else ++i;
  }
}
void ps4glDestroyPrograms(VkDevice device, PS4GLContext *ctx) {
  if(!ctx || !device) return;
  if(ctx->command || ctx->detached_recordings || (ctx->program_device && ctx->program_device!=device)) {
    if(!ctx->error) ctx->error=GL_INVALID_OPERATION;
    return;
  }
  for(unsigned i=0;i<PS4GL_MAX_QUERIES;++i) {
    if(ctx->queries[i].pool) vkDestroyQueryPool(device,ctx->queries[i].pool,NULL);
    ctx->queries[i]=(PS4GLQuery){0};
  }
  ctx->query_command=NULL;ctx->complete_queries=NULL;ctx->active_query=0;
  ps4glDestroyShaderObjects(ctx);
  for(unsigned i=0;i<ctx->program_capacity;++i) {
    for(unsigned v=0;v<ctx->programs[i].variant_count;++v) vkDestroyPipeline(device,ctx->programs[i].variants[v].pipeline,NULL);
    for(unsigned stage=0;stage<2;++stage) if(ctx->programs[i].modules[stage]) vkDestroyShaderModule(device,ctx->programs[i].modules[stage],NULL);
    if(ctx->programs[i].pipeline) vkDestroyPipeline(device,ctx->programs[i].pipeline,NULL);
    if(ctx->programs[i].layout) vkDestroyPipelineLayout(device,ctx->programs[i].layout,NULL);
    if(ctx->programs[i].descriptors) vkDestroyDescriptorSetLayout(device,ctx->programs[i].descriptors,NULL);
    ctx->programs[i]=(PS4GLProgram){0};
  }
  free(ctx->programs);ctx->programs=NULL;ctx->program_capacity=0;
  ps4glReleaseVertexSnapshots(ctx);
  retire_packed_vertices(ctx,1);free(ctx->gpu_packed_cache);ctx->gpu_packed_cache=NULL;
  ctx->bind_packed_vertices=NULL;ctx->discard_packed_vertices=NULL;ctx->retire_packed_vertices=NULL;
  retire_upload_pages(ctx,&ctx->recording,1);
  ps4glClearSnapshotPool(ctx);
  clear_descriptor_cache(ctx);
  retire_texture_cache(ctx,1);
  ps4glReleaseTextureUploader(ctx);
  collect_targets(ctx,1);
  for(unsigned i=0;i<128;++i){if(ctx->mrt_passes[i].pass)vkDestroyRenderPass(device,ctx->mrt_passes[i].pass,NULL);ctx->mrt_passes[i]=(PS4GLMrtPass){0};}
  if(ctx->offscreen_pass) vkDestroyRenderPass(device,ctx->offscreen_pass,NULL);
  if(ctx->offscreen_depth_pass) vkDestroyRenderPass(device,ctx->offscreen_depth_pass,NULL);
  if(ctx->rgb10_pass)vkDestroyRenderPass(device,ctx->rgb10_pass,NULL);
  if(ctx->rgb10_depth_pass)vkDestroyRenderPass(device,ctx->rgb10_depth_pass,NULL);
  ctx->rgb10_pass=ctx->rgb10_depth_pass=VK_NULL_HANDLE;
  ctx->offscreen_depth_pass=VK_NULL_HANDLE; ctx->offscreen_pass=VK_NULL_HANDLE; ctx->prepare_target=NULL; ctx->end_target=NULL;
  ctx->physical=VK_NULL_HANDLE; ctx->copy_texture=NULL; ctx->blit_color=NULL; ctx->read_pixels=NULL; ctx->capture_texture=NULL; ctx->upload_vertices=NULL; ctx->map_vertices=NULL; ctx->upload_uniforms=NULL; ctx->draw_uniform_bytes=NULL; ctx->select_pipeline=NULL; ctx->import_program=NULL;
  ctx->program=0; ctx->program_device=VK_NULL_HANDLE; ctx->program_pass=VK_NULL_HANDLE;
}

static int allocation_failure(PS4GLContext *ctx, const char *reason) {
  if(!ctx->allocation_failure) {
    ctx->allocation_failure=reason;
    fprintf(stderr,"PS4GL allocation rejected: %s snapshots=%u payload=%zu reserved=%zu pages=%u textures=%zu targets=%zu\n",
      reason,ctx->recording.snapshot_count,ctx->recording.snapshot_bytes,ctx->upload_memory_bytes,ctx->recording.upload_page_count,ctx->texture_bytes,ctx->target_bytes);
  }
  if(!ctx->error) ctx->error=GL_OUT_OF_MEMORY;
  return 0;
}
static int reserve_snapshot(PS4GLContext *ctx) {
  ps4glTakeSnapshotPool(ctx);
  if(ctx->recording.snapshot_count==PS4GL_MAX_SNAPSHOTS) return allocation_failure(ctx,"snapshot record limit");
  if(ctx->recording.snapshot_count<ctx->recording.snapshot_capacity) return 1;
  unsigned capacity=ctx->recording.snapshot_capacity ? ctx->recording.snapshot_capacity*2 : 64;
  if(capacity>PS4GL_MAX_SNAPSHOTS) capacity=PS4GL_MAX_SNAPSHOTS;
  PS4GLSnapshot *records=ps4glBufferAlloc(capacity*sizeof(*records));
  if(!records) return allocation_failure(ctx,"snapshot host allocation");
  if(ctx->recording.snapshot_count)memcpy(records,ctx->recording.snapshots,ctx->recording.snapshot_count*sizeof(*records));
  ps4glBufferFree(ctx->recording.snapshots);
  ++ctx->snapshot_record_allocations;
  ctx->recording.snapshots=records; ctx->recording.snapshot_capacity=capacity;
  return 1;
}
static PS4GLUploadPage *create_upload_page(PS4GLContext *ctx, size_t bytes) {
  if(bytes>PS4GL_UPLOAD_BUDGET) {
    allocation_failure(ctx,"upload page limit"); return NULL;
  }
  size_t page_bytes=PS4GL_UPLOAD_PAGE_BYTES;
  /* Only fresh transient pages grow. Keep the existing reservation ceiling and
   * fall back to the standard size near it; retained-page policy is unchanged. */
  if(ctx->upload_pages_large && ctx->upload_pages_transient &&
     4u*PS4GL_UPLOAD_PAGE_BYTES<=PS4GL_UPLOAD_BUDGET-ctx->upload_memory_bytes)
    page_bytes=4u*PS4GL_UPLOAD_PAGE_BYTES;
  size_t size=bytes<page_bytes ? page_bytes : (bytes+65535u)&~(size_t)65535u;
  PS4GLUploadPage page={.size=size}; VkDevice device=ctx->program_device;
  VkBufferCreateInfo ci={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=size,
    .usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT|VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT};
  if(vkCreateBuffer(device,&ci,NULL,&page.buffer)!=VK_SUCCESS) goto fail;
  VkMemoryRequirements req; vkGetBufferMemoryRequirements(device,page.buffer,&req);
  reclaim_unused_upload_pages(ctx,(size_t)req.size);
  if(ctx->recording.upload_page_count==PS4GL_MAX_UPLOAD_PAGES || req.size>PS4GL_UPLOAD_BUDGET-ctx->upload_memory_bytes) {
    allocation_failure(ctx,"upload reserved-byte budget"); goto fail;
  }
  VkPhysicalDeviceMemoryProperties properties; vkGetPhysicalDeviceMemoryProperties(ctx->physical,&properties);
  uint32_t type=UINT32_MAX;
  for(uint32_t i=0;i<properties.memoryTypeCount;++i) if((req.memoryTypeBits&(1u<<i)) &&
      (properties.memoryTypes[i].propertyFlags&(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))==
      (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) { type=i; break; }
  if(type==UINT32_MAX) goto fail;
  VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=req.size,.memoryTypeIndex=type};
  if(vkAllocateMemory(device,&ai,NULL,&page.memory)!=VK_SUCCESS ||
     vkBindBufferMemory(device,page.buffer,page.memory,0)!=VK_SUCCESS ||
     vkMapMemory(device,page.memory,0,VK_WHOLE_SIZE,0,&page.mapped)!=VK_SUCCESS) goto fail;
  page.allocation_bytes=(size_t)req.size;
  ctx->upload_memory_bytes+=page.allocation_bytes;
  if(ctx->timing.enabled)++ctx->upload_page_creates;
  ctx->recording.upload_pages[ctx->recording.upload_page_count++]=page;
  return &ctx->recording.upload_pages[ctx->recording.upload_page_count-1];
fail:
  if(page.buffer) vkDestroyBuffer(device,page.buffer,NULL);
  if(page.memory) vkFreeMemory(device,page.memory,NULL);
  allocation_failure(ctx,"Vulkan upload allocation"); return NULL;
}
static void *map_vertices(PS4GLContext *ctx, size_t bytes, size_t vertex_bytes, GLenum index_type) {
  if(!ctx->physical || !ctx->program_device || !bytes) {
    if(!ctx->error) ctx->error=GL_INVALID_OPERATION;
    return 0;
  }
  if(bytes>PS4GL_UPLOAD_BUDGET-ctx->recording.snapshot_bytes) { allocation_failure(ctx,"frame payload budget"); return NULL; }
  if(!reserve_snapshot(ctx)) return 0;
  PS4GLUploadPage *page=NULL; size_t offset=0;
  for(unsigned i=0;i<ctx->recording.upload_page_count;++i) {
    size_t aligned=(ctx->recording.upload_pages[i].used+255u)&~(size_t)255u;
    if(aligned<=ctx->recording.upload_pages[i].size && bytes<=ctx->recording.upload_pages[i].size-aligned) {
      page=&ctx->recording.upload_pages[i]; offset=aligned; break;
    }
  }
  if(page && !page->used && ctx->timing.enabled)++ctx->upload_page_reuses;
  if(!page) { page=create_upload_page(ctx,bytes); if(!page) return 0; }
  page->used=offset+bytes;
  PS4GLSnapshot snap={.buffer=page->buffer,.offset=offset};
  ctx->recording.snapshots[ctx->recording.snapshot_count++]=snap; ctx->recording.snapshot_bytes+=bytes;
  if(vertex_bytes){
    VkBuffer buffers[PS4GL_MAX_ATTRIBS];VkDeviceSize offsets[PS4GL_MAX_ATTRIBS];
    for(unsigned i=0;i<PS4GL_MAX_ATTRIBS;++i){buffers[i]=snap.buffer;offsets[i]=offset;}
    vkCmdBindVertexBuffers(ctx->command,0,PS4GL_MAX_ATTRIBS,buffers,offsets);
  }
  if(index_type) vkCmdBindIndexBuffer(ctx->command,snap.buffer,offset+vertex_bytes,
      index_type==GL_UNSIGNED_SHORT ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32);
  return (unsigned char *)page->mapped+offset;
}
/* Preserve the copying entry point for uniform snapshots and non-draw callers. */
static int upload_vertices(PS4GLContext *ctx, const void *data, size_t bytes, size_t vertex_bytes, GLenum index_type) {
  if(!data) { if(!ctx->error)ctx->error=GL_INVALID_OPERATION; return 0; }
  /* Distinguish reserving a unique frame slice from copying uniform bytes.
   * Vertex fallback callers must not inflate these uniform-only counters. */
  PS4GLTiming *timing=(!vertex_bytes&&!index_type)?&ctx->timing:NULL;
  void *mapped;
  {PS4GL_PROFILE(timing,PS4GL_TIME_UNIFORM_RESERVE);
  mapped=map_vertices(ctx,bytes,vertex_bytes,index_type);}
  if(!mapped)return 0;
  {PS4GL_PROFILE(timing,PS4GL_TIME_UNIFORM_COPY);
  memcpy(mapped,data,bytes);}
  return 1;
}
#include "ps4gl-framebuffer-vulkan.h"
#include "ps4gl-readback-vulkan.h"
#include "ps4gl-copy-vulkan.h"
#include "ps4gl-blit-vulkan.h"
#include "ps4gl-query-vulkan.h"
static int upload_uniforms_impl(PS4GLContext *ctx, const PS4GLProgram *p, size_t *required) {
  PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_UNIFORMS);
  PS4GLTimingScope preflight __attribute__((cleanup(ps4glProfileEnd)))=
    ps4glProfileStart(required?&ctx->timing:NULL,PS4GL_TIME_UNIFORM_PREFLIGHT);
  size_t texture_bytes=0;
  PS4GLTexture effective[PS4GL_MAX_SAMPLERS];
  const PS4GLTexture *sources[PS4GL_MAX_SAMPLERS]={0};
  {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_UNIFORM_SOURCES);
  for(unsigned i=0;i<PS4GL_MAX_SAMPLERS;++i) if(p->sampler_mask&(1u<<i)) {
    sources[i]=(p->volume_sampler_mask&(1u<<i)) ? ps4glVolumeAtUnit(ctx,(unsigned)p->sampler_units[i]) : (p->cube_sampler_mask&(1u<<i)) ? ps4glCubeAtUnit(ctx,(unsigned)p->sampler_units[i]) : (p->one_dimensional_sampler_mask&(1u<<i)) ? ps4glOneDimensionalAtUnit(ctx,(unsigned)p->sampler_units[i]) : (p->rectangle_sampler_mask&(1u<<i)) ? ps4glRectangleAtUnit(ctx,(unsigned)p->sampler_units[i]) : ps4glTextureAtUnit(ctx,(unsigned)p->sampler_units[i]);
    if(!sources[i] && !((p->volume_sampler_mask|p->cube_sampler_mask|p->one_dimensional_sampler_mask|p->rectangle_sampler_mask)&(1u<<i)))
      sources[i]=unbound_texture_2d();
    const int feedback=sources[i] && ctx->framebuffer && ps4glFramebufferSamplesTexture(ctx,sources[i]);
    unsigned unit=(unsigned)p->sampler_units[i];
    GLuint sampler=unit<PS4GL_TEXTURE_UNITS?ctx->sampler_bindings[unit]:0;
    if(sampler && sources[i]) {
      if((p->volume_sampler_mask|p->cube_sampler_mask|p->one_dimensional_sampler_mask|p->rectangle_sampler_mask)&(1u<<i)) {
        if(!ctx->error)ctx->error=GL_INVALID_OPERATION;return 0;
      }
      effective[i]=*sources[i];
      effective[i].min_filter=ctx->samplers[sampler-1].min_filter;
      effective[i].mag_filter=ctx->samplers[sampler-1].mag_filter;
      effective[i].wrap_s=ctx->samplers[sampler-1].wrap_s;
      effective[i].wrap_t=ctx->samplers[sampler-1].wrap_t;
      sources[i]=&effective[i];
    }
    if(feedback || !sources[i] || !sources[i]->pixels || sources[i]->width<=0 || sources[i]->height<=0 ||
        (sources[i]->min_filter!=GL_NEAREST && sources[i]->min_filter!=GL_LINEAR &&
         (!sources[i]->mip_count || (sources[i]->compressed_storage && !(sources[i]->immutable && (sources[i]->compressed_format==0x9274 || sources[i]->compressed_format==0x9278))) || sources[i]->mip_internal_format!=sources[i]->internal_format || sources[i]->mip_width!=sources[i]->width || sources[i]->mip_height!=sources[i]->height || (sources[i]->render_target && !sources[i]->cpu_contents_defined)))) {
      static unsigned failures[PS4GL_MAX_PROGRAMS]; if(ctx->program<PS4GL_MAX_PROGRAMS && failures[ctx->program]++<16) fprintf(stderr,"HPL sampler rejected program=%u slot=%u unit=%d tex=%u size=%dx%d filter=%x\n",ctx->program,i,p->sampler_units[i],sources[i]?sources[i]->name:0,sources[i]?sources[i]->width:0,sources[i]?sources[i]->height:0,sources[i]?sources[i]->min_filter:0);
      if(!ctx->error) ctx->error=GL_INVALID_OPERATION;
      return 0;
    }
    if((p->cube_sampler_mask&(1u<<i)) && sources[i]->cube_faces!=63) {if(!ctx->error)ctx->error=GL_INVALID_OPERATION;return 0;}
    int duplicate=0;for(unsigned j=0;j<i;++j) if(sources[j]==sources[i]) duplicate=1;
    if((!sources[i]->render_target || (sources[i]->min_filter>=GL_NEAREST_MIPMAP_NEAREST && sources[i]->min_filter<=GL_LINEAR_MIPMAP_LINEAR)) && !find_texture_snapshot(ctx,sources[i]) && !duplicate)
      texture_bytes+=sources[i]->target==GL_TEXTURE_CUBE_MAP ? ((size_t)sources[i]->width*sources[i]->height*4+sources[i]->mip_bytes)/6*32 : (size_t)sources[i]->width*sources[i]->height*4+sources[i]->mip_bytes;
  }
  }
  /* Compact each reflected stage separately, preserving std140 offsets and
   * the native device's 256-byte uniform-buffer offset alignment. */
  size_t stage_bytes[2]={0,0},uniform_bytes;
  size_t block_offsets[PS4GL_MAX_UNIFORM_BLOCKS]={0};
  {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_UNIFORM_LAYOUT);
  for(unsigned i=0;i<p->uniform_count;++i) {
    const PS4GLUniform *u=&p->uniforms[i];
    if(u->sampler_binding || u->block) continue;
    for(unsigned st=0;st<2;++st) if(u->offset[st]>=0) {
      size_t end=(size_t)u->offset[st]+u->width*4;
      if(u->array_length) end+=(u->array_length-1)*u->array_stride[st];
      if(end>PS4GL_UNIFORM_BYTES) return allocation_failure(ctx,"uniform reflection bounds");
      if(end>stage_bytes[st]) stage_bytes[st]=end;
    }
  }
  for(unsigned st=0;st<2;++st) stage_bytes[st]=(stage_bytes[st]+255u)&~(size_t)255u;
  uniform_bytes=stage_bytes[0]+stage_bytes[1];
  for(unsigned b=0;b<p->block_count;++b){block_offsets[b]=uniform_bytes;uniform_bytes+=(p->blocks[b].size+255u)&~255u;}
  if(!uniform_bytes) uniform_bytes=256; /* Sampler-only descriptor owner. */
  }
  if(required){*required=texture_bytes+uniform_bytes;return 1;}
  static unsigned trace_draws;
  if(trace_draws++<120) {fprintf(stderr,"HPL draw p=%u depth=%u/%x blend=%u mask=%u tex",ctx->program,ctx->raster.depth_enabled,ctx->raster.depth_func,ctx->blend.enabled,ctx->raster.color_mask);for(unsigned i=0;i<PS4GL_MAX_SAMPLERS;++i) if(sources[i]) fprintf(stderr," %u:u%d:t%u:%dx%d",i,p->sampler_units[i],sources[i]->name,sources[i]->width,sources[i]->height);fprintf(stderr,"\n");}
  if(texture_bytes+uniform_bytes>PS4GL_UPLOAD_BUDGET-ctx->recording.snapshot_bytes)
    return allocation_failure(ctx,"texture/uniform frame budget");
  unsigned char packed[(2+PS4GL_MAX_UNIFORM_BLOCKS)*PS4GL_UNIFORM_BYTES];
  if(uniform_bytes>sizeof(packed)) return allocation_failure(ctx,"uniform snapshot bounds");
  /* Only this prefix is uploaded. Preserve zero padding and short-block tails
   * without clearing the unused 256 KiB capacity on every draw. */
  {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_UNIFORM_PACK);
  memset(packed,0,uniform_bytes);
  memcpy(packed,p->uniform_data[0],stage_bytes[0]);
  memcpy(packed+stage_bytes[0],p->uniform_data[1],stage_bytes[1]);
  for(unsigned i=0;i<p->uniform_count;++i) {
    const PS4GLUniform *u=&p->uniforms[i];
    if(!strncmp(u->name,"ps4gl_rect_size",15) || !strncmp(u->name,"ps4gl_cube_size",15)) {
      unsigned slot=0;
      if(!ps4glParseSamplerSlot(u->name+15,&slot) || !sources[slot] || u->offset[1]<0) return 0;
      GLfloat dimensions[2]={(GLfloat)sources[slot]->width,(GLfloat)(sources[slot]->height/(!strncmp(u->name,"ps4gl_cube_size",15) ? 6 : 1))};
      memcpy(packed+stage_bytes[0]+u->offset[1],dimensions,sizeof(dimensions));
    }
  }
  for(unsigned b=0;b<p->block_count;++b){
    const PS4GLUniformBlock *block=&p->blocks[b];
    if(block->binding>=PS4GL_UNIFORM_BINDINGS){if(!ctx->error)ctx->error=GL_INVALID_OPERATION;return 0;}
    const PS4GLUniformRange *range=&ctx->uniform_ranges[block->binding];const PS4GLBuffer *buffer=range->object;
    if(!buffer || !buffer->data || buffer->map_data || range->offset>buffer->size){
      static unsigned reports;if(reports++<128)fprintf(stderr,"PS4GL uniform range rejected program=%u block=%u binding=%u needed=%u offset=%zu range=%zu whole=%u buffer=%zu mapped=%u\n",ctx->program,b,block->binding,block->size,range->offset,range->size,range->whole,buffer?buffer->size:0,buffer&&buffer->map_data?1u:0u);
      if(!ctx->error)ctx->error=GL_INVALID_OPERATION;return 0;
    }
    // GLES leaves undersized block backing undefined. Choose bounded zero-tail
    // behaviour: retain supplied bytes, never borrow the next ring-buffer range.
    // packed is already zeroed, including the complete declared block footprint.
    size_t copied=buffer->size-range->offset;
    if(!range->whole && copied>range->size)copied=range->size;
    if(copied>block->size)copied=block->size;
    memcpy(packed+block_offsets[b],buffer->data+range->offset,copied);
  }
  }
  {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_UNIFORM_UPLOAD);
   if(!upload_vertices(ctx,packed,uniform_bytes,0,0)) return 0;}
  PS4GLSnapshot *snap=&ctx->recording.snapshots[ctx->recording.snapshot_count-1];
  VkDescriptorSet set;
  {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_DESCRIPTOR_ALLOC);
  if(take_descriptor_cache(ctx,p->descriptors,snap))set=snap->set;
  else {
  VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,2+PS4GL_MAX_UNIFORM_BLOCKS},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,PS4GL_MAX_SAMPLERS}};
  VkDescriptorPoolCreateInfo ci={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
    .maxSets=1,.poolSizeCount=2,.pPoolSizes=sizes};
  if(vkCreateDescriptorPool(ctx->program_device,&ci,NULL,&snap->pool)!=VK_SUCCESS) goto fail;
  VkDescriptorSetAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
    .descriptorPool=snap->pool,.descriptorSetCount=1,.pSetLayouts=&p->descriptors};
  if(vkAllocateDescriptorSets(ctx->program_device,&ai,&set)!=VK_SUCCESS) goto fail;
  snap->set=set;snap->descriptor_layout=p->descriptors;
  }}
  for(unsigned stage=0;stage<2;++stage) if(p->uniform_stages&(1u<<stage)) {
    VkDescriptorBufferInfo info={snap->buffer,snap->offset+(stage ? stage_bytes[0] : 0),stage_bytes[stage]};
    VkWriteDescriptorSet write={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,
      .dstBinding=stage,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,.pBufferInfo=&info};
    {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_DESCRIPTOR_WRITE);
    vkUpdateDescriptorSets(ctx->program_device,1,&write,0,NULL);}
  }
  for(unsigned b=0;b<p->block_count;++b){
    VkDescriptorBufferInfo info={snap->buffer,snap->offset+block_offsets[b],p->blocks[b].size};
    VkWriteDescriptorSet write={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.dstBinding=PS4GL_NAMED_UBO_BINDING+b,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,.pBufferInfo=&info};
    {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_DESCRIPTOR_WRITE);
    vkUpdateDescriptorSets(ctx->program_device,1,&write,0,NULL);}
  }
  for(unsigned i=0;i<PS4GL_MAX_SAMPLERS;++i) if(sources[i]) {
    if(!texture_snapshot(ctx,sources[i],&snap->textures[i])) goto fail;
    VkDescriptorImageInfo info={snap->textures[i].sampler,snap->textures[i].view,VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet write={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.dstBinding=i+PS4GL_SAMPLER_BINDING,
      .descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,.pImageInfo=&info};
    {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_DESCRIPTOR_WRITE);
    vkUpdateDescriptorSets(ctx->program_device,1,&write,0,NULL);}
  }
  ps4glCommitTextureTransitions(ctx,snap);
  ctx->recording.snapshot_bytes+=texture_bytes;
  {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_DESCRIPTOR_BIND);
  vkCmdBindDescriptorSets(ctx->command,VK_PIPELINE_BIND_POINT_GRAPHICS,p->layout,0,1,&set,0,NULL);}
  return 1;
fail:
  for(unsigned i=0;i<PS4GL_MAX_SAMPLERS;++i) destroy_texture_snapshot(ctx->program_device,&snap->textures[i]);
  if(snap->pool) vkDestroyDescriptorPool(ctx->program_device,snap->pool,NULL);
  /* The page slice is not reused until frame retirement, even on failure. */
  *snap=(PS4GLSnapshot){0}; --ctx->recording.snapshot_count;
  return allocation_failure(ctx,"uniform descriptors or texture snapshot");
}
static VkPipeline select_pipeline(PS4GLContext *ctx, PS4GLProgram *p) {
  VkRenderPass pass=ctx->active_pass ? ctx->active_pass : ctx->program_pass;
  PS4GLRaster raster=ctx->raster, defaults=PS4GL_RASTER_DEFAULT;
  /* Offscreen targets use a negative-height viewport to cancel the imported
   * vertex Y flip; VideoOut does not. Match draw viewport winding here. */
  if(!ctx->active_target)raster.front_clockwise^=1;
  if(!raster.cull_enabled)raster.cull_face=GL_BACK;
  for(unsigned i=0;i<PS4GL_MAX_ATTRIBS;++i)if(p->components[i]&&ctx->attribs[i].divisor)raster.instance_mask|=1u<<i;
  for(unsigned i=0;i<PS4GL_MAX_ATTRIBS;++i)raster.native_vertex_formats[i]=p->components[i]?ps4glNativeVertexFormat(ctx,p,i):VK_FORMAT_UNDEFINED;
  PS4GLTexture* color=ps4glFramebufferTextureObject(ctx);
  if(color)raster.color_mask&=color->rgb_storage?7:ps4glFormatMask(color->internal_format);
  if(!ps4glColorDrawEnabled(ctx))raster.color_mask=0;
  if(ctx->active_color_count>1){
    raster.color_count=ctx->active_color_count;
    unsigned mask=ps4glDrawBufferMask(ctx);
    for(unsigned i=1;i<ctx->active_color_count;++i){
      PS4GLTexture* target=ps4glFramebufferColorObject(ctx,i);
      raster.extra_color_masks[i-1]=(target && (mask&(1u<<i)))?ctx->raster.color_mask & (target->rgb_storage?7:ps4glFormatMask(target->internal_format)):0;
    }
  }
  unsigned aspects=ps4glHasDepthStencil(ctx);
  if(!(aspects&1))raster.depth_enabled=0;
  if(!(aspects&2))raster.stencil_enabled=0;
  if(!ctx->blend.enabled && !memcmp(&raster,&defaults,sizeof(raster)) && pass==ctx->program_pass) return p->pipeline;
  for(unsigned i=0;i<p->variant_count;++i)
    if(p->variants[i].pass==pass && !memcmp(&p->variants[i].raster,&raster,sizeof(raster)) && !memcmp(&p->variants[i].state,&ctx->blend,sizeof(ctx->blend))) return p->variants[i].pipeline;
  if(p->variant_count==PS4GL_BLEND_VARIANTS) {
    if(!ctx->error) ctx->error=GL_OUT_OF_MEMORY;
    return VK_NULL_HANDLE;
  }
  VkPipeline pipeline=VK_NULL_HANDLE;
  VkResult result=create_pipeline(ctx->program_device,pass,p,p->modules,&ctx->blend,&raster,&pipeline);
  if(result!=VK_SUCCESS) {
    if(pipeline) vkDestroyPipeline(ctx->program_device,pipeline,NULL);
    if(!ctx->error) ctx->error=result==VK_ERROR_OUT_OF_HOST_MEMORY || result==VK_ERROR_OUT_OF_DEVICE_MEMORY ? GL_OUT_OF_MEMORY : GL_INVALID_OPERATION;
    return VK_NULL_HANDLE;
  }
  p->variants[p->variant_count++]=(PS4GLBlendVariant){.state=ctx->blend,.raster=raster,.pipeline=pipeline,.pass=pass};
  return pipeline;
}
static int upload_uniforms(PS4GLContext *ctx,const PS4GLProgram *p){return upload_uniforms_impl(ctx,p,NULL);}
static size_t draw_uniform_bytes(PS4GLContext *ctx,const PS4GLProgram *p){
  if(!p->uniform_stages && !p->sampler_mask && !p->block_count)return 0;
  size_t required=0;return upload_uniforms_impl(ctx,p,&required)?required:SIZE_MAX;
}
void ps4glConfigureVertexDevice(VkPhysicalDevice physical, VkDevice device) {
  PS4GLContext *ctx=ps4glCurrentContext();
  if(!ctx) return;
  if(!physical || !device || ctx->command || (ctx->program_device && ctx->program_device!=device) ||
      (ctx->physical && ctx->physical!=physical)) {
    if(!ctx->error) ctx->error=GL_INVALID_OPERATION;
    return;
  }
  ctx->prepare_target=prepare_render_target; ctx->end_target=end_render_target;
  ctx->bind_packed_vertices=bind_packed_vertices;ctx->discard_packed_vertices=discard_packed_vertices;ctx->retire_packed_vertices=retire_packed_vertices;
  ctx->query_command=query_command; ctx->complete_queries=complete_queries; ctx->physical=physical; ctx->copy_texture=copy_texture; ctx->blit_color=blit_color; ctx->program_device=device; ctx->read_pixels=read_pixels; ctx->capture_texture=capture_texture; ctx->upload_vertices=upload_vertices; ctx->map_vertices=map_vertices; ctx->upload_uniforms=upload_uniforms; ctx->draw_uniform_bytes=draw_uniform_bytes; ctx->select_pipeline=select_pipeline; ctx->import_program=ps4glCreateProgramSPIRV;
}
void ps4glRetireRecordingResources(PS4GLContext *ctx,PS4GLRecordingResources *r) {
  if(!ctx || !r) return;
  if(r==&ctx->recording && (ctx->command || ctx->detached_recordings)) { if(!ctx->error) ctx->error=GL_INVALID_OPERATION; return; }
  complete_packed_recording(ctx,r);
  complete_texture_recording(ctx,r);
  complete_target_recording(ctx,r);
  memset(r->texture_frame_heads,0,sizeof(r->texture_frame_heads));
  memset(r->texture_frame_tails,0,sizeof(r->texture_frame_tails));
  memset(r->texture_frame_hints,0,sizeof(r->texture_frame_hints));
  r->texture_frame_indexed=0;
  release_query_recording(ctx,r);
  trim_descriptor_cache(ctx,ctx->descriptor_cache_disabled?0:ctx->descriptor_cache_limit);
  {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_RETIRE_CACHE);retire_texture_cache(ctx,0);trim_texture_cache_budget(ctx);}
  for(unsigned i=0;i<r->snapshot_count;++i) {
    {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_RETIRE_DESCRIPTORS);
     retire_descriptor_snapshot(ctx,&r->snapshots[i]);}
    {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_RETIRE_TEXTURES);
    for(unsigned t=0;t<PS4GL_MAX_SAMPLERS;++t) {
      PS4GLTextureSnapshot *texture=&r->snapshots[i].textures[t];
      /* The enclosing snapshot is cleared below. Only native owners need retirement. */
      if(texture->borrowed_snapshot ||
         !(texture->sampler || texture->image || texture->view || texture->memory)) continue;
      cache_retired_texture(ctx,texture);
      destroy_texture_snapshot(ctx->program_device,texture);
    }
    }
    r->snapshots[i]=(PS4GLSnapshot){0};
  }
  {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_RETIRE_RECORDS);
   ps4glPoolCompletedSnapshots(ctx,r);}
  {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_RETIRE_PAGES);
   retire_upload_pages(ctx,r,ctx->upload_pages_transient);
  }
  r->snapshot_count=0; r->snapshot_bytes=0;
  ++ctx->texture_cache_epoch;
  {PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_RETIRE_TARGETS);collect_targets(ctx,0);}
}

/* Final owner teardown also drops its completed retained pages. */
void ps4glDiscardRecordingResources(PS4GLContext *ctx,PS4GLRecordingResources *r){
  if(!ctx || !r)return;
  if(r==&ctx->recording && (ctx->command || ctx->detached_recordings)){if(!ctx->error)ctx->error=GL_INVALID_OPERATION;return;}
  ps4glRetireRecordingResources(ctx,r);retire_upload_pages(ctx,r,1);
}

/* Legacy serial entrypoint also closes the active frame's profiling window. */
void ps4glReleaseVertexSnapshots(PS4GLContext *ctx) {
  if(!ctx)return;
  if(ctx->command || ctx->detached_recordings){if(!ctx->error)ctx->error=GL_INVALID_OPERATION;return;}
  ps4glRetireRecordingResources(ctx,&ctx->recording);
  ctx->upload_sample_count=0;ctx->upload_sample_frame_bytes=0;ctx->allocation_failure=NULL;
  if(ctx->timing.enabled){
    ctx->texture_profile_builds+=ctx->texture_snapshot_uploads;
    ctx->texture_profile_reuses+=ctx->texture_snapshot_reuses;
  }
  ctx->texture_snapshot_uploads=ctx->texture_snapshot_reuses=0;
}
