#include "ps4gl-glsl.h"
#include <glslang/Include/glslang_c_interface.h>
#include <glslang/Public/resource_limits_c.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "ps4gl-stage-interface.h"
static int initialized;
static int legacy_integer_compatibility;
#include "ps4gl-compiler-worker.h"
void ps4glLegacyIntegerCompatibility(int enabled) { legacy_integer_compatibility=!!enabled; }
static glsl_include_result_t *reject_include(void *ctx, const char *name, const char *from, size_t depth) {
  (void)ctx; (void)name; (void)from; (void)depth; return NULL;
}
int ps4glGLSLInitialize(void) {
  if(!initialized) initialized=glslang_initialize_process();
  return initialized;
}
void ps4glGLSLFinalize(void) {
  compiler_worker_stop();
  if(initialized) glslang_finalize_process();
  initialized=0;
}
static void diagnostic(char *log, size_t capacity, const char *text) {
  if(log && capacity) snprintf(log,capacity,"%s",text ? text : "Shader compilation failed");
}
#include "ps4gl-compile-cache.h"
static uint64_t legacy_preprocesses,compiler_compiles,compiler_links;
void ps4glGLSLGetStats(PS4GLCompilerStats* out){
 if(!out)return;
 #define READ_COUNT(x) __atomic_load_n(&(x),__ATOMIC_RELAXED)
 *out=(PS4GLCompilerStats){READ_COUNT(cache_hits),READ_COUNT(cache_misses),
  READ_COUNT(cache_writes),READ_COUNT(cache_write_errors),READ_COUNT(legacy_preprocesses),
  READ_COUNT(compiler_compiles),READ_COUNT(compiler_links)};
 #undef READ_COUNT
}
static int compile_vulkan_sync(int fragment, const char *source, uint32_t **words,
                          size_t *bytes, char *log, size_t log_capacity) {
  if(words) *words=NULL;
  if(bytes) *bytes=0;
  diagnostic(log,log_capacity,"");
  if(!initialized || !source || !words || !bytes || (fragment!=0 && fragment!=1)) {
    diagnostic(log,log_capacity,"Invalid compiler state or arguments"); return 0;
  }
  size_t length=0;
  while(length<=256u*1024u && source[length]) ++length;
  if(!length || length>256u*1024u) { diagnostic(log,log_capacity,"Shader source size outside 1..262144 bytes"); return 0; }
  if(cache_read(source,fragment,words,bytes,log,log_capacity))return 1;
  CACHE_COUNT(compiler_compiles);
  glslang_input_t input={.language=GLSLANG_SOURCE_GLSL,
    .stage=fragment ? GLSLANG_STAGE_FRAGMENT : GLSLANG_STAGE_VERTEX,
    .client=GLSLANG_CLIENT_VULKAN,.client_version=GLSLANG_TARGET_VULKAN_1_0,
    .target_language=GLSLANG_TARGET_SPV,.target_language_version=GLSLANG_TARGET_SPV_1_0,
    .callbacks={.include_local=reject_include,.include_system=reject_include},
    .code=source,.default_version=450,.default_profile=GLSLANG_CORE_PROFILE,
    .messages=GLSLANG_MSG_SPV_RULES_BIT|GLSLANG_MSG_VULKAN_RULES_BIT,.resource=glslang_default_resource()};
  glslang_shader_t *shader=glslang_shader_create(&input);
  glslang_program_t *program=NULL; int ok=0;
  if(!shader) { diagnostic(log,log_capacity,"Cannot allocate shader"); return 0; }
  if(!glslang_shader_preprocess(shader,&input)) goto shader_error;
  input.code=glslang_shader_get_preprocessed_code(shader);
  if(!glslang_shader_parse(shader,&input)) goto shader_error;
  program=glslang_program_create();
  if(!program) { diagnostic(log,log_capacity,"Cannot allocate program"); goto done; }
  glslang_program_add_shader(program,shader);
  if(!glslang_program_link(program,input.messages)) {
    diagnostic(log,log_capacity,glslang_program_get_info_log(program)); goto done;
  }
  glslang_spv_options_t options={.disable_optimizer=true};
  glslang_program_SPIRV_generate_with_options(program,input.stage,&options);
  size_t count=glslang_program_SPIRV_get_size(program);
  if(count<5 || count>256u*1024u) {
    diagnostic(log,log_capacity,"SPIR-V size outside supported range"); goto done;
  }
  uint32_t *result=malloc(count*sizeof(*result));
  if(!result) { diagnostic(log,log_capacity,"Cannot allocate SPIR-V"); goto done; }
  glslang_program_SPIRV_get(program,result);
  *words=result; *bytes=count*sizeof(*result); ok=1;
  diagnostic(log,log_capacity,glslang_program_SPIRV_get_messages(program));
  goto done;
shader_error:
  diagnostic(log,log_capacity,glslang_shader_get_info_log(shader));
done:
  if(program) glslang_program_delete(program);
  glslang_shader_delete(shader);
  if(ok)cache_write(source,fragment,*words,*bytes,log);
  return ok;
}

int ps4glLinkVulkanGLSL(const char *vertex, const char *fragment,
                       uint32_t **vs, size_t *vs_bytes, uint32_t **fs, size_t *fs_bytes,
                       char *log, size_t capacity) {
  if(vs) *vs=NULL;
  if(fs) *fs=NULL;
  if(vs_bytes) *vs_bytes=0;
  if(fs_bytes) *fs_bytes=0;
  diagnostic(log,capacity,"");
  if(!initialized || !vertex || !fragment || !vs || !fs || !vs_bytes || !fs_bytes || vs==fs || vs_bytes==fs_bytes) {
    diagnostic(log,capacity,"Invalid linker state or arguments"); return 0;
  }
  CACHE_COUNT(compiler_links);
  const char *sources[]={vertex,fragment};
  glslang_shader_t *shaders[2]={NULL,NULL}; glslang_program_t *program=NULL;
  uint32_t *output[2]={NULL,NULL}; size_t sizes[2]={0,0}; int ok=0;
  for(unsigned stage=0;stage<2;++stage) {
    size_t length=0; while(length<=256u*1024u && sources[stage][length]) ++length;
    if(!length || length>256u*1024u) { diagnostic(log,capacity,"Shader source size outside 1..262144 bytes"); goto done; }
    glslang_input_t input={.language=GLSLANG_SOURCE_GLSL,
      .stage=stage ? GLSLANG_STAGE_FRAGMENT : GLSLANG_STAGE_VERTEX,
      .client=GLSLANG_CLIENT_VULKAN,.client_version=GLSLANG_TARGET_VULKAN_1_0,
      .target_language=GLSLANG_TARGET_SPV,.target_language_version=GLSLANG_TARGET_SPV_1_0,
      .code=sources[stage],.default_version=450,.default_profile=GLSLANG_CORE_PROFILE,
      .messages=GLSLANG_MSG_SPV_RULES_BIT|GLSLANG_MSG_VULKAN_RULES_BIT,.resource=glslang_default_resource(),
      .callbacks={.include_local=reject_include,.include_system=reject_include}};
    shaders[stage]=glslang_shader_create(&input);
    if(!shaders[stage]) { diagnostic(log,capacity,"Cannot allocate shader"); goto done; }
    if(!glslang_shader_preprocess(shaders[stage],&input)) {
      diagnostic(log,capacity,glslang_shader_get_info_log(shaders[stage])); goto done;
    }
    input.code=glslang_shader_get_preprocessed_code(shaders[stage]);
    if(!glslang_shader_parse(shaders[stage],&input)) {
      diagnostic(log,capacity,glslang_shader_get_info_log(shaders[stage])); goto done;
    }
  }
  program=glslang_program_create();
  if(!program) { diagnostic(log,capacity,"Cannot allocate program"); goto done; }
  for(unsigned i=0;i<2;++i) glslang_program_add_shader(program,shaders[i]);
  if(!glslang_program_link(program,GLSLANG_MSG_SPV_RULES_BIT|GLSLANG_MSG_VULKAN_RULES_BIT)) {
    diagnostic(log,capacity,glslang_program_get_info_log(program)); goto done;
  }
  for(unsigned i=0;i<2;++i) {
    glslang_spv_options_t options={.disable_optimizer=true};
    glslang_program_SPIRV_generate_with_options(program,i ? GLSLANG_STAGE_FRAGMENT : GLSLANG_STAGE_VERTEX,&options);
    size_t count=glslang_program_SPIRV_get_size(program);
    if(count<5 || count>256u*1024u) { diagnostic(log,capacity,"SPIR-V size outside supported range"); goto done; }
    sizes[i]=count*sizeof(uint32_t); output[i]=malloc(sizes[i]);
    if(!output[i]) { diagnostic(log,capacity,"Cannot allocate SPIR-V"); goto done; }
    glslang_program_SPIRV_get(program,output[i]);
  }
  if(!compatible_stages(output[0],sizes[0],output[1],sizes[1])) {
    diagnostic(log,capacity,"Missing, incompatible or unsupported inter-stage interface (float locations 0..15 required)"); goto done;
  }
  *vs=output[0]; *fs=output[1]; *vs_bytes=sizes[0]; *fs_bytes=sizes[1]; ok=1;
done:
  if(!ok) { free(output[0]); free(output[1]); }
  if(program) glslang_program_delete(program);
  for(unsigned i=0;i<2;++i) if(shaders[i]) glslang_shader_delete(shaders[i]);
  return ok;
}

#include "ps4gl-legacy.inc"
static int compile_legacy_sync(int fragment, const char *source, uint32_t **words, size_t *bytes, char *log, size_t cap) {
  if(words) *words=NULL;
  if(bytes) *bytes=0;
  diagnostic(log,cap,"");
  if(!initialized || !source || !words || !bytes || (fragment!=0 && fragment!=1)) { diagnostic(log,cap,"Invalid legacy compiler arguments"); return 0; }
  const int cache_stage=2+fragment+2*legacy_integer_compatibility;
  if(cache_read(source,cache_stage,words,bytes,log,cap))return 1;
  LegacySource parsed={0}; int ok=0; char *translated=NULL;
  if(legacy_preprocess(fragment,source,&parsed,log,cap)) {
    translated=legacy_rewrite(&parsed,fragment,&parsed,&parsed,NULL,0,log,cap);
    if(translated) ok=compile_vulkan_sync(fragment,translated,words,bytes,log,cap);
  }
  if(ok)cache_write(source,cache_stage,*words,*bytes,log);
  free(translated); free(parsed.text); return ok;
}
int ps4glCompileLegacyGLSL(int fragment,const char*source,uint32_t**words,size_t*bytes,char*log,size_t cap){
 return compiler_submit(compile_legacy_sync,fragment,source,words,bytes,log,cap);
}
/* Length prefixes make the pair and ordered binding list unambiguous. Full
 * inputs, compatibility mode and compiler identity are checked on every hit. */
static char* legacy_cache_key(const char*v,const char*f,const PS4GLAttributeBinding*b,size_t count){
 if(!v||!f||count>PS4GL_MAX_ATTRIBS||(count&&!b))return NULL;
 size_t nv=strnlen(v,65537),nf=strnlen(f,65537);
 if(nv>65536||nf>65536||nv+nf>62000)return NULL;
 char* key=malloc(nv+nf+2048);if(!key)return NULL;
 int n=snprintf(key,nv+nf+2048,"%zu:%s%zu:%s%zu:",nv,v,nf,f,count);
 for(size_t i=0;i<count;++i){
  size_t len=strnlen(b[i].name,sizeof(b[i].name));
  if(len==sizeof(b[i].name)){free(key);return NULL;}
  n+=snprintf(key+n,nv+nf+2048-n,"%zu:%s%u:",len,b[i].name,b[i].index);
 }
 return key;
}
static int link_legacy_sync(const char *vertex,const char *fragment,const PS4GLAttributeBinding *bindings,size_t count,
                      uint32_t **vs,size_t *vb,uint32_t **fs,size_t *fb,char *log,size_t cap){
 if(vs)*vs=NULL;if(fs)*fs=NULL;if(vb)*vb=0;if(fb)*fb=0;diagnostic(log,cap,"");
 if(!initialized||!vertex||!fragment||!vs||!fs||!vb||!fb||vs==fs||vb==fb){diagnostic(log,cap,"Invalid legacy linker arguments");return 0;}
 char*key=legacy_cache_key(vertex,fragment,bindings,count);
 int stage=6+2*legacy_integer_compatibility;
 uint32_t *cv=NULL,*cf=NULL;size_t cbv=0,cbf=0;
 if(key && cache_read(key,stage,&cv,&cbv,log,cap) &&
    cache_read(key,stage+1,&cf,&cbf,log,cap) && compatible_stages(cv,cbv,cf,cbf)){
  *vs=cv;*vb=cbv;*fs=cf;*fb=cbf;free(key);return 1;
 }
 free(cv);free(cf);diagnostic(log,cap,"");
 char *v=NULL,*f=NULL;
 if(!legacy_pair(vertex,fragment,bindings,count,&v,&f,log,cap)){free(key);return 0;}
 int ok=ps4glLinkVulkanGLSL(v,f,vs,vb,fs,fb,log,cap);
 if(ok&&key){cache_write(key,stage,*vs,*vb,log);cache_write(key,stage+1,*fs,*fb,log);}
 free(key);free(v);free(f);return ok;
}
typedef struct LegacyLinkRequest {
    const char *vertex,*fragment;
    const PS4GLAttributeBinding* bindings;
    size_t count;
    uint32_t **vs,**fs;
    size_t *vb,*fb;
    char* log;
    size_t capacity;
    int result;
} LegacyLinkRequest;
static void link_legacy_request(void* data){
    LegacyLinkRequest* request=data;
    request->result=link_legacy_sync(request->vertex,request->fragment,request->bindings,
        request->count,request->vs,request->vb,request->fs,request->fb,
        request->log,request->capacity);
}
int ps4glLinkLegacyGLSL(const char* vertex,const char* fragment,const PS4GLAttributeBinding* bindings,size_t count,
                      uint32_t** vs,size_t* vb,uint32_t** fs,size_t* fb,char* log,size_t cap){
    LegacyLinkRequest request={.vertex=vertex,.fragment=fragment,.bindings=bindings,.count=count,
        .vs=vs,.fs=fs,.vb=vb,.fb=fb,.log=log,.capacity=cap};
    compiler_submit_work(link_legacy_request,&request);
    return request.result;
}
int ps4glLinkBoundVulkanGLSL(const char *v, const char *f, const PS4GLAttributeBinding *bindings, size_t count,
                            uint32_t **vs, size_t *vb, uint32_t **fs, size_t *fb, char *log, size_t cap) {
  /* Explicit GLSL locations take precedence over API bindings. */
  (void)bindings; (void)count; return ps4glLinkVulkanGLSL(v,f,vs,vb,fs,fb,log,cap);
}
