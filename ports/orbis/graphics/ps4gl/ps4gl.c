#include "ps4gl-buffer-memory.h"
#include "ps4gl.h"
#include "../../runtime/resource_event.h"
#include "ps4gl-native-vertex.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
/* Deliberately single-threaded: SDL/thread ownership is a later integration gate. */
static PS4GLContext *current;
static void collect_deleted_renderbuffers(PS4GLContext*);
static PS4GLFramebuffer* framebuffer_name(PS4GLContext*,GLuint);
static int framebuffer_has_texture(PS4GLContext* ctx,GLuint name){
  PS4GLFramebuffer* fb=framebuffer_name(ctx,ctx->framebuffer);if(!fb || !name)return 0;
  for(unsigned i=0;i<PS4GL_MAX_DRAW_BUFFERS;++i)if(fb->colors[i].texture==name)return 1;
  return 0;
}
static void trace_error(GLenum value, int line,const char* function) {
  if(cordial_resource_event){
    uint64_t hash=14695981039346656037ULL;
    for(const char* p=function;*p;++p)hash=(hash^(unsigned char)*p)*1099511628211ULL;
    cordial_resource_event(GL_ERROR_SITE,hash,line,value,NULL,0);
  }
  static unsigned char seen[2048]; if(line>=0 && line<2048 && !seen[line]) {seen[line]=1;fprintf(stderr,"PS4GL error %x line %d\n",value,line);}
  if (current && !current->error) current->error = value;
}
#define error(v) trace_error(v,__LINE__,__func__)
int ps4glInit(PS4GLContext *ctx, GLint width, GLint height) {
  if (!ctx || width <= 0 || height <= 0) return 0;
  memset(ctx, 0, sizeof(*ctx));
  ctx->descriptor_cache_limit=PS4GL_DESCRIPTOR_CACHE_SLOTS;
  ctx->texture_cache_large=1; /* 64 MiB reduces measured repeated in-game uploads. */
  ctx->pack_skip_prefix_zero=1; /* Unreferenced vertex rows need no initialization. */
  ctx->pack_cache_enabled=1; /* Reuse bounded CPU packing; GPU snapshots stay per draw. */
  ctx->blend=(PS4GLBlend){.src_rgb=GL_ONE,.src_alpha=GL_ONE,.equation_rgb=GL_FUNC_ADD,.equation_alpha=GL_FUNC_ADD};
  ctx->depth_write_mask=GL_TRUE; ctx->raster=(PS4GLRaster)PS4GL_RASTER_DEFAULT; ctx->clear_depth=1.f;
  ctx->fixed.color[0]=ctx->fixed.color[1]=ctx->fixed.color[2]=ctx->fixed.color[3]=1.f;
  ctx->fixed.alpha_func=GL_ALWAYS; ctx->fixed.cull_face=GL_BACK; ctx->fixed.front_face=GL_CCW;
  for(unsigned m=0;m<2;++m) for(unsigned i=0;i<4;++i) ctx->fixed.matrix[m][0][i*5]=1.f;
  for(unsigned i=0;i<PS4GL_TEXTURE_UNITS;++i) {
    ctx->fixed.env_mode[i]=ctx->fixed.env_rgb[i]=ctx->fixed.env_alpha[i]=GL_MODULATE;
    for(unsigned a=0;a<3;++a) {
      ctx->fixed.env_source_rgb[i][a]=ctx->fixed.env_source_alpha[i][a]=a==0 ? GL_TEXTURE : a==1 ? GL_PREVIOUS : GL_CONSTANT;
      ctx->fixed.env_operand_rgb[i][a]=a==2 ? GL_SRC_ALPHA : GL_SRC_COLOR;
      ctx->fixed.env_operand_alpha[i][a]=GL_SRC_ALPHA;
    }
  }
  ctx->next_query=1; ctx->next_shader=65536;
  ctx->next_framebuffer=1; ctx->next_renderbuffer=1;
  /* Retention is opt-in until emulator CPU-write tracking costs are resolved. */
  ctx->upload_pages_transient=1;
  /* Lookup hints reduce CPU scans but have not improved measured frame rate. */
  ctx->texture_lookup_scan=1;
  ctx->texture_frame_index=1; /* Bound repeated misses without scanning all prior sampler slots. */
  ctx->pack_unorm8=1;
  ctx->volume_slice_major=1; /* Finish each independent volume slice before the next. */
  ctx->next_vertex_array=1; ctx->next_buffer=1; ctx->next_texture=1; ctx->unpack_alignment=ctx->pack_alignment=4;
  for(unsigned i=0;i<PS4GL_MAX_ATTRIBS;++i) {
    ctx->attribs[i].size=4; ctx->attribs[i].type=GL_FLOAT; ctx->attribs[i].iconstant[3]=1; ctx->attribs[i].constant[3]=1;
  }
  ctx->width=width; ctx->height=height;
  ctx->scissor[2]=ctx->viewport[2]=width;
  ctx->scissor[3]=ctx->viewport[3]=height;
  return 1;
}
PS4GLContext *ps4glCurrentContext(void) { return current; }
void ps4glMakeCurrent(PS4GLContext *ctx) { current=ctx; }
void ps4glBeginPass(VkCommandBuffer command) {
  if (!current) return;
  if (!command || current->command) { error(GL_INVALID_OPERATION); return; }
  current->command=command; current->active_pass=current->program_pass;
}
void ps4glEndPass(void) {
  if(!current) return;
  if(current->managed_frame) { error(GL_INVALID_OPERATION); return; }
  current->command=VK_NULL_HANDLE;
}
static int prepare_target(void) {
  if(current->prepare_target) return current->prepare_target(current);
  if(current->framebuffer) { error(GL_INVALID_OPERATION); return 0; }
  return 1;
}
static int sync_framebuffer_slice(PS4GLContext*);
static void destroy_framebuffer_slice(PS4GLColorAttachment*);
static int end_target(void) {
  if(current && !sync_framebuffer_slice(current)){error(GL_INVALID_OPERATION);return 0;}
  if(current && current->managed_frame && current->end_target) current->end_target(current);
  return 1;
}
GLenum glGetError(void) {
  if (!current) return GL_INVALID_OPERATION;
  GLenum result=current->error; current->error=GL_NO_ERROR; return result;
}
void glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) {
  if (!current) return;
  const GLfloat values[]={r,g,b,a};
  for (unsigned i=0;i<4;++i)
    current->clear[i]=!(values[i]>0) ? 0 : values[i]>1 ? 1 : values[i];
}
static void box(GLint *dst, GLint x, GLint y, GLsizei width, GLsizei height) {
  if (width<0 || height<0) { error(GL_INVALID_VALUE); return; }
  dst[0]=x; dst[1]=y; dst[2]=width; dst[3]=height;
}
void glScissor(GLint x, GLint y, GLsizei width, GLsizei height) {
  if (current) box(current->scissor,x,y,width,height);
}
void glViewport(GLint x, GLint y, GLsizei width, GLsizei height) {
  if (current) box(current->viewport,x,y,width,height);
}
static int blend_factor(GLenum value) {
  return value==GL_ZERO || value==GL_ONE || (value>=GL_SRC_COLOR && value<=GL_ONE_MINUS_DST_COLOR);
}
static int blend_equation(GLenum value) {
  return value==GL_FUNC_ADD || value==GL_FUNC_SUBTRACT || value==GL_FUNC_REVERSE_SUBTRACT || value==GL_MIN || value==GL_MAX;
}
void glBlendFuncSeparate(GLenum sr, GLenum dr, GLenum sa, GLenum da) {
  if(!current) return;
  if(!blend_factor(sr) || !blend_factor(dr) || !blend_factor(sa) || !blend_factor(da)) { error(GL_INVALID_ENUM); return; }
  current->blend.src_rgb=sr; current->blend.dst_rgb=dr; current->blend.src_alpha=sa; current->blend.dst_alpha=da;
}
void glBlendFunc(GLenum source, GLenum destination) { glBlendFuncSeparate(source,destination,source,destination); }
void glBlendEquationSeparate(GLenum rgb, GLenum alpha) {
  if(!current) return;
  if(!blend_equation(rgb) || !blend_equation(alpha)) { error(GL_INVALID_ENUM); return; }
  current->blend.equation_rgb=rgb; current->blend.equation_alpha=alpha;
}
void glBlendEquation(GLenum equation) { glBlendEquationSeparate(equation,equation); }
/* Raster features that are still unavailable in the bounded backend.
 * Disabling these features is supported; enabling them must remain explicit
 * failure until the corresponding rendering behavior is implemented. */
static int fixed_disabled_cap(GLenum cap) {
  return cap==GL_DITHER;
}
void glEnable(GLenum cap) {
  if(current && cap==GL_CULL_FACE){current->raster.cull_enabled=1;return;}
  if(current && (cap==GL_TEXTURE_2D || cap==GL_ALPHA_TEST)) {
    if(current->fixed.active) { error(GL_INVALID_OPERATION); return; }
    if(cap==GL_TEXTURE_2D) current->fixed.texture_enabled[current->active_texture]=1; else current->fixed.alpha_enabled=1; return;
  }
  if(current && cap==GL_DEPTH_TEST) { current->raster.depth_enabled=1; return; }
  if(current && cap==GL_STENCIL_TEST) { current->raster.stencil_enabled=1; return; }
  if(current && cap==GL_POLYGON_OFFSET_FILL) { current->polygon_offset_fill=1; return; }
  if(fixed_disabled_cap(cap)) { error(GL_INVALID_OPERATION); return; }
  if(cap!=GL_SCISSOR_TEST && cap!=GL_BLEND) { error(GL_INVALID_ENUM); return; }
  if(current) { if(cap==GL_BLEND) current->blend.enabled=1; else current->scissor_enabled=GL_TRUE; }
}
void glDisable(GLenum cap) {
  if(current && cap==GL_CULL_FACE){current->raster.cull_enabled=0;return;}
  if(current && (cap==GL_TEXTURE_2D || cap==GL_ALPHA_TEST)) {
    if(current->fixed.active) { error(GL_INVALID_OPERATION); return; }
    if(cap==GL_TEXTURE_2D) current->fixed.texture_enabled[current->active_texture]=0; else current->fixed.alpha_enabled=0; return;
  }
  if(current && cap==GL_DEPTH_TEST) { current->raster.depth_enabled=0; return; }
  if(current && cap==GL_STENCIL_TEST) { current->raster.stencil_enabled=0; return; }
  if(current && cap==GL_POLYGON_OFFSET_FILL) { current->polygon_offset_fill=0; return; }
  if(fixed_disabled_cap(cap)) return;
  if(cap!=GL_SCISSOR_TEST && cap!=GL_BLEND) { error(GL_INVALID_ENUM); return; }
  if(current) { if(cap==GL_BLEND) current->blend.enabled=0; else current->scissor_enabled=GL_FALSE; }
}
GLboolean glIsEnabled(GLenum cap) {
  if(current && cap==GL_CULL_FACE)return current->raster.cull_enabled;
  if(current && cap==GL_TEXTURE_2D) return current->fixed.texture_enabled[current->active_texture];
  if(current && cap==GL_ALPHA_TEST) return current->fixed.alpha_enabled;
  if(current && cap==GL_DEPTH_TEST) return current->raster.depth_enabled;
  if(current && cap==GL_STENCIL_TEST) return current->raster.stencil_enabled;
  if(current && cap==GL_POLYGON_OFFSET_FILL) return current->polygon_offset_fill;
  if(fixed_disabled_cap(cap)) return GL_FALSE;
  if(cap!=GL_SCISSOR_TEST && cap!=GL_BLEND) { error(GL_INVALID_ENUM); return GL_FALSE; }
  return current ? (cap==GL_BLEND ? current->blend.enabled : current->scissor_enabled) : GL_FALSE;
}
/* Depth writes are applied only when the active target owns a depth plane. */
void glDepthMask(GLboolean enabled) {
  if(current) { current->depth_write_mask=enabled ? GL_TRUE : GL_FALSE; current->raster.depth_write=!!enabled; }
}
void glColorMask(GLboolean r,GLboolean g,GLboolean b,GLboolean a) {
  if(current) current->raster.color_mask= (!!r) | (!!g<<1) | (!!b<<2) | (!!a<<3);
}
void glClearDepth(double value) { if(current) current->clear_depth=value>0 ? (value<1 ? (float)value : 1.f) : 0.f; }
void glClearStencil(GLint value) { if(current) current->clear_stencil=value; }
static int compare_func(GLenum f) { return f>=GL_NEVER && f<=GL_ALWAYS; }
void glDepthFunc(GLenum f) { if(!compare_func(f)) { error(GL_INVALID_ENUM); return; } if(current) current->raster.depth_func=f; }
static int stencil_face(GLenum face) { return face==GL_FRONT || face==GL_BACK || face==GL_FRONT_AND_BACK; }
void glStencilFuncSeparate(GLenum face,GLenum f,GLint ref,GLuint mask) {
  if(!stencil_face(face) || !compare_func(f)) { error(GL_INVALID_ENUM); return; }
  if(!current) return;
  unsigned reference=ref<0?0:ref>255?255:(unsigned)ref;
  if(face!=GL_BACK) { current->raster.stencil_func=f; current->raster.stencil_ref=reference; current->raster.stencil_mask=mask&255; }
  if(face!=GL_FRONT) { current->raster.back_stencil_func=f; current->raster.back_stencil_ref=reference; current->raster.back_stencil_mask=mask&255; }
}
void glStencilFunc(GLenum f,GLint ref,GLuint mask) { glStencilFuncSeparate(GL_FRONT_AND_BACK,f,ref,mask); }
static int stencil_op(GLenum op) { return op==GL_KEEP || op==GL_ZERO || op==GL_REPLACE || op==GL_INCR || op==GL_DECR || op==GL_INVERT || op==GL_INCR_WRAP || op==GL_DECR_WRAP; }
void glStencilOpSeparate(GLenum face,GLenum fail,GLenum depth_fail,GLenum pass) {
  if(!stencil_face(face) || !stencil_op(fail) || !stencil_op(depth_fail) || !stencil_op(pass)) { error(GL_INVALID_ENUM); return; }
  if(!current) return;
  if(face!=GL_BACK) { current->raster.stencil_fail=fail; current->raster.stencil_depth_fail=depth_fail; current->raster.stencil_pass=pass; }
  if(face!=GL_FRONT) { current->raster.back_stencil_fail=fail; current->raster.back_stencil_depth_fail=depth_fail; current->raster.back_stencil_pass=pass; }
}
void glStencilOp(GLenum fail,GLenum depth_fail,GLenum pass) { glStencilOpSeparate(GL_FRONT_AND_BACK,fail,depth_fail,pass); }
void glStencilMaskSeparate(GLenum face,GLuint mask) {
  if(!stencil_face(face)) { error(GL_INVALID_ENUM); return; }
  if(!current) return;
  if(face!=GL_BACK) current->raster.stencil_write_mask=mask&255;
  if(face!=GL_FRONT) current->raster.back_stencil_write_mask=mask&255;
}
void glStencilMask(GLuint mask) { glStencilMaskSeparate(GL_FRONT_AND_BACK,mask); }
void glGetBooleanv(GLenum pname, GLboolean *values) {
  if(!current) return;
  if(!values) { error(GL_INVALID_VALUE); return; }
  if(pname==GL_COLOR_WRITEMASK) { for(unsigned i=0;i<4;++i) values[i]=!!(current->raster.color_mask&(1u<<i)); }
  else if(pname==GL_POLYGON_OFFSET_FILL)*values=current->polygon_offset_fill;
  else if(pname==GL_POLYGON_OFFSET_FACTOR)*values=current->polygon_offset_factor!=0;
  else if(pname==GL_POLYGON_OFFSET_UNITS)*values=current->polygon_offset_units!=0;
  else if(pname==GL_CULL_FACE)*values=current->raster.cull_enabled;
  else if(pname==GL_CULL_FACE_MODE)*values=current->raster.cull_face;
  else if(pname==GL_FRONT_FACE)*values=current->fixed.front_face;
  else if(pname==GL_DEPTH_WRITEMASK) *values=current->depth_write_mask;
  else error(GL_INVALID_ENUM);
}
void glGetIntegerv(GLenum pname, GLint *values) {
  if (!current) return;
  if (!values) { error(GL_INVALID_VALUE); return; }
  if (pname==GL_SCISSOR_BOX || pname==GL_VIEWPORT)
    memcpy(values,pname==GL_SCISSOR_BOX ? current->scissor : current->viewport,4*sizeof(GLint));
  else if(pname==GL_POLYGON_OFFSET_FILL)*values=current->polygon_offset_fill;
  else if(pname==GL_POLYGON_OFFSET_FACTOR || pname==GL_POLYGON_OFFSET_UNITS){
    double v=pname==GL_POLYGON_OFFSET_FACTOR?current->polygon_offset_factor:current->polygon_offset_units;
    *values=v!=v?0:v>=INT32_MAX?INT32_MAX:v<=INT32_MIN?INT32_MIN:(GLint)(v+(v<0?-.5:.5));
  }
  else if(pname==GL_DEPTH_WRITEMASK) *values=current->depth_write_mask;
  else if(pname==GL_MATRIX_MODE) *values=current->fixed.matrix_mode ? GL_PROJECTION : GL_MODELVIEW;
  else if(pname==GL_RENDERBUFFER_BINDING) *values=current->renderbuffer;
  else if(pname==GL_MAX_RENDERBUFFER_SIZE) *values=PS4GL_TEXTURE_LIMIT;
  else if(pname==0x0b91) *values=current->clear_stencil;
  else if(pname==GL_MAX_DRAW_BUFFERS || pname==GL_MAX_COLOR_ATTACHMENTS) *values=PS4GL_MAX_DRAW_BUFFERS;
  else if(pname>=GL_DRAW_BUFFER0 && pname<GL_DRAW_BUFFER0+PS4GL_MAX_DRAW_BUFFERS) { unsigned i=pname-GL_DRAW_BUFFER0; *values=(ps4glDrawBufferMask(current)&(1u<<i))?(current->framebuffer?GL_COLOR_ATTACHMENT0+i:GL_BACK):0; }
  else if(pname==GL_READ_FRAMEBUFFER_BINDING) *values=current->read_framebuffer;
  else if(pname==GL_READ_BUFFER){PS4GLFramebuffer* f=framebuffer_name(current,current->read_framebuffer);*values=f?(f->read_buffer<PS4GL_MAX_DRAW_BUFFERS?GL_COLOR_ATTACHMENT0+f->read_buffer:0):(current->default_read_disabled?0:GL_BACK);}
  else if(pname==GL_FRAMEBUFFER_BINDING) *values=current->framebuffer;
  else if(pname==GL_ACTIVE_TEXTURE) *values=GL_TEXTURE0+current->active_texture;
  else if(pname==GL_TEXTURE_BINDING_3D) *values=current->volume_bindings[current->active_texture];
  else if(pname==GL_MAX_3D_TEXTURE_SIZE) *values=PS4GL_VOLUME_LIMIT;
  else if(pname==GL_TEXTURE_BINDING_CUBE_MAP) *values=current->cube_bindings[current->active_texture];
  else if(pname==GL_TEXTURE_BINDING_1D) *values=current->one_dimensional_bindings[current->active_texture];
  else if(pname==GL_TEXTURE_BINDING_RECTANGLE) *values=current->rectangle_bindings[current->active_texture];
  else if(pname==GL_SAMPLER_BINDING) *values=current->sampler_bindings[current->active_texture];
  else if(pname==GL_TEXTURE_BINDING_2D) *values=current->texture_bindings[current->active_texture];
  else if(pname==GL_UNPACK_ALIGNMENT) *values=current->unpack_alignment;
  else if(pname==GL_PACK_ALIGNMENT) *values=current->pack_alignment;
  else if(fixed_disabled_cap(pname)) *values=GL_FALSE;
  else if(pname==GL_COPY_READ_BUFFER_BINDING) *values=current->copy_read_buffer;
  else if(pname==GL_COPY_WRITE_BUFFER_BINDING) *values=current->copy_write_buffer;
  else if(pname==GL_UNIFORM_BUFFER_BINDING) *values=current->uniform_buffer;
  else if(pname==GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT) *values=256;
  else if(pname==GL_MAX_UNIFORM_BUFFER_BINDINGS) *values=PS4GL_UNIFORM_BINDINGS;
  else if(pname==GL_MAX_UNIFORM_BLOCK_SIZE) *values=PS4GL_UNIFORM_BYTES;
  else if(pname==GL_MAX_VERTEX_UNIFORM_BLOCKS||pname==GL_MAX_FRAGMENT_UNIFORM_BLOCKS||pname==GL_MAX_COMBINED_UNIFORM_BLOCKS) *values=PS4GL_MAX_UNIFORM_BLOCKS;
  else if (pname==GL_VERTEX_ARRAY_BINDING) *values=(GLint)current->vertex_array;
  else if (pname==GL_ELEMENT_ARRAY_BUFFER_BINDING) *values=(GLint)current->element_buffer;
  else if (pname==GL_ARRAY_BUFFER_BINDING) *values=(GLint)current->array_buffer;
  else if (pname==GL_CURRENT_PROGRAM) *values=current->program;
  else if(pname==GL_BLEND) *values=current->blend.enabled;
  else if(pname==GL_BLEND_SRC_RGB) *values=current->blend.src_rgb;
  else if(pname==GL_BLEND_DST_RGB) *values=current->blend.dst_rgb;
  else if(pname==GL_BLEND_SRC_ALPHA) *values=current->blend.src_alpha;
  else if(pname==GL_BLEND_DST_ALPHA) *values=current->blend.dst_alpha;
  else if(pname==GL_BLEND_EQUATION_RGB) *values=current->blend.equation_rgb;
  else if(pname==GL_BLEND_EQUATION_ALPHA) *values=current->blend.equation_alpha;
  else if(pname==0x851c) *values=256; /* Largest power-of-two cube face in the bounded atlas. */
  else if(pname==GL_MAX_TEXTURE_SIZE) *values=PS4GL_TEXTURE_LIMIT;
  else if(pname==GL_MAX_VERTEX_ATTRIBS) *values=PS4GL_MAX_ATTRIBS;
  else if(pname==GL_MAX_TEXTURE_IMAGE_UNITS || pname==GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS) *values=PS4GL_MAX_SAMPLERS;
  else if((pname==GL_RED_BITS || pname==GL_GREEN_BITS || pname==GL_BLUE_BITS || pname==GL_ALPHA_BITS) && ps4glFramebufferTextureObject(current) && ps4glFormatMask(ps4glFramebufferTextureObject(current)->internal_format)!=15){
    unsigned bit=pname==GL_RED_BITS?1:pname==GL_GREEN_BITS?2:pname==GL_BLUE_BITS?4:8;
    *values=ps4glFormatMask(ps4glFramebufferTextureObject(current)->internal_format)&bit?8:0;
  }
  else if(pname==GL_ALPHA_BITS && ps4glFramebufferTextureObject(current) && ps4glFramebufferTextureObject(current)->rgb_storage) *values=0;
  else if((pname==GL_RED_BITS || pname==GL_GREEN_BITS || pname==GL_BLUE_BITS || pname==GL_ALPHA_BITS) && ps4glFramebufferTextureObject(current) && ps4glFramebufferTextureObject(current)->internal_format==GL_RGB10_A2) *values=pname==GL_ALPHA_BITS?2:10;
  else if(pname==GL_RED_BITS || pname==GL_GREEN_BITS || pname==GL_BLUE_BITS || pname==GL_ALPHA_BITS) *values=8;
  else if(pname==GL_DEPTH_BITS || pname==GL_STENCIL_BITS) *values=(ps4glHasDepthStencil(current)&(pname==GL_DEPTH_BITS?1:2)) ? (pname==GL_DEPTH_BITS ? 32 : 8) : 0;
  else if(pname==GL_STEREO || pname==GL_SAMPLE_BUFFERS || pname==GL_SAMPLES) *values=0;
  else if(pname==GL_DOUBLEBUFFER) *values=!current->framebuffer;
  else if(pname==GL_DEPTH_TEST) *values=current->raster.depth_enabled;
  else if(pname==GL_STENCIL_TEST) *values=current->raster.stencil_enabled;
  else if (pname==GL_SCISSOR_TEST) *values=current->scissor_enabled;
  else error(GL_INVALID_ENUM);
}
const unsigned char *glGetString(GLenum name) {
  if(!current) return NULL;
  switch(name) {
    case GL_VENDOR:return (const unsigned char *)"ScummVM-PS4";
    case GL_RENDERER:return (const unsigned char *)"OpenGNM Vulkan bridge (experimental)";
    /* A deliberate non-version: do not let engine autodetection infer a full
     * OpenGL 2.x implementation from this diagnostic subset. */
    case GL_VERSION:return (const unsigned char *)"0.0 PS4GL experimental subset";
    case GL_SHADING_LANGUAGE_VERSION:return (const unsigned char *)"1.10 bounded translator";
    /* Color-only RGBA texture FBOs; deliberately not ARB_framebuffer_object. */
    case GL_EXTENSIONS:return (const unsigned char *)"GL_PS4_color_framebuffer";
    default:error(GL_INVALID_ENUM);return NULL;
  }
}
void glPolygonOffset(GLfloat factor,GLfloat units){if(current){current->polygon_offset_factor=factor;current->polygon_offset_units=units;}}
void glGetFloatv(GLenum pname, GLfloat *values) {
  if (!current) return;
  if (!values) { error(GL_INVALID_VALUE); return; }
  if(pname==GL_MODELVIEW_MATRIX || pname==GL_PROJECTION_MATRIX) {
    unsigned mode=pname==GL_PROJECTION_MATRIX; memcpy(values,current->fixed.matrix[mode][current->fixed.top[mode]],16*sizeof(*values));
  }
  else if(pname==GL_POLYGON_OFFSET_FILL)*values=current->polygon_offset_fill;
  else if(pname==GL_POLYGON_OFFSET_FACTOR)*values=current->polygon_offset_factor;
  else if(pname==GL_POLYGON_OFFSET_UNITS)*values=current->polygon_offset_units;
  else if (pname==GL_COLOR_CLEAR_VALUE) memcpy(values,current->clear,sizeof(current->clear));
  else error(GL_INVALID_ENUM);
}
/* Explicit buffer clears reuse the completed native clear path without
 * changing the persistent clear values observed by subsequent glClear calls. */
void glClearBufferfv(GLenum buffer,GLint drawbuffer,const GLfloat* value){
  if(!current)return;
  if(buffer!=0x1800 && buffer!=0x1801){error(GL_INVALID_ENUM);return;}
  if(drawbuffer<0 || drawbuffer>=PS4GL_MAX_DRAW_BUFFERS || (buffer==0x1801 && drawbuffer) || !value){error(GL_INVALID_VALUE);return;}
  if(buffer==0x1800){
    GLfloat saved[4];memcpy(saved,current->clear,sizeof(saved));
    unsigned selection=current->clear_color_selection;current->clear_color_selection=(unsigned)drawbuffer+1;
    glClearColor(value[0],value[1],value[2],value[3]);glClear(GL_COLOR_BUFFER_BIT);current->clear_color_selection=selection;
    memcpy(current->clear,saved,sizeof(saved));
  }else{GLfloat saved=current->clear_depth;glClearDepth(value[0]);glClear(GL_DEPTH_BUFFER_BIT);current->clear_depth=saved;}
}
void glClearBufferiv(GLenum buffer,GLint drawbuffer,const GLint* value){
  if(!current)return;
  if(buffer!=0x1802){error(GL_INVALID_ENUM);return;}
  if(drawbuffer!=0 || !value){error(GL_INVALID_VALUE);return;}
  GLint saved=current->clear_stencil;glClearStencil(*value);glClear(GL_STENCIL_BUFFER_BIT);current->clear_stencil=saved;
}
void glClearBufferfi(GLenum buffer,GLint drawbuffer,GLfloat depth,GLint stencil){
  if(!current)return;
  if(buffer!=0x84f9){error(GL_INVALID_ENUM);return;}
  if(drawbuffer!=0){error(GL_INVALID_VALUE);return;}
  GLfloat saved_depth=current->clear_depth;GLint saved_stencil=current->clear_stencil;
  glClearDepth(depth);glClearStencil(stencil);glClear(GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);
  current->clear_depth=saved_depth;current->clear_stencil=saved_stencil;
}
void glClear(GLbitfield mask) {
  if (!current) return;
  if (mask & ~(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT)) {
    error(GL_INVALID_VALUE); return;
  }
  unsigned aspects=ps4glHasDepthStencil(current);
  if(!(aspects&1) || !current->depth_write_mask)mask&=~GL_DEPTH_BUFFER_BIT;
  if(!(aspects&2) || !current->raster.stencil_write_mask)mask&=~GL_STENCIL_BUFFER_BIT;
  else if((mask&GL_STENCIL_BUFFER_BIT) && current->raster.stencil_write_mask!=255){error(GL_INVALID_OPERATION);return;}
  unsigned enabled=ps4glDrawBufferMask(current);
  if(current->clear_color_selection)enabled&=1u<<(current->clear_color_selection-1);
  if(mask&GL_COLOR_BUFFER_BIT){
    for(unsigned i=0;i<PS4GL_MAX_DRAW_BUFFERS;++i)if(enabled&(1u<<i)){
      PS4GLTexture* color=ps4glFramebufferColorObject(current,i);
      if(current->framebuffer && !color){enabled&=~(1u<<i);continue;}
      unsigned present=color?(color->rgb_storage?7:ps4glFormatMask(color->internal_format)):15;
      unsigned selected=current->raster.color_mask&present;
      if(!selected)enabled&=~(1u<<i);
      else if(selected!=present){error(GL_INVALID_OPERATION);return;}
    }
    if(!enabled)mask&=~GL_COLOR_BUFFER_BIT;
  }
  if(!mask) return;
  if (!current->command && current->begin_frame && !current->begin_frame(current)) { error(GL_INVALID_OPERATION); return; }
  if (!current->command) { error(GL_INVALID_OPERATION); return; }
  /* A complete color clear overwrites every texel. A new offscreen target
   * can skip importing its CPU shadow only for this operation. */
  current->discard_target_contents=(mask&GL_COLOR_BUFFER_BIT) && !current->scissor_enabled;
  int prepared=prepare_target(); current->discard_target_contents=GL_FALSE;
  if(!prepared) return;
  int64_t x0=0,y0=0,x1=current->width,y1=current->height;
  if (current->scissor_enabled) {
    x0=current->scissor[0]; y0=current->scissor[1];
    x1=x0+(int64_t)current->scissor[2]; y1=y0+(int64_t)current->scissor[3];
    if(x0<0) x0=0;
    if(y0<0) y0=0;
    if(x1>current->width) x1=current->width;
    if(y1>current->height) y1=current->height;
  }
  if(x1<=x0 || y1<=y0) return;
  VkClearAttachment clear={.aspectMask=VK_IMAGE_ASPECT_COLOR_BIT,.colorAttachment=0};
  /* GL is bottom-left; the native attachment's rows are top-left. */
  VkClearRect rect={{{(int32_t)x0,(int32_t)(current->active_target ? y0 : current->height-y1)},
                    {(uint32_t)(x1-x0),(uint32_t)(y1-y0)}},0,1};
  if(mask&GL_COLOR_BUFFER_BIT)for(unsigned i=0;i<PS4GL_MAX_DRAW_BUFFERS;++i)if(enabled&(1u<<i)){
    PS4GLTexture* color=ps4glFramebufferColorObject(current,i);
    unsigned present=color?(color->rgb_storage?7:ps4glFormatMask(color->internal_format)):15;
    clear.colorAttachment=i;memcpy(clear.clearValue.color.float32,current->clear,sizeof(current->clear));
    if(!(present&2))clear.clearValue.color.float32[1]=0;
    if(!(present&4))clear.clearValue.color.float32[2]=0;
    if(!(present&8))clear.clearValue.color.float32[3]=1;
    vkCmdClearAttachments(current->command,1,&clear,1,&rect);
  }
  clear.aspectMask=((mask&GL_DEPTH_BUFFER_BIT)?VK_IMAGE_ASPECT_DEPTH_BIT:0)|((mask&GL_STENCIL_BUFFER_BIT)?VK_IMAGE_ASPECT_STENCIL_BIT:0);
  clear.clearValue.depthStencil.depth=current->clear_depth;
  clear.clearValue.depthStencil.stencil=(unsigned)current->clear_stencil&255;
  if(clear.aspectMask) vkCmdClearAttachments(current->command,1,&clear,1,&rect);
}
static PS4GLBuffer *find_buffer(PS4GLContext *ctx, GLuint name) {
  if(!name) return NULL;
  _Static_assert(PS4GL_MAX_BUFFERS<=UINT16_MAX,"slot hint width");
  uint16_t *slot=&ctx->buffer_slots[name%PS4GL_MAX_BUFFERS];
  PS4GLBuffer *candidate=&ctx->buffers[*slot];
  if(candidate->name==name && !candidate->deleted)return candidate;
  for(unsigned i=0;i<PS4GL_MAX_BUFFERS;++i) if(ctx->buffers[i].name==name && !ctx->buffers[i].deleted) {
    *slot=(uint16_t)i;
    return &ctx->buffers[i];
  }
  return NULL;
}
static void invalidate_packed_buffer(PS4GLContext *,const PS4GLBuffer *);
static void write_buffer_range(PS4GLContext *ctx,PS4GLBuffer *buffer,size_t offset,const void *source,size_t size){
  void *destination=buffer->data+offset;
  buffer->index_generation=0;
  invalidate_packed_buffer(ctx,buffer);
  memcpy(destination,source,size);
}
#include "ps4gl-map-staging.inc"
static void end_buffer_mapping(PS4GLContext *ctx,PS4GLBuffer *b,int commit){
  PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_BUFFER_UNMAP);
  if(b->map_data && commit && (b->map_access&GL_MAP_WRITE_BIT) && !(b->map_access&GL_MAP_FLUSH_EXPLICIT_BIT)) {
    write_buffer_range(ctx,b,b->map_offset,b->map_data,b->map_length);
  }
  return_map_staging(ctx,b->map_data,b->map_capacity);b->map_data=NULL;b->map_offset=b->map_length=b->map_capacity=0;b->map_access=0;
}
#include "ps4gl-vao.inc"
void glGenBuffers(GLsizei n, GLuint *names) {
  if(!current) return;
  if(n<0 || (n && !names)) { error(GL_INVALID_VALUE); return; }
  unsigned free_slots=0;
  for(unsigned i=0;i<PS4GL_MAX_BUFFERS;++i) free_slots+=!current->buffers[i].name;
  if((unsigned)n>free_slots) { fprintf(stderr,"PS4GL buffer record limit: requested=%d available=%u limit=%u\n",n,free_slots,(unsigned)PS4GL_MAX_BUFFERS); error(GL_OUT_OF_MEMORY); return; }
  for(GLsizei j=0;j<n;++j) {
    while(current->next_buffer && find_buffer(current,current->next_buffer)) ++current->next_buffer;
    if(!current->next_buffer) { error(GL_OUT_OF_MEMORY); return; }
    for(unsigned i=0;i<PS4GL_MAX_BUFFERS;++i) if(!current->buffers[i].name) {
      names[j]=current->buffers[i].name=current->next_buffer++;
      current->buffers[i].usage=GL_STATIC_DRAW;
      break;
    }
  }
}
void glBindBuffer(GLenum target, GLuint name) {
  if(!current) return;
  if(target!=GL_ARRAY_BUFFER && target!=GL_ELEMENT_ARRAY_BUFFER && target!=GL_UNIFORM_BUFFER && target!=GL_COPY_READ_BUFFER && target!=GL_COPY_WRITE_BUFFER) { error(GL_INVALID_ENUM); return; }
  if(name) {
    PS4GLBuffer *b=find_buffer(current,name);
    if(!b) for(unsigned i=0;i<PS4GL_MAX_BUFFERS;++i) if(!current->buffers[i].name) {
      b=&current->buffers[i]; b->name=name; b->usage=GL_STATIC_DRAW; break;
    }
    if(!b) { error(GL_OUT_OF_MEMORY); return; }
    b->created=GL_TRUE;
  }
  if(target==GL_COPY_READ_BUFFER) current->copy_read_buffer=name;
  else if(target==GL_COPY_WRITE_BUFFER) current->copy_write_buffer=name;
  else if(target==GL_UNIFORM_BUFFER) current->uniform_buffer=name;
  else if(target==GL_ARRAY_BUFFER) current->array_buffer=name;
  else {current->element_buffer=name;current->element_object=find_buffer(current,name);}
}
GLboolean glIsBuffer(GLuint name) {
  PS4GLBuffer *b=current ? find_buffer(current,name) : NULL;
  return b && b->created;
}
void glDeleteBuffers(GLsizei n, const GLuint *names) {
  if(!current) return;
  if(n<0 || (n && !names)) { error(GL_INVALID_VALUE); return; }
  for(GLsizei j=0;j<n;++j) {
    PS4GLBuffer *b=find_buffer(current,names[j]);
    if(!b) continue;
    if(current->copy_read_buffer==names[j])current->copy_read_buffer=0;
    if(current->copy_write_buffer==names[j])current->copy_write_buffer=0;
    if(current->uniform_buffer==names[j])current->uniform_buffer=0;
    for(unsigned u=0;u<PS4GL_UNIFORM_BINDINGS;++u)if(current->uniform_ranges[u].object==b)current->uniform_ranges[u]=(PS4GLUniformRange){0};
    if(current->array_buffer==names[j]) current->array_buffer=0;
    if(current->element_object==b) {current->element_buffer=0;current->element_object=NULL;}
    for(unsigned a=0;a<PS4GL_MAX_ATTRIBS;++a)
      if(current->attribs[a].object==b) {current->attribs[a].buffer=0;current->attribs[a].object=NULL;}
    end_buffer_mapping(current,b,1);
    b->deleted=GL_TRUE;
    ++current->deleted_buffer_count;
    collect_buffer(current,b);
  }
}
static PS4GLBuffer *bound_buffer(GLenum target) {
  if(target!=GL_ARRAY_BUFFER && target!=GL_ELEMENT_ARRAY_BUFFER && target!=GL_UNIFORM_BUFFER && target!=GL_COPY_READ_BUFFER && target!=GL_COPY_WRITE_BUFFER) { error(GL_INVALID_ENUM); return NULL; }
  PS4GLBuffer *b=target==GL_COPY_READ_BUFFER ? find_buffer(current,current->copy_read_buffer) : target==GL_COPY_WRITE_BUFFER ? find_buffer(current,current->copy_write_buffer) : target==GL_UNIFORM_BUFFER ? find_buffer(current,current->uniform_buffer) : target==GL_ARRAY_BUFFER ? find_buffer(current,current->array_buffer) : current->element_object;
  if(!b || !b->created) { error(GL_INVALID_OPERATION); return NULL; }
  return b;
}
#include "ps4gl-map.inc"
void glBufferData(GLenum target, GLsizeiptr size, const void *data, GLenum usage) {
  if(!current) return;
  PS4GLBuffer *b=bound_buffer(target); if(!b) return;
  if(size<0) { error(GL_INVALID_VALUE); return; }
  if(!((usage>=GL_STREAM_DRAW && usage<=GL_STREAM_COPY) || (usage>=GL_STATIC_DRAW && usage<=GL_STATIC_COPY) || (usage>=GL_DYNAMIC_DRAW && usage<=GL_DYNAMIC_COPY))) { error(GL_INVALID_ENUM); return; }
  if((size_t)size>PS4GL_MAX_BUFFER_BYTES) { error(GL_OUT_OF_MEMORY); return; }
  unsigned char *copy=size ? ps4glBufferAlloc((size_t)size) : NULL;
  if(size && !copy) { error(GL_OUT_OF_MEMORY); return; }
  if(size) { if(data) memcpy(copy,data,(size_t)size); else memset(copy,0,(size_t)size); }
  end_buffer_mapping(current,b,0);
  b->index_generation=0;
  invalidate_packed_buffer(current,b);
  ps4glBufferFree(b->data); b->data=copy; b->size=(size_t)size; b->usage=usage;
}
void glBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void *data) {
  if(!current) return;
  PS4GLBuffer *b=bound_buffer(target); if(!b) return;
  if(b->map_data){error(GL_INVALID_OPERATION);return;}
  if(offset<0 || size<0 || (size && !data) || (size_t)offset>b->size ||
     (size_t)size>b->size-(size_t)offset) { error(GL_INVALID_VALUE); return; }
  if(size)write_buffer_range(current,b,(size_t)offset,data,(size_t)size);
}
void glCopyBufferSubData(GLenum read_target,GLenum write_target,GLintptr read_offset,GLintptr write_offset,GLsizeiptr size){
  if(!current)return;
  PS4GLBuffer *source=bound_buffer(read_target);if(!source)return;
  PS4GLBuffer *destination=bound_buffer(write_target);if(!destination)return;
  if(source->map_data || destination->map_data){error(GL_INVALID_OPERATION);return;}
  if(read_offset<0 || write_offset<0 || size<0 || (size_t)read_offset>source->size ||
     (size_t)write_offset>destination->size || (size_t)size>source->size-(size_t)read_offset ||
     (size_t)size>destination->size-(size_t)write_offset){error(GL_INVALID_VALUE);return;}
  // Check half-open intervals only after validating both bounds without addition overflow.
  if(source==destination && size && (size_t)read_offset<(size_t)write_offset+(size_t)size &&
     (size_t)write_offset<(size_t)read_offset+(size_t)size){error(GL_INVALID_VALUE);return;}
  if(size)write_buffer_range(current,destination,(size_t)write_offset,source->data+(size_t)read_offset,(size_t)size);
}
static int buffer_parameter(PS4GLBuffer *b,GLenum pname,int64_t *value){
  switch(pname){
  case GL_BUFFER_SIZE:*value=(int64_t)b->size;break;
  case GL_BUFFER_USAGE:*value=b->usage;break;
  case GL_BUFFER_MAPPED:*value=b->map_data!=NULL;break;
  case GL_BUFFER_ACCESS_FLAGS:*value=b->map_access;break;
  case GL_BUFFER_MAP_OFFSET:*value=(int64_t)b->map_offset;break;
  case GL_BUFFER_MAP_LENGTH:*value=(int64_t)b->map_length;break;
  default:error(GL_INVALID_ENUM);return 0;
  }return 1;
}
void glGetBufferParameteri64v(GLenum target,GLenum pname,int64_t *value){
  if(!current)return;PS4GLBuffer *b=bound_buffer(target);if(!b)return;
  if(!value){error(GL_INVALID_VALUE);return;}buffer_parameter(b,pname,value);
}
void glGetBufferParameteriv(GLenum target,GLenum pname,GLint *value){
  if(!current)return;PS4GLBuffer *b=bound_buffer(target);if(!b)return;
  if(!value){error(GL_INVALID_VALUE);return;}
  int64_t v;if(buffer_parameter(b,pname,&v))*value=v>INT32_MAX?INT32_MAX:(GLint)v;
}
static unsigned integer_width(GLenum);
void glVertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized,
                           GLsizei stride, const void *pointer) {
  if(!current) return;
  if(index>=PS4GL_MAX_ATTRIBS || size<1 || size>4 || stride<0) { error(GL_INVALID_VALUE); return; }
  if(type!=GL_FLOAT && !integer_width(type)) { error(GL_INVALID_ENUM); return; }
  if(!current->array_buffer) { error(GL_INVALID_OPERATION); return; }
  PS4GLAttrib *a=&current->attribs[index];
  a->buffer=current->array_buffer; a->object=find_buffer(current,current->array_buffer); a->size=size; a->stride=stride;
  a->offset=(uintptr_t)pointer; a->type=type; a->integer=GL_FALSE;a->normalized=!!normalized;
}
static void constant_attrib(GLuint index, const GLfloat *value, unsigned size) {
  if(!current) return;
  if(index>=PS4GL_MAX_ATTRIBS || !value) { error(GL_INVALID_VALUE); return; }
  GLfloat copy[4]={0,0,0,1};
  memcpy(copy,value,size*sizeof(*value));
  memcpy(current->attribs[index].constant,copy,sizeof(copy));
}
void glVertexAttrib1f(GLuint index,GLfloat x){constant_attrib(index,&x,1);}
void glVertexAttrib1fv(GLuint index,const GLfloat *v){constant_attrib(index,v,1);}
void glVertexAttrib2f(GLuint index,GLfloat x,GLfloat y){const GLfloat v[]={x,y};constant_attrib(index,v,2);}
void glVertexAttrib3f(GLuint index,GLfloat x,GLfloat y,GLfloat z){const GLfloat v[]={x,y,z};constant_attrib(index,v,3);}
void glVertexAttrib4f(GLuint index,GLfloat x,GLfloat y,GLfloat z,GLfloat w){const GLfloat v[]={x,y,z,w};constant_attrib(index,v,4);}
void glVertexAttrib2fv(GLuint index, const GLfloat *value) { constant_attrib(index,value,2); }
void glVertexAttrib3fv(GLuint index, const GLfloat *value) { constant_attrib(index,value,3); }
void glVertexAttrib4fv(GLuint index, const GLfloat *value) { constant_attrib(index,value,4); }
void glEnableVertexAttribArray(GLuint index) {
  if(!current) return;
  if(index>=PS4GL_MAX_ATTRIBS) { error(GL_INVALID_VALUE); return; }
  current->attribs[index].enabled=GL_TRUE;
}
void glDisableVertexAttribArray(GLuint index) {
  if(!current) return;
  if(index>=PS4GL_MAX_ATTRIBS) { error(GL_INVALID_VALUE); return; }
  current->attribs[index].enabled=GL_FALSE;
}
static unsigned integer_width(GLenum type){
  switch(type){case GL_BYTE:case GL_UNSIGNED_BYTE:return 1;case GL_SHORT:case GL_UNSIGNED_SHORT:return 2;case GL_INT:case GL_UNSIGNED_INT:return 4;default:return 0;}
}
void glVertexAttribIPointer(GLuint index,GLint size,GLenum type,GLsizei stride,const void* pointer){
  if(!current)return;
  if(index>=PS4GL_MAX_ATTRIBS||size<1||size>4||stride<0){error(GL_INVALID_VALUE);return;}
  if(!integer_width(type)){error(GL_INVALID_ENUM);return;}
  if(!current->array_buffer){error(GL_INVALID_OPERATION);return;}
  PS4GLAttrib* a=&current->attribs[index];a->buffer=current->array_buffer; a->object=find_buffer(current,current->array_buffer);a->size=size;
  a->stride=stride;a->offset=(uintptr_t)pointer;a->type=type;a->integer=GL_TRUE;a->normalized=GL_FALSE;
}
static void integer_constant(GLuint index,const void* values){
  if(!current)return;
  if(index>=PS4GL_MAX_ATTRIBS||!values){error(GL_INVALID_VALUE);return;}
  memcpy(current->attribs[index].iconstant,values,16);
}
void glVertexAttribI4iv(GLuint index,const GLint* values){integer_constant(index,values);}
void glVertexAttribI4uiv(GLuint index,const GLuint* values){integer_constant(index,values);}
void glVertexAttribI4i(GLuint index,GLint x,GLint y,GLint z,GLint w){GLint v[]={x,y,z,w};integer_constant(index,v);}
void glVertexAttribI4ui(GLuint index,GLuint x,GLuint y,GLuint z,GLuint w){GLuint v[]={x,y,z,w};integer_constant(index,v);}
static uint32_t integer_component(const unsigned char* source,GLenum type){
  // memcpy also handles intentionally unaligned Android buffer offsets.
  switch(type){
  case GL_BYTE:{int8_t v;memcpy(&v,source,1);return (uint32_t)(int32_t)v;}
  case GL_UNSIGNED_BYTE:{uint8_t v;memcpy(&v,source,1);return v;}
  case GL_SHORT:{int16_t v;memcpy(&v,source,2);return (uint32_t)(int32_t)v;}
  case GL_UNSIGNED_SHORT:{uint16_t v;memcpy(&v,source,2);return v;}
  default:{uint32_t v;memcpy(&v,source,4);return v;}
  }
}
static int validate_instances(PS4GLContext *ctx, const PS4GLProgram *p, GLsizei count, GLsizei instances) {
  if(!ctx || !p || count<0) return 0;
  if(!count||!instances)return 1;
  /* Validate every source range and input kind before touching output. */
  for(unsigned i=0;i<PS4GL_MAX_ATTRIBS;++i) if(p->components[i] && ctx->attribs[i].enabled && count) {
    PS4GLAttrib *a=&ctx->attribs[i]; PS4GLBuffer *b=a->object;
    int integer=p->input_types[i]==GL_INT||p->input_types[i]==GL_UNSIGNED_INT;
    unsigned component=a->type==GL_FLOAT?4:integer_width(a->type);
    size_t width=(size_t)a->size*component, stride=a->stride ? (size_t)a->stride : width;
    size_t source_count=a->divisor?((size_t)instances-1)/a->divisor+1:(size_t)count;
    if(integer!=!!a->integer || !component || !b || !b->created || b->map_data || a->offset>b->size || width>b->size-a->offset ||
       (source_count-1)>(b->size-a->offset-width)/stride) {
      static unsigned reports;
      if(reports++<128)fprintf(stderr,"PS4GL vertex source rejected program=%u attribute=%u expected=%x integer=%u type=%x count=%zu stride=%zu width=%zu offset=%zu buffer_size=%zu mapped=%u\n",ctx->program,i,p->input_types[i],a->integer,a->type,source_count,stride,width,a->offset,b?b->size:0,b&&b->map_data?1u:0u);
      if(!ctx->error) ctx->error=GL_INVALID_OPERATION;
      return 0;
    }
  }
  return 1;
}
/* Diagnostic only: exact comparison of immutable mapped payloads, bounded to
 * 64 entries and 16 MiB of hashing per submission. No payload/hash is logged. */
static void observe_upload(PS4GLContext *ctx,const void *data,size_t bytes,size_t vertex_bytes,GLenum type){
  if(!ctx->timing.enabled||!ctx->map_vertices)return;
  PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_UPLOAD_PROBE);
  ++ctx->upload_probe_draws;ctx->upload_probe_bytes+=bytes;
  if(bytes>16u*1024u*1024u-ctx->upload_sample_frame_bytes)return;
  ctx->upload_sample_frame_bytes+=bytes;++ctx->upload_probe_checked;ctx->upload_probe_checked_bytes+=bytes;
  uint64_t hash=1469598103934665603ull;const unsigned char *p=data;size_t n=bytes;
  while(n>=8){uint64_t word;memcpy(&word,p,8);hash=(hash^word)*1099511628211ull;p+=8;n-=8;}
  while(n--){hash=(hash^*p++)*1099511628211ull;}
  for(unsigned i=0;i<ctx->upload_sample_count;++i){
    if(ctx->upload_samples[i].bytes==bytes&&ctx->upload_samples[i].vertex_bytes==vertex_bytes&&ctx->upload_samples[i].type==type&&ctx->upload_samples[i].hash==hash&&!memcmp(ctx->upload_samples[i].data,data,bytes)){
      ++ctx->upload_probe_matches;ctx->upload_probe_match_bytes+=bytes;return;
    }
  }
  if(ctx->upload_sample_count<64){unsigned i=ctx->upload_sample_count++;
    ctx->upload_samples[i].data=data;ctx->upload_samples[i].bytes=bytes;ctx->upload_samples[i].vertex_bytes=vertex_bytes;ctx->upload_samples[i].type=type;ctx->upload_samples[i].hash=hash;}
}
/* Fixed-width memcpy keeps unaligned Android sources legal and lets the
 * compiler emit direct loads/stores without per-component type dispatch. */
static void pack_exact_attribute(unsigned char *out, size_t out_stride,
    const unsigned char *in, size_t in_stride, GLsizei rows, unsigned bytes) {
#define COPY_ROWS(N) do { for(GLsizei v=0;v<rows;++v) { memcpy(out,in,N); out+=out_stride;in+=in_stride; } } while(0)
  switch(bytes) { case 4:COPY_ROWS(4);break;case 8:COPY_ROWS(8);break;
    case 12:COPY_ROWS(12);break;case 16:COPY_ROWS(16);break; }
#undef COPY_ROWS
}
/* Native fetch still needs immutable padded rows. Specialise both copies once
 * per attribute: variable memcpy sizes emitted two libc calls for every vertex. */
static void pack_native_attribute(unsigned char *out,size_t out_stride,
    const unsigned char *in,size_t in_stride,GLsizei vertices,GLsizei rows,
    unsigned components,unsigned component){
#define NATIVE_ROWS(N,M) do { \
  for(GLsizei v=0;v<vertices;++v){uint32_t raw[4]={0};memcpy(raw,in,N);memcpy(out,raw,M);out+=out_stride;in+=in_stride;} \
  for(GLsizei v=vertices;v<rows;++v){uint32_t raw[4]={0};memcpy(out,raw,M);out+=out_stride;} \
} while(0)
  switch(component*8+components){
    case 9:NATIVE_ROWS(1,4);break;case 10:NATIVE_ROWS(2,8);break;
    case 11:NATIVE_ROWS(3,12);break;case 12:NATIVE_ROWS(4,16);break;
    case 17:NATIVE_ROWS(2,4);break;case 18:NATIVE_ROWS(4,8);break;
    case 19:NATIVE_ROWS(6,12);break;case 20:NATIVE_ROWS(8,16);break;
  }
#undef NATIVE_ROWS
}
/* Same double division and final float rounding as the generic GL path. */
static const GLfloat unorm8_values[256]={
  (GLfloat)(0.0/255.0),(GLfloat)(1.0/255.0),(GLfloat)(2.0/255.0),(GLfloat)(3.0/255.0),(GLfloat)(4.0/255.0),(GLfloat)(5.0/255.0),(GLfloat)(6.0/255.0),(GLfloat)(7.0/255.0),
  (GLfloat)(8.0/255.0),(GLfloat)(9.0/255.0),(GLfloat)(10.0/255.0),(GLfloat)(11.0/255.0),(GLfloat)(12.0/255.0),(GLfloat)(13.0/255.0),(GLfloat)(14.0/255.0),(GLfloat)(15.0/255.0),
  (GLfloat)(16.0/255.0),(GLfloat)(17.0/255.0),(GLfloat)(18.0/255.0),(GLfloat)(19.0/255.0),(GLfloat)(20.0/255.0),(GLfloat)(21.0/255.0),(GLfloat)(22.0/255.0),(GLfloat)(23.0/255.0),
  (GLfloat)(24.0/255.0),(GLfloat)(25.0/255.0),(GLfloat)(26.0/255.0),(GLfloat)(27.0/255.0),(GLfloat)(28.0/255.0),(GLfloat)(29.0/255.0),(GLfloat)(30.0/255.0),(GLfloat)(31.0/255.0),
  (GLfloat)(32.0/255.0),(GLfloat)(33.0/255.0),(GLfloat)(34.0/255.0),(GLfloat)(35.0/255.0),(GLfloat)(36.0/255.0),(GLfloat)(37.0/255.0),(GLfloat)(38.0/255.0),(GLfloat)(39.0/255.0),
  (GLfloat)(40.0/255.0),(GLfloat)(41.0/255.0),(GLfloat)(42.0/255.0),(GLfloat)(43.0/255.0),(GLfloat)(44.0/255.0),(GLfloat)(45.0/255.0),(GLfloat)(46.0/255.0),(GLfloat)(47.0/255.0),
  (GLfloat)(48.0/255.0),(GLfloat)(49.0/255.0),(GLfloat)(50.0/255.0),(GLfloat)(51.0/255.0),(GLfloat)(52.0/255.0),(GLfloat)(53.0/255.0),(GLfloat)(54.0/255.0),(GLfloat)(55.0/255.0),
  (GLfloat)(56.0/255.0),(GLfloat)(57.0/255.0),(GLfloat)(58.0/255.0),(GLfloat)(59.0/255.0),(GLfloat)(60.0/255.0),(GLfloat)(61.0/255.0),(GLfloat)(62.0/255.0),(GLfloat)(63.0/255.0),
  (GLfloat)(64.0/255.0),(GLfloat)(65.0/255.0),(GLfloat)(66.0/255.0),(GLfloat)(67.0/255.0),(GLfloat)(68.0/255.0),(GLfloat)(69.0/255.0),(GLfloat)(70.0/255.0),(GLfloat)(71.0/255.0),
  (GLfloat)(72.0/255.0),(GLfloat)(73.0/255.0),(GLfloat)(74.0/255.0),(GLfloat)(75.0/255.0),(GLfloat)(76.0/255.0),(GLfloat)(77.0/255.0),(GLfloat)(78.0/255.0),(GLfloat)(79.0/255.0),
  (GLfloat)(80.0/255.0),(GLfloat)(81.0/255.0),(GLfloat)(82.0/255.0),(GLfloat)(83.0/255.0),(GLfloat)(84.0/255.0),(GLfloat)(85.0/255.0),(GLfloat)(86.0/255.0),(GLfloat)(87.0/255.0),
  (GLfloat)(88.0/255.0),(GLfloat)(89.0/255.0),(GLfloat)(90.0/255.0),(GLfloat)(91.0/255.0),(GLfloat)(92.0/255.0),(GLfloat)(93.0/255.0),(GLfloat)(94.0/255.0),(GLfloat)(95.0/255.0),
  (GLfloat)(96.0/255.0),(GLfloat)(97.0/255.0),(GLfloat)(98.0/255.0),(GLfloat)(99.0/255.0),(GLfloat)(100.0/255.0),(GLfloat)(101.0/255.0),(GLfloat)(102.0/255.0),(GLfloat)(103.0/255.0),
  (GLfloat)(104.0/255.0),(GLfloat)(105.0/255.0),(GLfloat)(106.0/255.0),(GLfloat)(107.0/255.0),(GLfloat)(108.0/255.0),(GLfloat)(109.0/255.0),(GLfloat)(110.0/255.0),(GLfloat)(111.0/255.0),
  (GLfloat)(112.0/255.0),(GLfloat)(113.0/255.0),(GLfloat)(114.0/255.0),(GLfloat)(115.0/255.0),(GLfloat)(116.0/255.0),(GLfloat)(117.0/255.0),(GLfloat)(118.0/255.0),(GLfloat)(119.0/255.0),
  (GLfloat)(120.0/255.0),(GLfloat)(121.0/255.0),(GLfloat)(122.0/255.0),(GLfloat)(123.0/255.0),(GLfloat)(124.0/255.0),(GLfloat)(125.0/255.0),(GLfloat)(126.0/255.0),(GLfloat)(127.0/255.0),
  (GLfloat)(128.0/255.0),(GLfloat)(129.0/255.0),(GLfloat)(130.0/255.0),(GLfloat)(131.0/255.0),(GLfloat)(132.0/255.0),(GLfloat)(133.0/255.0),(GLfloat)(134.0/255.0),(GLfloat)(135.0/255.0),
  (GLfloat)(136.0/255.0),(GLfloat)(137.0/255.0),(GLfloat)(138.0/255.0),(GLfloat)(139.0/255.0),(GLfloat)(140.0/255.0),(GLfloat)(141.0/255.0),(GLfloat)(142.0/255.0),(GLfloat)(143.0/255.0),
  (GLfloat)(144.0/255.0),(GLfloat)(145.0/255.0),(GLfloat)(146.0/255.0),(GLfloat)(147.0/255.0),(GLfloat)(148.0/255.0),(GLfloat)(149.0/255.0),(GLfloat)(150.0/255.0),(GLfloat)(151.0/255.0),
  (GLfloat)(152.0/255.0),(GLfloat)(153.0/255.0),(GLfloat)(154.0/255.0),(GLfloat)(155.0/255.0),(GLfloat)(156.0/255.0),(GLfloat)(157.0/255.0),(GLfloat)(158.0/255.0),(GLfloat)(159.0/255.0),
  (GLfloat)(160.0/255.0),(GLfloat)(161.0/255.0),(GLfloat)(162.0/255.0),(GLfloat)(163.0/255.0),(GLfloat)(164.0/255.0),(GLfloat)(165.0/255.0),(GLfloat)(166.0/255.0),(GLfloat)(167.0/255.0),
  (GLfloat)(168.0/255.0),(GLfloat)(169.0/255.0),(GLfloat)(170.0/255.0),(GLfloat)(171.0/255.0),(GLfloat)(172.0/255.0),(GLfloat)(173.0/255.0),(GLfloat)(174.0/255.0),(GLfloat)(175.0/255.0),
  (GLfloat)(176.0/255.0),(GLfloat)(177.0/255.0),(GLfloat)(178.0/255.0),(GLfloat)(179.0/255.0),(GLfloat)(180.0/255.0),(GLfloat)(181.0/255.0),(GLfloat)(182.0/255.0),(GLfloat)(183.0/255.0),
  (GLfloat)(184.0/255.0),(GLfloat)(185.0/255.0),(GLfloat)(186.0/255.0),(GLfloat)(187.0/255.0),(GLfloat)(188.0/255.0),(GLfloat)(189.0/255.0),(GLfloat)(190.0/255.0),(GLfloat)(191.0/255.0),
  (GLfloat)(192.0/255.0),(GLfloat)(193.0/255.0),(GLfloat)(194.0/255.0),(GLfloat)(195.0/255.0),(GLfloat)(196.0/255.0),(GLfloat)(197.0/255.0),(GLfloat)(198.0/255.0),(GLfloat)(199.0/255.0),
  (GLfloat)(200.0/255.0),(GLfloat)(201.0/255.0),(GLfloat)(202.0/255.0),(GLfloat)(203.0/255.0),(GLfloat)(204.0/255.0),(GLfloat)(205.0/255.0),(GLfloat)(206.0/255.0),(GLfloat)(207.0/255.0),
  (GLfloat)(208.0/255.0),(GLfloat)(209.0/255.0),(GLfloat)(210.0/255.0),(GLfloat)(211.0/255.0),(GLfloat)(212.0/255.0),(GLfloat)(213.0/255.0),(GLfloat)(214.0/255.0),(GLfloat)(215.0/255.0),
  (GLfloat)(216.0/255.0),(GLfloat)(217.0/255.0),(GLfloat)(218.0/255.0),(GLfloat)(219.0/255.0),(GLfloat)(220.0/255.0),(GLfloat)(221.0/255.0),(GLfloat)(222.0/255.0),(GLfloat)(223.0/255.0),
  (GLfloat)(224.0/255.0),(GLfloat)(225.0/255.0),(GLfloat)(226.0/255.0),(GLfloat)(227.0/255.0),(GLfloat)(228.0/255.0),(GLfloat)(229.0/255.0),(GLfloat)(230.0/255.0),(GLfloat)(231.0/255.0),
  (GLfloat)(232.0/255.0),(GLfloat)(233.0/255.0),(GLfloat)(234.0/255.0),(GLfloat)(235.0/255.0),(GLfloat)(236.0/255.0),(GLfloat)(237.0/255.0),(GLfloat)(238.0/255.0),(GLfloat)(239.0/255.0),
  (GLfloat)(240.0/255.0),(GLfloat)(241.0/255.0),(GLfloat)(242.0/255.0),(GLfloat)(243.0/255.0),(GLfloat)(244.0/255.0),(GLfloat)(245.0/255.0),(GLfloat)(246.0/255.0),(GLfloat)(247.0/255.0),
  (GLfloat)(248.0/255.0),(GLfloat)(249.0/255.0),(GLfloat)(250.0/255.0),(GLfloat)(251.0/255.0),(GLfloat)(252.0/255.0),(GLfloat)(253.0/255.0),(GLfloat)(254.0/255.0),(GLfloat)(255.0/255.0),
};
/* Dispatch once per attribute. Fixed-width memcpy keeps unaligned inputs legal;
 * double division, signed clamping and final float rounding match the fallback. */
static void pack_typed_attribute(unsigned char *out,size_t out_stride,
    const unsigned char *in,size_t in_stride,GLsizei rows,unsigned source_components,
    unsigned output_components,GLenum type,int integer,int normalized,double maximum) {
#define PACK_TYPED(T,CONVERT) do { \
  for(GLsizei v=0;v<rows;++v) { \
    uint32_t bits[4]={0,0,0,integer?1u:0x3f800000u}; \
    for(unsigned j=0;j<source_components;++j){T value;memcpy(&value,in+j*sizeof(T),sizeof(T));CONVERT;} \
    memcpy(out,bits,output_components*4);out+=out_stride;in+=in_stride; \
  } \
} while(0)
#define PACK_NUMBER(T) do { \
  if(integer){PACK_TYPED(T,bits[j]=(uint32_t)value);} \
  else if(normalized){PACK_TYPED(T,double n=(double)value/maximum;if(n < -1)n=-1;GLfloat f=(GLfloat)n;memcpy(&bits[j],&f,4));} \
  else{PACK_TYPED(T,GLfloat f=(GLfloat)(double)value;memcpy(&bits[j],&f,4));} \
} while(0)
  switch(type){
    case GL_BYTE:PACK_NUMBER(int8_t);break;
    case GL_UNSIGNED_BYTE:PACK_NUMBER(uint8_t);break;
    case GL_SHORT:PACK_NUMBER(int16_t);break;
    case GL_UNSIGNED_SHORT:PACK_NUMBER(uint16_t);break;
    case GL_INT:PACK_NUMBER(int32_t);break;
    case GL_UNSIGNED_INT:PACK_NUMBER(uint32_t);break;
    case GL_FLOAT:PACK_TYPED(uint32_t,bits[j]=value);break;
  }
#undef PACK_NUMBER
#undef PACK_TYPED
}
static void pack_uncached_instances(PS4GLContext *ctx, const PS4GLProgram *p, GLsizei count, GLsizei instances, GLint first_used, void *dest) {
  PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_PACK_EXECUTE);
  /* Decode active source layouts once per draw, not once per vertex/component.
   * Validation has already checked all source ranges; output order is unchanged. */
  struct PackSource {
    const PS4GLAttrib *attrib;
    const unsigned char *base;
    size_t stride;
    unsigned components,component;
    int integer,sign;
    size_t output_offset;
    double maximum;
  } sources[PS4GL_MAX_ATTRIBS];
  if(ctx->pack_full_prefix)first_used=0;
  /* Keep the original vertex addressing. Only CPU packing of an unused prefix
   * is skipped. The experimental policy leaves unreachable per-vertex bytes
   * untouched; instance attributes and constants still write from row zero.
   * The zero-fill control keeps full-payload diagnostics deterministic. */
  if(first_used && !ctx->pack_skip_prefix_zero){
    PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_PACK_PREFIX);
    memset(dest,0,(size_t)first_used*p->vertex_stride);
  }
  unsigned active=0;size_t output_offset=0;
  GLsizei rows=count>instances?count:instances;
  for(unsigned i=0;i<PS4GL_MAX_ATTRIBS;++i) if(p->components[i]) {
    const PS4GLAttrib *a=&ctx->attribs[i];
    struct PackSource *source=&sources[active++];
    source->attrib=a;source->components=p->components[i];
    source->output_offset=output_offset;output_offset+=source->components*4;
    if(ctx->timing.enabled && a->enabled && !a->divisor)ctx->pack_prefix_bytes+=(uint64_t)first_used*source->components*4;
    source->integer=p->input_types[i]==GL_INT||p->input_types[i]==GL_UNSIGNED_INT;
    unsigned component=a->type==GL_FLOAT?4:integer_width(a->type);
    source->component=component;
    source->stride=a->stride?(size_t)a->stride:(size_t)a->size*component;
    source->base=a->enabled?a->object->data+a->offset:NULL;
    if(ps4glNativeVertexFormat(ctx,p,i)!=VK_FORMAT_UNDEFINED){
      PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_PACK_EXACT);
      unsigned raw_bytes=source->components*component;
      pack_native_attribute((unsigned char *)dest+(size_t)first_used*p->vertex_stride+source->output_offset,p->vertex_stride,
        source->base+(size_t)first_used*source->stride,source->stride,count-first_used,rows-first_used,source->components,component);
      if(ctx->timing.enabled)ctx->native_vertex_bytes+=(uint64_t)(count-first_used)*raw_bytes;
      --active;continue;
    }
    if(!ctx->pack_scalar && a->enabled && !a->divisor && rows==count &&
       a->size==(GLint)source->components &&
       ((!source->integer && a->type==GL_FLOAT) || (source->integer && component==4))) {
      PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_PACK_EXACT);
      pack_exact_attribute((unsigned char *)dest+source->output_offset+(size_t)first_used*p->vertex_stride,p->vertex_stride,
        source->base+(size_t)first_used*source->stride,source->stride,rows-first_used,source->components*4);
      if(ctx->timing.enabled)ctx->pack_exact_bytes+=(uint64_t)(rows-first_used)*source->components*4;
      --active;continue;
    }
    source->sign=a->type==GL_BYTE||a->type==GL_SHORT||a->type==GL_INT;
    source->maximum=source->sign?(component==1?127.0:component==2?32767.0:2147483647.0):
      (component==1?255.0:component==2?65535.0:4294967295.0);
  }
  if(!active)return;
  for(unsigned i=0;i<active;++i) {
    const struct PackSource *source=&sources[i];
    const PS4GLAttrib *a=source->attrib;
    PS4GL_PROFILE(&ctx->timing,a->enabled?PS4GL_TIME_PACK_CONVERT:PS4GL_TIME_PACK_CONSTANT);
    /* Partition the existing conversion interval without extra clock reads.
     * Output bytes include expanded/default components, not cache hits/prefix. */
    if(a->enabled && ctx->timing.enabled && ctx->timing.detail_pack){
      unsigned group=a->divisor?PS4GL_TIME_PACK_DIVISOR:
        a->type==GL_FLOAT?PS4GL_TIME_PACK_FLOAT:
        (source->component<4?PS4GL_TIME_PACK_NARROW_NORM:PS4GL_TIME_PACK_WIDE_NORM)+
        (source->integer?2:a->normalized?0:1);
      ps4gl_timing_scope.group=group;
      unsigned index=group-PS4GL_TIME_PACK_FLOAT;
      uint64_t written=rows-(a->divisor?0:first_used);
      ctx->pack_conversion_bytes[index]+=written*source->components*4;
      if(a->size<(GLint)source->components)ctx->pack_conversion_missing_rows[index]+=written;
    }
    if(ctx->pack_unorm8 && !ctx->pack_scalar && a->enabled && !a->divisor &&
       !source->integer && a->type==GL_UNSIGNED_BYTE && a->normalized &&
       a->size==(GLint)source->components && rows==count) {
      for(GLsizei v=first_used;v<rows;++v) {
        const unsigned char *input=source->base+(size_t)v*source->stride;
        unsigned char *output=(unsigned char *)dest+(size_t)v*p->vertex_stride+source->output_offset;
        for(unsigned j=0;j<source->components;++j)memcpy(output+j*4,&unorm8_values[input[j]],4);
      }
      if(ctx->timing.enabled)ctx->pack_unorm8_bytes+=(uint64_t)(rows-first_used)*source->components*4;
      continue;
    }
    if(ctx->pack_typed && !ctx->pack_scalar && a->enabled && !a->divisor && rows==count) {
      pack_typed_attribute((unsigned char *)dest+(size_t)first_used*p->vertex_stride+source->output_offset,
        p->vertex_stride,source->base+(size_t)first_used*source->stride,source->stride,
        rows-first_used,(unsigned)a->size,source->components,a->type,source->integer,a->normalized,source->maximum);
      if(ctx->timing.enabled)ctx->pack_typed_bytes+=(uint64_t)(rows-first_used)*source->components*4;
      continue;
    }
    for(GLsizei v=(a->enabled&&!a->divisor?first_used:0);v<rows;++v) {
      unsigned char *out=(unsigned char *)dest+(size_t)v*p->vertex_stride+source->output_offset;
      int integer=source->integer;
      uint32_t bits[4]={0,0,0,integer?1u:0x3f800000u};
      if(a->enabled) {
        unsigned component=source->component;
        if(v>=(a->divisor?instances:count)){memcpy(out,bits,source->components*4);out+=source->components*4;continue;}
        size_t source_index=a->divisor?(size_t)v/a->divisor:(size_t)v;
        const unsigned char* input=source->base+source_index*source->stride;
        if(integer)for(int j=0;j<a->size;++j)bits[j]=integer_component(input+j*component,a->type);
        else if(a->type==GL_FLOAT)memcpy(bits,input,(size_t)a->size*4);
        else for(int j=0;j<a->size;++j){
          uint32_t raw=integer_component(input+j*component,a->type);
          int sign=source->sign;
          double v=sign?(double)(int32_t)raw:(double)raw;
          if(a->normalized){
            double maximum=source->maximum;
            v/=maximum;if(v < -1)v=-1;
          }
          GLfloat value=(GLfloat)v;memcpy(&bits[j],&value,4);
        }
      } else memcpy(bits,integer?(const void*)a->iconstant:(const void*)a->constant,sizeof(bits));
      memcpy(out,bits,source->components*4); out+=source->components*4;
    }
  }
}
#include "ps4gl-pack-cache.inc"
static int pack_instances(PS4GLContext *ctx, const PS4GLProgram *p, GLsizei count, GLsizei instances, void *dest) {
  if((count && !dest) || !validate_instances(ctx,p,count,instances))return 0;
  if(count && instances)pack_validated_instances(ctx,p,count,instances,0,dest);
  return 1;
}
int ps4glPackVertices(PS4GLContext* ctx,const PS4GLProgram* p,GLsizei count,void* dest){return pack_instances(ctx,p,count,1,dest);}
void glVertexAttribDivisor(GLuint index,GLuint divisor){if(!current)return;if(index>=PS4GL_MAX_ATTRIBS){error(GL_INVALID_VALUE);return;}current->attribs[index].divisor=divisor;}
void ps4glDestroyBuffers(PS4GLContext *ctx) {
  if(!ctx) return;
  ps4glClearPackedCache(ctx);
  for(unsigned i=0;i<PS4GL_MAX_BUFFERS;++i) { end_buffer_mapping(ctx,&ctx->buffers[i],0); ps4glBufferFree(ctx->buffers[i].data); ctx->buffers[i]=(PS4GLBuffer){0}; }
  ctx->deleted_buffer_count=0;
  ps4glClearMapStaging(ctx);
  ctx->copy_read_buffer=ctx->copy_write_buffer=0;
  ctx->uniform_buffer=0;memset(ctx->uniform_ranges,0,sizeof(ctx->uniform_ranges));
  ctx->array_buffer=ctx->element_buffer=0;ctx->element_object=NULL;
  memset(ctx->vertex_arrays,0,sizeof(ctx->vertex_arrays));ctx->vertex_array=0;
  for(unsigned i=0;i<PS4GL_MAX_ATTRIBS;++i) ctx->attribs[i]=(PS4GLAttrib){.size=4,.type=GL_FLOAT,.iconstant={0,0,0,1},.constant={0,0,0,1}};
}
int ps4glFreeProgramSlot(PS4GLContext *ctx) {
  if(!ctx)return -1;
  for(unsigned i=0;i<ctx->program_capacity;++i)
    if(!ctx->programs[i].pipeline && !ctx->programs[i].allocated)return (int)i;
  if(ctx->program_capacity==PS4GL_MAX_PROGRAMS)return -1;
  unsigned old=ctx->program_capacity,capacity=old?old*2:32;
  if(capacity>PS4GL_MAX_PROGRAMS)capacity=PS4GL_MAX_PROGRAMS;
  /* GL names and Vulkan handles survive moving the host metadata. No growth
   * during link_destination import: glLinkProgram owns a pointer to that slot. */
  PS4GLProgram *grown=realloc(ctx->programs,(size_t)capacity*sizeof(*grown));
  if(!grown)return -1;
  memset(grown+old,0,(capacity-old)*sizeof(*grown));
  ctx->programs=grown;ctx->program_capacity=capacity;return (int)old;
}
static PS4GLProgram *program(GLuint name) {
  if (!current || !name || name>current->program_capacity) return NULL;
  PS4GLProgram *p=&current->programs[name-1];
  return (p->pipeline || p->allocated) && !p->retired ? p : NULL;
}
#include "ps4gl-uniform-query.inc"
#include "ps4gl-sampler.inc"
#include "ps4gl-ubo.inc"
#include "ps4gl-shaders.inc"
GLboolean glIsProgram(GLuint name) { return program(name) ? GL_TRUE : GL_FALSE; }
void glUseProgram(GLuint name) {
  if (!current) return;
  if (name && !program(name)) { error(GL_INVALID_VALUE); return; }
  if(name && !program(name)->pipeline) { error(GL_INVALID_OPERATION); return; }
  if (current->program==name) return;
  PS4GLProgram *old=program(current->program);
  if (old && old->deleted) { detach_all(old); old->retired=GL_TRUE; }
  current->program=name;
}
void glDeleteProgram(GLuint name) {
  if (!current || !name) return;
  PS4GLProgram *p=program(name);
  if (!p) { error(GL_INVALID_VALUE); return; }
  p->deleted=GL_TRUE;
  if (current->program!=name) { detach_all(p); p->retired=GL_TRUE; }
}
void glGetProgramiv(GLuint name, GLenum pname, GLint *value) {
  if (!current) return;
  PS4GLProgram *p=program(name);
  if (!p || !value) { error(GL_INVALID_VALUE); return; }
  if (pname==GL_LINK_STATUS) *value=p->pipeline!=VK_NULL_HANDLE;
  else if(pname==GL_INFO_LOG_LENGTH) *value=p->log[0] ? (GLint)strlen(p->log)+1 : 0;
  else if(pname==GL_ATTACHED_SHADERS) *value=!!p->attached[0]+!!p->attached[1];
  else if(pname==GL_ACTIVE_UNIFORMS)*value=public_uniform_count(p);
  else if(pname==GL_ACTIVE_UNIFORM_MAX_LENGTH){*value=0;for(unsigned i=0;i<p->uniform_count;++i)if(public_uniform(&p->uniforms[i])){GLint n=uniform_name_length(&p->uniforms[i]);if(n>*value)*value=n;}}
  else if(pname==GL_ACTIVE_UNIFORM_BLOCKS)*value=p->block_count;
  else if(pname==GL_ACTIVE_UNIFORM_BLOCK_MAX_NAME_LENGTH){*value=0;for(unsigned i=0;i<p->block_count;++i){GLint n=strlen(p->blocks[i].name)+1;if(n>*value)*value=n;}}
  else if (pname==GL_DELETE_STATUS) *value=p->deleted;
  else error(GL_INVALID_ENUM);
}
GLint glGetUniformLocation(GLuint name, const char *uniform) {
  if(!current) return -1;
  PS4GLProgram *p=program(name);
  if(!p || !uniform) { error(GL_INVALID_VALUE); return -1; }
  if(!p->pipeline) { error(GL_INVALID_OPERATION); return -1; }
  if(!strncmp(uniform,"ps4gl_",6)) return -1;
  for(unsigned i=0;i<p->uniform_count;++i) {
    PS4GLUniform *u=&p->uniforms[i]; if(u->block)continue; size_t len=strlen(u->name);
    if(!strcmp(uniform,u->name)) return (GLint)i;
    if(u->array_length && !strncmp(uniform,u->name,len) && uniform[len]=='[') {
      const char *q=uniform+len+1; unsigned element=0;
      if(*q<'0' || *q>'9') continue;
      while(*q>='0' && *q<='9') {
        /* Bound before multiplying, including excessively long numeric names. */
        if(element>=u->array_length) return -1;
        element=element*10+(unsigned)(*q++-'0');
      }
      if(*q==']' && !q[1] && element<u->array_length)
        return (GLint)(i+element*PS4GL_MAX_UNIFORMS);
    }
  }
  return -1;
}
static void uniform(GLint location, GLsizei count, unsigned width, GLboolean transpose, const void *data, unsigned integer) {
  if(!current) return;
  PS4GLProgram *p=program(current->program);
  if(!p) { error(GL_INVALID_OPERATION); return; }
  if(count<0) { error(GL_INVALID_VALUE); return; }
  if(location==-1) return;
  unsigned member=(unsigned)location%PS4GL_MAX_UNIFORMS, element=(unsigned)location/PS4GL_MAX_UNIFORMS;
  if(location<0 || member>=p->uniform_count) { error(GL_INVALID_OPERATION); return; }
  PS4GLUniform *u=&p->uniforms[member];
  unsigned available=u->array_length ? u->array_length : 1;
  if(u->block || element>=available || (u->integer!=2 && u->integer!=integer) || u->sampler_binding || u->width!=width || (!u->array_length && count>1)) { error(GL_INVALID_OPERATION); return; }
  if(!count) return;
  if(!data) { error(GL_INVALID_VALUE); return; }
  /* GL ignores array writes beyond the last active element. */
  if((unsigned)count>available-element) count=(GLsizei)(available-element);
  for(GLsizei j=0;j<count;++j) {
    uint32_t value[16]; const unsigned char *input=(const unsigned char *)data+(size_t)j*width*4;
    if(u->integer==2) {
      if(integer) { GLint v; memcpy(&v,input,4); value[0]=v!=0; }
      else { GLfloat v; memcpy(&v,input,4); value[0]=v!=0.f; }
    } else if(width==16 && transpose) {
      for(unsigned c=0;c<4;++c) for(unsigned r=0;r<4;++r) memcpy(value+c*4+r,input+(r*4+c)*4,4);
    } else memcpy(value,input,width*4);
    for(unsigned stage=0;stage<2;++stage) if(u->offset[stage]>=0)
      memcpy(p->uniform_data[stage]+u->offset[stage]+(element+(unsigned)j)*u->array_stride[stage],value,width*4);
  }
}
void glUniform1iv(GLint location, GLsizei count, const GLint *value) {
  if(!current) return;
  PS4GLProgram *p=program(current->program);
  if(!p) { error(GL_INVALID_OPERATION); return; }
  if(count<0) { error(GL_INVALID_VALUE); return; }
  if(location==-1) return;
  if(location>=0 && (unsigned)location%PS4GL_MAX_UNIFORMS<p->uniform_count &&
     !p->uniforms[(unsigned)location%PS4GL_MAX_UNIFORMS].sampler_binding) {
    uniform(location,count,1,0,value,1); return;
  }
  if(location<0 || (unsigned)location>=p->uniform_count || !p->uniforms[location].sampler_binding || count>1) {
    error(GL_INVALID_OPERATION); return;
  }
  if(!count) return;
  if(!value || *value<0 || *value>=PS4GL_TEXTURE_UNITS) { error(GL_INVALID_VALUE); return; }
  p->sampler_units[p->uniforms[location].sampler_binding-PS4GL_SAMPLER_BINDING]=*value;
}
void glUniform1i(GLint location, GLint value) { glUniform1iv(location,1,&value); }
void glUniform1fv(GLint l, GLsizei n, const GLfloat *v) { uniform(l,n,1,0,v,0); }
void glUniform2fv(GLint l, GLsizei n, const GLfloat *v) { uniform(l,n,2,0,v,0); }
void glUniform3fv(GLint l, GLsizei n, const GLfloat *v) { uniform(l,n,3,0,v,0); }
void glUniform4fv(GLint l, GLsizei n, const GLfloat *v) { uniform(l,n,4,0,v,0); }
void glUniformMatrix4fv(GLint l, GLsizei n, GLboolean t, const GLfloat *v) { uniform(l,n,16,t,v,0); }
void glUniform1f(GLint l, GLfloat x) { glUniform1fv(l,1,&x); }
void glUniform2f(GLint l, GLfloat x, GLfloat y) { float v[]={x,y}; glUniform2fv(l,1,v); }
void glUniform3f(GLint l, GLfloat x, GLfloat y, GLfloat z) { float v[]={x,y,z}; glUniform3fv(l,1,v); }
void glUniform4f(GLint l, GLfloat x, GLfloat y, GLfloat z, GLfloat w) { float v[]={x,y,z,w}; glUniform4fv(l,1,v); }
void glUniform2iv(GLint l,GLsizei n,const GLint *v){uniform(l,n,2,0,v,1);}
void glUniform2i(GLint l,GLint v0,GLint v1){const GLint v[]={v0,v1};glUniform2iv(l,1,v);}
void glUniform3iv(GLint l,GLsizei n,const GLint *v){uniform(l,n,3,0,v,1);}
void glUniform3i(GLint l,GLint v0,GLint v1,GLint v2){const GLint v[]={v0,v1,v2};glUniform3iv(l,1,v);}
void glUniform4iv(GLint l,GLsizei n,const GLint *v){uniform(l,n,4,0,v,1);}
void glUniform4i(GLint l,GLint v0,GLint v1,GLint v2,GLint v3){const GLint v[]={v0,v1,v2,v3};glUniform4iv(l,1,v);}
void glUniform1uiv(GLint l,GLsizei n,const GLuint *v){uniform(l,n,1,0,v,3);}
void glUniform1ui(GLint l,GLuint v0){const GLuint v[]={v0};glUniform1uiv(l,1,v);}
void glUniform2uiv(GLint l,GLsizei n,const GLuint *v){uniform(l,n,2,0,v,3);}
void glUniform2ui(GLint l,GLuint v0,GLuint v1){const GLuint v[]={v0,v1};glUniform2uiv(l,1,v);}
void glUniform3uiv(GLint l,GLsizei n,const GLuint *v){uniform(l,n,3,0,v,3);}
void glUniform3ui(GLint l,GLuint v0,GLuint v1,GLuint v2){const GLuint v[]={v0,v1,v2};glUniform3uiv(l,1,v);}
void glUniform4uiv(GLint l,GLsizei n,const GLuint *v){uniform(l,n,4,0,v,3);}
void glUniform4ui(GLint l,GLuint v0,GLuint v1,GLuint v2,GLuint v3){const GLuint v[]={v0,v1,v2,v3};glUniform4uiv(l,1,v);}
static uint32_t element_index(const unsigned char *data, GLenum type, uint32_t i) {
  if(!type) return i;
  if(type==GL_UNSIGNED_BYTE)return data[i];
  if(type==GL_UNSIGNED_SHORT) { uint16_t value; memcpy(&value,data+(size_t)i*2,2); return value; }
  uint32_t value; memcpy(&value,data+(size_t)i*4,4); return value;
}
/* Cache bounds only. The draw still validates and consumes its own element
 * bytes. Writes retire the generation, including writes to deleted VAO owners. */
static void element_bounds(PS4GLContext *ctx,PS4GLBuffer *buffer,size_t offset,GLenum type,
    GLsizei count,uint32_t *low,uint32_t *high){
  PS4GLIndexRange *entry=NULL;
  if(ctx->index_range_cache){
    if(!buffer->index_generation && ctx->next_index_generation!=UINT64_MAX)
      buffer->index_generation=++ctx->next_index_generation;
    if(buffer->index_generation){
      uint32_t hash=(uint32_t)buffer->index_generation*0x85ebca6bu ^ (uint32_t)offset ^
          ((uint32_t)count*0xc2b2ae35u) ^ type;
      hash^=hash>>16;
      unsigned bucket=(hash*0x9e3779b1u)>>23;
      for(unsigned i=0;i<2;++i){
        PS4GLIndexRange *r=&ctx->index_ranges[bucket].ways[i];
        if(r->generation==buffer->index_generation && r->offset==offset && r->count==count && r->type==type){
          *low=r->low;*high=r->high;ctx->index_ranges[bucket].replace=i^1u;
          ++ctx->index_range_hits;ctx->index_range_saved+=(unsigned)count;return;
        }
      }
      unsigned way=ctx->index_ranges[bucket].replace;
      entry=&ctx->index_ranges[bucket].ways[way];ctx->index_ranges[bucket].replace=way^1u;
    }
  }
  const unsigned char *data=buffer->data+offset;
  uint32_t min_index=UINT32_MAX,max_index=0;
  for(GLsizei i=0;i<count;++i){
    uint32_t value=element_index(data,type,(uint32_t)i);
    if(value<min_index)min_index=value;
    if(value>max_index)max_index=value;
  }
  *low=min_index;*high=max_index;
  if(ctx->timing.enabled)ctx->index_range_scanned+=(unsigned)count;
  if(entry)*entry=(PS4GLIndexRange){.generation=buffer->index_generation,.offset=offset,.count=count,
      .type=type,.low=min_index,.high=max_index};
}
int ps4glMarkTextureWritten(PS4GLContext* ctx,PS4GLTexture* texture){
  if(ctx->next_texture_revision==UINT64_MAX){if(!ctx->error)ctx->error=GL_OUT_OF_MEMORY;return 0;}
  texture->revision=++ctx->next_texture_revision;texture->cpu_contents_defined=GL_FALSE;return 1;
}
static void draw_instances(GLenum mode, GLint first, GLsizei count, GLenum type, const void *indices, GLsizei instances) {
  PS4GL_PROFILE(current?&current->timing:NULL,PS4GL_TIME_DRAW);
  if (!current) return;
  if (mode!=GL_TRIANGLES && mode!=GL_TRIANGLE_STRIP) { error(GL_INVALID_ENUM); return; }
  if (count<0 || first<0 || instances<0) { error(GL_INVALID_VALUE); return; }
  if(!instances)return;
  PS4GLProgram *p=program(current->program);
  if(p)for(unsigned i=0;i<PS4GL_MAX_SAMPLERS;++i)if((p->cube_sampler_mask|p->volume_sampler_mask)&(1u<<i)){
    unsigned unit=(unsigned)p->sampler_units[i];
    if(current->framebuffer && unit<PS4GL_TEXTURE_UNITS && framebuffer_has_texture(current,(p->volume_sampler_mask&(1u<<i))?current->volume_bindings[unit]:current->cube_bindings[unit])){error(GL_INVALID_OPERATION);return;}
  }
  // Capture before beginning this draw's render pass: readback may submit the previous frame.
  if(p)for(unsigned i=0;i<PS4GL_MAX_SAMPLERS;++i)if((p->sampler_mask&(1u<<i)) && !((p->volume_sampler_mask|p->cube_sampler_mask|p->one_dimensional_sampler_mask|p->rectangle_sampler_mask)&(1u<<i))){
    PS4GLTexture* source=ps4glTextureAtUnit(current,(unsigned)p->sampler_units[i]);
    unsigned unit=(unsigned)p->sampler_units[i];
    GLuint sampler=unit<PS4GL_TEXTURE_UNITS?current->sampler_bindings[unit]:0;
    GLenum min_filter=sampler?current->samplers[sampler-1].min_filter:source?source->min_filter:GL_NEAREST;
    if(source && source->render_target && !source->cpu_contents_defined &&
       min_filter>=GL_NEAREST_MIPMAP_NEAREST && min_filter<=GL_LINEAR_MIPMAP_LINEAR){
      if(ps4glFramebufferSamplesTexture(current,source) || !current->sync_texture || !current->sync_texture(current,source)){error(GL_INVALID_OPERATION);return;}
    }
  }
  if(p && !current->command && current->begin_frame && !current->begin_frame(current)) { error(GL_INVALID_OPERATION); return; }
  if (!p || !current->command) { error(GL_INVALID_OPERATION); return; }
  if(!prepare_target()) return;
  GLint *v=current->viewport;
  /* The initial native subset deliberately rejects out-of-target viewports. */
  if(v[0]<0 || v[1]<0 || (int64_t)v[0]+v[2]>current->width ||
      (int64_t)v[1]+v[3]>current->height) {
    static unsigned reports;if(reports++<128)fprintf(stderr,"PS4GL viewport rejected program=%u framebuffer=%u viewport=%d,%d,%d,%d target=%dx%d\n",current->program,current->framebuffer,v[0],v[1],v[2],v[3],current->width,current->height);
    error(GL_INVALID_OPERATION); return;
  }
  if(!count || (mode==GL_TRIANGLE_STRIP && count<3) || !v[2] || !v[3]) return;
  int64_t x0=0,y0=0,x1=current->width,y1=current->height;
  if(current->scissor_enabled) {
    x0=current->scissor[0]; y0=current->scissor[1];
    x1=x0+(int64_t)current->scissor[2]; y1=y0+(int64_t)current->scissor[3];
    if(x0<0) x0=0;
    if(y0<0) y0=0;
    if(x1>current->width) x1=current->width;
    if(y1>current->height) y1=current->height;
  }
  if(x1<=x0 || y1<=y0) return;
  VkViewport vp={.x=v[0],.y=current->height-v[1]-v[3],.width=v[2],.height=v[3],.maxDepth=1};
  /* Offscreen row zero is GL texture v=0: signed viewport cancels imported VS Y flip. */
  if(current->active_target) { vp.y=v[1]+v[3]; vp.height=-v[3]; }
  VkRect2D sc={{(int32_t)x0,(int32_t)(current->active_target ? y0 : current->height-y1)},
              {(uint32_t)(x1-x0),(uint32_t)(y1-y0)}};
  VkPipeline pipeline=p->pipeline;
  if(current->native_vertex_fetch || current->blend.enabled || current->managed_frame || current->default_depth_stencil || current->raster.color_mask!=15) {
    if(!current->select_pipeline) { error(GL_INVALID_OPERATION); return; }
    pipeline=current->select_pipeline(current,p); if(!pipeline) return;
  }
  const int strip=mode==GL_TRIANGLE_STRIP;
  /* Native fetch shaders require zero firstVertex. Preserve GL vertex IDs
   * through explicit indices instead of rebasing the vertex buffer. */
  const int indexed_arrays=!type && !strip && first>0;
  uint32_t draw_count=(uint32_t)count;
  GLenum draw_type=(indexed_arrays||type==GL_UNSIGNED_BYTE) ? GL_UNSIGNED_INT : type;
  if(strip) {
    /* Triangulate into the existing triangle-list pipeline. Bound expansion
     * before multiplication/allocation; keep vertex IDs and provoking vertex. */
    if((uint32_t)(count-2)>PS4GL_MAX_BUFFER_BYTES/(3u*sizeof(uint32_t))) { error(GL_OUT_OF_MEMORY); return; }
    draw_count=(uint32_t)(count-2)*3; draw_type=GL_UNSIGNED_INT;
  }
  size_t index_bytes=0;
  const unsigned char *index_data=NULL;
  if(!type && (uint64_t)(unsigned)first+(unsigned)count>INT32_MAX) {error(GL_INVALID_VALUE);return;}
  uint32_t first_used=(uint32_t)first;
  uint32_t vertices=(uint32_t)count+(type ? 0u : (uint32_t)first);
  if(type) {
    PS4GLBuffer *ibo=bound_buffer(GL_ELEMENT_ARRAY_BUFFER);
    if(!ibo) return;
    if(ibo->map_data){error(GL_INVALID_OPERATION);return;}
    size_t width=type==GL_UNSIGNED_BYTE ? 1 : type==GL_UNSIGNED_SHORT ? 2 : 4;
    uintptr_t offset=(uintptr_t)indices;
    if(offset>ibo->size || (size_t)count>(ibo->size-offset)/width) {
      error(GL_INVALID_OPERATION); return;
    }
    index_bytes=(size_t)count*width; index_data=ibo->data+offset;
    uint32_t max_index=0;first_used=UINT32_MAX;
    element_bounds(current,ibo,offset,type,count,&first_used,&max_index);
    /* Pack a dense prefix, keeping the original gl_VertexIndex semantics. */
    if(p->vertex_stride && max_index>=INT32_MAX) { error(GL_INVALID_OPERATION); return; }
    vertices=p->vertex_stride ? max_index+1 : 0;
  }
  if(strip || indexed_arrays || type==GL_UNSIGNED_BYTE) index_bytes=(size_t)draw_count*sizeof(uint32_t);
  uint32_t rows=vertices>(uint32_t)instances?vertices:(uint32_t)instances;
  if(p->vertex_stride && rows>PS4GL_MAX_BUFFER_BYTES/p->vertex_stride) { error(GL_OUT_OF_MEMORY); return; }
  size_t vertex_bytes=(size_t)rows*p->vertex_stride;
  if(index_bytes>PS4GL_MAX_BUFFER_BYTES-vertex_bytes) { error(GL_OUT_OF_MEMORY); return; }
  size_t bytes=vertex_bytes+index_bytes;
  /* Preflight before binding any upload belonging to this draw. A completed
   * submission can then retire old snapshots without invalidating its inputs. */
  if(current->draw_uniform_bytes){
    size_t uniforms=current->draw_uniform_bytes(current,p);
    if(uniforms==SIZE_MAX)return;
    if(uniforms>PS4GL_UPLOAD_BUDGET || bytes>PS4GL_UPLOAD_BUDGET-uniforms){error(GL_OUT_OF_MEMORY);return;}
    if(bytes+uniforms>PS4GL_UPLOAD_BUDGET-current->recording.snapshot_bytes){
      if(current->active_query || !current->finish_commands || !current->begin_frame){error(GL_OUT_OF_MEMORY);return;}
      if(!current->finish_commands(current) || current->command || !current->begin_frame(current) || !prepare_target()){error(GL_INVALID_OPERATION);return;}
      ++current->upload_rollovers;
      fprintf(stderr,"PS4GL upload continuation count=%u\n",current->upload_rollovers);
      uniforms=current->draw_uniform_bytes(current,p);
      if(uniforms==SIZE_MAX)return;
      if(uniforms>PS4GL_UPLOAD_BUDGET || bytes>PS4GL_UPLOAD_BUDGET-uniforms || bytes+uniforms>PS4GL_UPLOAD_BUDGET-current->recording.snapshot_bytes){error(GL_OUT_OF_MEMORY);return;}
      if(current->select_pipeline){pipeline=current->select_pipeline(current,p);if(!pipeline)return;}
    }
  }
  if(p->vertex_stride || draw_type) {
    if(!current->map_vertices && !current->upload_vertices) { error(GL_INVALID_OPERATION); return; }
    /* Reject invalid sources before reserving immutable GPU storage. */
    if(p->vertex_stride && !validate_instances(current,p,(GLsizei)vertices,instances))return;
    int reused=0;
    if(vertex_bytes && current->gpu_packed_cache_enabled && current->map_vertices && current->bind_packed_vertices && !current->diagnostic_omit_program)
      reused=bind_validated_vertices(current,p,(GLsizei)vertices,instances,(GLint)first_used);
    size_t packed_vertex_bytes=reused?0:vertex_bytes;
    size_t packed_bytes=packed_vertex_bytes+index_bytes;
    void *packed=packed_bytes?(current->map_vertices ? current->map_vertices(current,packed_bytes,packed_vertex_bytes,draw_type) : ps4glBufferAlloc(packed_bytes)):NULL;
    if(packed_bytes && !packed) { error(GL_OUT_OF_MEMORY); return; }
    if(p->vertex_stride && !reused)pack_validated_instances(current,p,(GLsizei)vertices,instances,(GLint)first_used,packed);
    int ok=1;
    if(ok && strip) {
      uint32_t *out=(uint32_t *)((unsigned char *)packed+packed_vertex_bytes);
      for(uint32_t i=0;i<(uint32_t)count-2;++i) {
        out[i*3]=element_index(index_data,type,i+(i&1))+(type ? 0u : (uint32_t)first);
        out[i*3+1]=element_index(index_data,type,i+1-(i&1))+(type ? 0u : (uint32_t)first);
        out[i*3+2]=element_index(index_data,type,i+2)+(type ? 0u : (uint32_t)first);
      }
    } else if(ok && indexed_arrays) {
      uint32_t *out=(uint32_t *)((unsigned char *)packed+packed_vertex_bytes);
      for(uint32_t i=0;i<draw_count;++i) out[i]=(uint32_t)first+i;
    } else if(ok && type==GL_UNSIGNED_BYTE){
      uint32_t* out=(uint32_t*)((unsigned char*)packed+packed_vertex_bytes);
      for(uint32_t i=0;i<draw_count;++i)out[i]=index_data[i];
    } else if(ok && index_bytes) memcpy((unsigned char *)packed+packed_vertex_bytes,index_data,index_bytes);
    if(ok && !reused)observe_upload(current,packed,bytes,vertex_bytes,draw_type);
    if(ok && current->timing.enabled && current->diagnostic_omit_program==current->program && current->diagnostic_omitted_draws==current->diagnostic_sample_ordinal && current->diagnostic_upload)
      current->diagnostic_upload(current,p,packed,bytes,vertex_bytes,draw_type,draw_count,first);
    if(!current->map_vertices) {
      if(ok) ok=current->upload_vertices(current,packed,bytes,vertex_bytes,draw_type);
      ps4glBufferFree(packed);
    }
    if(!ok) return;
  }
  /* GL window coordinates have a bottom-left origin. Render-to-texture
   * already uses GL-oriented rows, whereas the swapchain uses top-left rows. */
  for(unsigned u=0;u<p->uniform_count;++u) if(!strcmp(p->uniforms[u].name,"ps4gl_fragcoord_y")) {
    const GLfloat transform[2]={current->active_target ? 1.f : -1.f,
                               current->active_target ? 0.f : (GLfloat)current->height};
    memcpy(p->uniform_data[1]+p->uniforms[u].offset[1],transform,sizeof(transform));
  }
  if(p->uniform_stages || p->sampler_mask || p->block_count) {
    if(!current->upload_uniforms) { error(GL_INVALID_OPERATION); return; }
    if(!current->upload_uniforms(current,p)) return;
  }
  vkCmdBindPipeline(current->command,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
  vkCmdSetViewport(current->command,0,1,&vp);
  vkCmdSetScissor(current->command,0,1,&sc);
  if(current->polygon_offset_fill && !ps4glNativePolygonOffset(current,1)){error(GL_OUT_OF_MEMORY);return;}
  if(current->timing.enabled && current->diagnostic_omit_program==current->program){
    ++current->diagnostic_omitted_draws;
  }else{
    if(draw_type)vkCmdDrawIndexed(current->command,draw_count,(uint32_t)instances,0,0,0);
    else vkCmdDraw(current->command,draw_count,(uint32_t)instances,(uint32_t)first,0);
    ++current->issued_draws;
  }
  if(current->polygon_offset_fill && !ps4glNativePolygonOffset(current,0))error(GL_OUT_OF_MEMORY);
}
static void draw(GLenum mode,GLint first,GLsizei count,GLenum type,const void* indices){draw_instances(mode,first,count,type,indices,1);}
void glDrawArraysInstanced(GLenum mode,GLint first,GLsizei count,GLsizei instances){draw_instances(mode,first,count,0,NULL,instances);}
void glDrawElementsInstanced(GLenum mode,GLsizei count,GLenum type,const void* indices,GLsizei instances){
  if(type!=GL_UNSIGNED_BYTE&&type!=GL_UNSIGNED_SHORT&&type!=GL_UNSIGNED_INT){error(GL_INVALID_ENUM);return;}
  draw_instances(mode,0,count,type,indices,instances);
}
/* Validate the range without allocating end-start+1 vertices: a legal hint may
 * include unused indices up to UINT_MAX. Actual indices determine the upload. */
void glDrawRangeElements(GLenum mode,GLuint start,GLuint end,GLsizei count,GLenum type,const void *indices){
  if(!current)return;
  if(mode!=GL_TRIANGLES && mode!=GL_TRIANGLE_STRIP){error(GL_INVALID_ENUM);return;}
  if(type!=GL_UNSIGNED_BYTE && type!=GL_UNSIGNED_SHORT && type!=GL_UNSIGNED_INT){error(GL_INVALID_ENUM);return;}
  if(end<start || count<0){error(GL_INVALID_VALUE);return;}
  if(count){
    PS4GLBuffer *b=bound_buffer(GL_ELEMENT_ARRAY_BUFFER);if(!b)return;
    if(b->map_data){error(GL_INVALID_OPERATION);return;}
    size_t width=type==GL_UNSIGNED_BYTE?1:type==GL_UNSIGNED_SHORT?2:4;uintptr_t offset=(uintptr_t)indices;
    if(offset>b->size || (size_t)count>(b->size-offset)/width){error(GL_INVALID_OPERATION);return;}
    for(GLsizei i=0;i<count;++i){uint32_t index=element_index(b->data+offset,type,(uint32_t)i);
      if(index<start || index>end){error(GL_INVALID_OPERATION);return;}
    }
  }
  draw_instances(mode,0,count,type,indices,1);
}
static void client_draw(GLenum, GLint, GLsizei, GLenum, const void *);
static int client_uses_arrays(void);
static void client_shader_draw(GLenum, GLint, GLsizei, GLenum, const unsigned char *);
void glDrawArrays(GLenum mode, GLint first, GLsizei count) {
  if(current && client_uses_arrays()) { client_draw(mode,first,count,0,NULL); return; }
  draw(mode,first,count,0,NULL);
}
void glDrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices) {
  if(!current) return;
  if(type!=GL_UNSIGNED_SHORT && type!=GL_UNSIGNED_INT) { error(GL_INVALID_ENUM); return; }
  if(client_uses_arrays()) { client_draw(mode,0,count,type,indices); return; }
  draw(mode,0,count,type,indices);
}
#include "ps4gl-fixed.inc"
#include "ps4gl-sync.inc"
#include "ps4gl-client.inc"
#include "ps4gl-query.inc"

PS4GLProc ps4glGetProcAddress(const char *name) {
  if (!name) return NULL;
#define PROC(fn) if(!strcmp(name,#fn)) return (PS4GLProc)fn
  PROC(glGenQueries); PROC(glDeleteQueries); PROC(glIsQuery); PROC(glBeginQuery); PROC(glEndQuery); PROC(glGetQueryObjectiv); PROC(glGetQueryObjectuiv);
  PROC(glHint); PROC(glEnableClientState); PROC(glDisableClientState); PROC(glClientActiveTexture);
  if(!strcmp(name,"glClientActiveTextureARB")) return (PS4GLProc)glClientActiveTexture;
  PROC(glVertexPointer); PROC(glColorPointer); PROC(glNormalPointer); PROC(glTexCoordPointer); PROC(glOrtho);
  PROC(glCompressedTexImage2D); PROC(glCompressedTexSubImage2D);
  PROC(glMatrixMode); PROC(glLoadIdentity); PROC(glLoadMatrixf); PROC(glPushMatrix); PROC(glPopMatrix);
  PROC(glScalef); PROC(glTranslatef); PROC(glBegin); PROC(glEnd); PROC(glVertex3f); PROC(glColor3f); PROC(glColor4f);
  PROC(glMultiTexCoord3f);
  if(!strcmp(name,"glMultiTexCoord3fARB")) return (PS4GLProc)glMultiTexCoord3f;
  PROC(glTexCoord3f); PROC(glTexCoord2f); PROC(glAlphaFunc); PROC(glShadeModel); PROC(glCullFace); PROC(glFrontFace); PROC(glFlush); PROC(glFinish);
  PROC(glBindAttribLocation); PROC(glGetAttribLocation);
  PROC(glCreateShader); PROC(glShaderSource); PROC(glCompileShader); PROC(glReleaseShaderCompiler); PROC(glDeleteShader); PROC(glIsShader);
  PROC(glGetShaderiv); PROC(glGetShaderInfoLog); PROC(glGetShaderSource);
  PROC(glCreateProgram); PROC(glAttachShader); PROC(glDetachShader); PROC(glLinkProgram); PROC(glGetProgramInfoLog);
  PROC(glClearColor); PROC(glClear); PROC(glScissor); PROC(glViewport);
  PROC(glBlendFunc); PROC(glBlendFuncSeparate); PROC(glBlendEquation); PROC(glBlendEquationSeparate);
  PROC(glEnable); PROC(glDisable); PROC(glIsEnabled); PROC(glGetError);
  PROC(glPolygonOffset); PROC(glDepthMask); PROC(glGetBooleanv); PROC(glGetIntegerv); PROC(glGetString); PROC(glGetFloatv);
  PROC(glUseProgram); PROC(glDeleteProgram); PROC(glIsProgram);
  PROC(glInvalidateFramebuffer); PROC(glClearBufferfv); PROC(glClearBufferiv); PROC(glClearBufferfi); PROC(glDrawBuffers); PROC(glReadBuffer); PROC(glGenFramebuffers); PROC(glBindFramebuffer); PROC(glBlitFramebuffer);
  if(!strcmp(name,"glBlitFramebufferEXT"))return (void*)glBlitFramebuffer;
  PROC(glDeleteFramebuffers); PROC(glIsFramebuffer);
  PROC(glGenerateMipmap);
  PROC(glGenRenderbuffers); PROC(glBindRenderbuffer); PROC(glDeleteRenderbuffers); PROC(glIsRenderbuffer); PROC(glRenderbufferStorage); PROC(glGetRenderbufferParameteriv); PROC(glFramebufferRenderbuffer); PROC(glGetFramebufferAttachmentParameteriv);
  PROC(glFramebufferTexture2D); PROC(glFramebufferTextureLayer); PROC(glCheckFramebufferStatus);
  PROC(glGenSamplers); PROC(glDeleteSamplers); PROC(glBindSampler); PROC(glSamplerParameteri); PROC(glSamplerParameteriv); PROC(glSamplerParameterf); PROC(glSamplerParameterfv); PROC(glGetSamplerParameteriv); PROC(glGetSamplerParameterfv); PROC(glIsSampler);
  PROC(glTexStorage3D); PROC(glTexSubImage3D); PROC(glTexStorage2D); PROC(glGetTexParameteriv); PROC(glGetTexParameterfv); PROC(glTexParameteriv);
  PROC(glGenTextures); PROC(glBindTexture); PROC(glDeleteTextures); PROC(glIsTexture);
  PROC(glTexEnvi); PROC(glTexEnvfv); PROC(glActiveTexture); PROC(glPixelStorei); PROC(glReadPixels); PROC(glTexParameteri); PROC(glCopyTexSubImage2D); PROC(glCopyTexImage2D); PROC(glTexImage1D); PROC(glTexImage2D); PROC(glTexSubImage2D);
  PROC(glUniform2i); PROC(glUniform2iv); PROC(glUniform3i); PROC(glUniform3iv); PROC(glUniform4i); PROC(glUniform4iv); PROC(glUniform1ui); PROC(glUniform1uiv); PROC(glUniform2ui); PROC(glUniform2uiv); PROC(glUniform3ui); PROC(glUniform3uiv); PROC(glUniform4ui); PROC(glUniform4uiv);
  PROC(glUniform1i); PROC(glUniform1iv);
  PROC(glColorMask); PROC(glClearDepth); PROC(glClearStencil); PROC(glDepthFunc); PROC(glStencilFunc); PROC(glStencilOp); PROC(glStencilMask); PROC(glStencilFuncSeparate); PROC(glStencilOpSeparate); PROC(glStencilMaskSeparate);
  PROC(glGetUniformLocation); PROC(glUniform1f); PROC(glUniform2f); PROC(glUniform3f); PROC(glUniform4f);
  PROC(glUniform1fv); PROC(glUniform2fv); PROC(glUniform3fv); PROC(glUniform4fv); PROC(glUniformMatrix4fv);
  PROC(glGetProgramiv); PROC(glDrawArrays); PROC(glDrawElements);
  PROC(glGenBuffers); PROC(glBindBuffer); PROC(glDeleteBuffers); PROC(glIsBuffer);
  PROC(glFenceSync); PROC(glIsSync); PROC(glDeleteSync); PROC(glClientWaitSync); PROC(glWaitSync); PROC(glGetSynciv);
  PROC(glMapBufferRange); PROC(glUnmapBuffer); PROC(glFlushMappedBufferRange); PROC(glGetBufferPointerv);
  PROC(glCopyBufferSubData); PROC(glGetBufferParameteri64v);
  PROC(glBufferData); PROC(glBufferSubData); PROC(glGetBufferParameteriv);
  PROC(glDrawRangeElements); PROC(glVertexAttrib1f); PROC(glVertexAttrib1fv); PROC(glVertexAttrib2f); PROC(glVertexAttrib3f); PROC(glVertexAttrib4f);
  PROC(glVertexAttrib2fv); PROC(glVertexAttrib3fv); PROC(glVertexAttrib4fv);
  PROC(glBindBufferBase); PROC(glBindBufferRange); PROC(glGetIntegeri_v); PROC(glGetInteger64i_v); PROC(glGetUniformIndices); PROC(glGetActiveUniformsiv); PROC(glGetActiveUniform); PROC(glGetUniformBlockIndex); PROC(glUniformBlockBinding); PROC(glGetActiveUniformBlockiv); PROC(glGetActiveUniformBlockName);
  PROC(glGenVertexArrays); PROC(glBindVertexArray); PROC(glDeleteVertexArrays); PROC(glIsVertexArray);
  PROC(glVertexAttribDivisor); PROC(glDrawArraysInstanced); PROC(glDrawElementsInstanced);
  PROC(glVertexAttribIPointer); PROC(glVertexAttribI4i); PROC(glVertexAttribI4ui); PROC(glVertexAttribI4iv); PROC(glVertexAttribI4uiv);
  PROC(glVertexAttribPointer); PROC(glEnableVertexAttribArray); PROC(glDisableVertexAttribArray);
#undef PROC
  return NULL;
}

static PS4GLTexture *texture_name(PS4GLContext *ctx, GLuint name) {
  if(!name) return NULL;
  _Static_assert(PS4GL_MAX_TEXTURES<=UINT16_MAX,"slot hint width");
  uint16_t *slot=&ctx->texture_slots[name%PS4GL_MAX_TEXTURES];
  PS4GLTexture *candidate=&ctx->textures[*slot];
  if(candidate->name==name && !candidate->deleted)return candidate;
  for(unsigned i=0;i<PS4GL_MAX_TEXTURES;++i) if(ctx->textures[i].name==name && !ctx->textures[i].deleted) {
    *slot=(uint16_t)i;
    return &ctx->textures[i];
  }
  return NULL;
}
const PS4GLTexture *ps4glTextureAtUnit(PS4GLContext *ctx, unsigned unit) {
  return ctx && unit<PS4GL_TEXTURE_UNITS ? texture_name(ctx,ctx->texture_bindings[unit]) : NULL;
}
void glGenTextures(GLsizei count, GLuint *names) {
  if(!current) return;
  if(count<0 || (count && !names)) { error(GL_INVALID_VALUE); return; }
  unsigned available=0;
  for(unsigned i=0;i<PS4GL_MAX_TEXTURES;++i) available+=!current->textures[i].name;
  if((unsigned)count>available) { fprintf(stderr,"PS4GL texture record limit: requested=%d available=%u bytes=%zu\n",count,available,current->texture_bytes); error(GL_OUT_OF_MEMORY); return; }
  for(GLsizei n=0;n<count;++n) {
    while(current->next_texture && texture_name(current,current->next_texture)) ++current->next_texture;
    if(!current->next_texture) { error(GL_OUT_OF_MEMORY); return; }
    for(unsigned i=0;i<PS4GL_MAX_TEXTURES;++i) if(!current->textures[i].name) {
      names[n]=current->textures[i].name=current->next_texture++; break;
    }
  }
}
void glActiveTexture(GLenum unit) {
  if(!current) return;
  if(unit<GL_TEXTURE0 || unit>=GL_TEXTURE0+PS4GL_TEXTURE_UNITS) { error(GL_INVALID_ENUM); return; }
  current->active_texture=unit-GL_TEXTURE0;
}
const PS4GLTexture *ps4glVolumeAtUnit(PS4GLContext *ctx,unsigned unit){return ctx && unit<PS4GL_TEXTURE_UNITS?texture_name(ctx,ctx->volume_bindings[unit]):NULL;}
const PS4GLTexture *ps4glCubeAtUnit(PS4GLContext *ctx, unsigned unit) {
  return ctx && unit<PS4GL_TEXTURE_UNITS ? texture_name(ctx,ctx->cube_bindings[unit]) : NULL;
}
const PS4GLTexture *ps4glOneDimensionalAtUnit(PS4GLContext *ctx, unsigned unit) {
  return ctx && unit<PS4GL_TEXTURE_UNITS ? texture_name(ctx,ctx->one_dimensional_bindings[unit]) : NULL;
}
const PS4GLTexture *ps4glRectangleAtUnit(PS4GLContext *ctx, unsigned unit) {
  return ctx && unit<PS4GL_TEXTURE_UNITS ? texture_name(ctx,ctx->rectangle_bindings[unit]) : NULL;
}
void glBindTexture(GLenum target, GLuint name) {
  if(!current) return;
  if(target!=GL_TEXTURE_3D && target!=GL_TEXTURE_CUBE_MAP && target!=GL_TEXTURE_1D && target!=GL_TEXTURE_2D && target!=GL_TEXTURE_RECTANGLE) { error(GL_INVALID_ENUM); return; }
  if(name) {
    PS4GLTexture *t=texture_name(current,name);
    if(!t) for(unsigned i=0;i<PS4GL_MAX_TEXTURES;++i) if(!current->textures[i].name) {
      t=&current->textures[i]; t->name=name; break;
    }
    if(!t) { error(GL_OUT_OF_MEMORY); return; }
    if(t->created && t->target!=target) {error(GL_INVALID_OPERATION);return;}
    if(!t->created) {
      t->target=target;t->created=1; t->min_filter=GL_NEAREST_MIPMAP_LINEAR; t->mag_filter=GL_LINEAR;
      t->wrap_r=t->wrap_s=t->wrap_t=GL_REPEAT;
      if(target==GL_TEXTURE_RECTANGLE) {t->min_filter=GL_LINEAR;t->wrap_s=t->wrap_t=GL_CLAMP_TO_EDGE;}
    }
  }
  if(target==GL_TEXTURE_3D) current->volume_bindings[current->active_texture]=name;
  else if(target==GL_TEXTURE_CUBE_MAP) current->cube_bindings[current->active_texture]=name;
  else if(target==GL_TEXTURE_1D) current->one_dimensional_bindings[current->active_texture]=name;
  else if(target==GL_TEXTURE_RECTANGLE) current->rectangle_bindings[current->active_texture]=name;
  else current->texture_bindings[current->active_texture]=name;
}
GLboolean glIsTexture(GLuint name) {
  PS4GLTexture *t=current ? texture_name(current,name) : NULL; return t && t->created;
}
/* An unbound FBO retains the object, even after its name becomes reusable. */
static void collect_deleted_textures(PS4GLContext *ctx) {
  for(unsigned i=0;i<PS4GL_MAX_TEXTURES;++i) if(ctx->textures[i].deleted) {
    int attached=0;
    for(unsigned f=0;f<PS4GL_MAX_FRAMEBUFFERS;++f)for(unsigned a=0;a<PS4GL_MAX_DRAW_BUFFERS;++a)if(ctx->framebuffers[f].colors[a].texture_slot==i+1)attached=1;
    if(attached) continue;
    PS4GLTexture *t=&ctx->textures[i];
    ctx->texture_bytes-=(size_t)t->width*t->height*4+t->mip_bytes;
    ps4glBufferFree(t->pixels); ps4glBufferFree(t->mip_pixels); *t=(PS4GLTexture){0};
  }
}
void glDeleteTextures(GLsizei count, const GLuint *names) {
  if(!current) return;
  if(count<0 || (count && !names)) { error(GL_INVALID_VALUE); return; }
  for(GLsizei n=0;n<count;++n) {
    PS4GLTexture *t=texture_name(current,names[n]); if(!t) continue;
    unsigned slot=(unsigned)(t-current->textures)+1;
    for(unsigned f=0;f<PS4GL_MAX_FRAMEBUFFERS;++f) {
      PS4GLFramebuffer *fb=&current->framebuffers[f];
      if(fb->name==current->framebuffer || fb->name==current->read_framebuffer)for(unsigned a=0;a<PS4GL_MAX_DRAW_BUFFERS;++a)if(fb->colors[a].texture_slot==slot){
        end_target();destroy_framebuffer_slice(&fb->colors[a]);fb->colors[a].texture=0;fb->colors[a].texture_slot=0;
      }
    }
    for(unsigned u=0;u<PS4GL_TEXTURE_UNITS;++u) {
      if(current->texture_bindings[u]==names[n]) current->texture_bindings[u]=0;
      if(current->volume_bindings[u]==names[n]) current->volume_bindings[u]=0;
      if(current->cube_bindings[u]==names[n]) current->cube_bindings[u]=0;
      if(current->one_dimensional_bindings[u]==names[n]) current->one_dimensional_bindings[u]=0;
      if(current->rectangle_bindings[u]==names[n]) current->rectangle_bindings[u]=0;
    }
    t->deleted=GL_TRUE;
  }
  collect_deleted_textures(current);
}
void ps4glDestroyTextures(PS4GLContext *ctx) {
  if(!ctx) return;
  for(unsigned i=0;i<PS4GL_MAX_FRAMEBUFFERS;++i)for(unsigned a=0;a<PS4GL_MAX_DRAW_BUFFERS;++a)destroy_framebuffer_slice(&ctx->framebuffers[i].colors[a]);
  for(unsigned i=0;i<PS4GL_MAX_TEXTURES;++i) { ps4glBufferFree(ctx->textures[i].pixels); ps4glBufferFree(ctx->textures[i].mip_pixels); ctx->textures[i]=(PS4GLTexture){0}; }
  memset(ctx->volume_bindings,0,sizeof(ctx->volume_bindings));
  memset(ctx->texture_bindings,0,sizeof(ctx->texture_bindings)); ctx->texture_bytes=0;
}
static PS4GLTexture *bound_texture(GLenum target) {
  if(target!=GL_TEXTURE_3D && target!=GL_TEXTURE_CUBE_MAP && target!=GL_TEXTURE_1D && target!=GL_TEXTURE_2D && target!=GL_TEXTURE_RECTANGLE) { error(GL_INVALID_ENUM); return NULL; }
  PS4GLTexture *t=texture_name(current,target==GL_TEXTURE_3D ? current->volume_bindings[current->active_texture] : target==GL_TEXTURE_CUBE_MAP ? current->cube_bindings[current->active_texture] : target==GL_TEXTURE_1D ? current->one_dimensional_bindings[current->active_texture] : target==GL_TEXTURE_RECTANGLE ? current->rectangle_bindings[current->active_texture] : current->texture_bindings[current->active_texture]);
  if(!t) error(GL_INVALID_OPERATION);
  return t;
}
/* Cube storage is a packed CPU mip chain, as for cube framebuffer slices.
 * Complete the source before copying real pixels; never reinterpret a cube as
 * a tall 2D GPU target. Readback is deliberately synchronous until subviews
 * provide an ordered GPU-to-cube transfer path. */
static unsigned char* slice_pixels(PS4GLTexture*,unsigned,unsigned,unsigned*);
static void copy_cube_sub_image(GLenum target,GLint level,GLint dx,GLint dy,GLint x,GLint y,GLsizei width,GLsizei height){
  PS4GLTexture* t=bound_texture(GL_TEXTURE_CUBE_MAP);if(!t)return;
  unsigned tw=0;unsigned char* destination=level<0?NULL:slice_pixels(t,target-GL_TEXTURE_CUBE_MAP_POSITIVE_X,(unsigned)level,&tw);
  if(!destination || dx<0 || dy<0 || x<0 || y<0 || width<0 || height<0 || (unsigned)dx>tw || (unsigned)dy>tw || (unsigned)width>tw-(unsigned)dx || (unsigned)height>tw-(unsigned)dy){error(GL_INVALID_VALUE);return;}
  if(!width || !height)return;
  if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){error(GL_INVALID_FRAMEBUFFER_OPERATION);return;}
  if((t->internal_format!=GL_RGBA && t->internal_format!=GL_RGBA8 && t->internal_format!=GL_RGB10_A2) || framebuffer_has_texture(current,t->name)){error(GL_INVALID_OPERATION);return;}
  if(current->next_texture_revision==UINT64_MAX){error(GL_OUT_OF_MEMORY);return;}
  if(!current->command && current->begin_frame && !current->begin_frame(current)){error(GL_INVALID_OPERATION);return;}
  if(!prepare_target()){error(GL_INVALID_OPERATION);return;}
  PS4GLTexture* source=ps4glFramebufferTextureObject(current);
  unsigned sw=source?source->width:current->width,sh=source?source->height:current->height;
  if((unsigned)x>sw || (unsigned)y>sh || (unsigned)width>sw-(unsigned)x || (unsigned)height>sh-(unsigned)y){error(GL_INVALID_VALUE);return;}
  if(source && source->internal_format!=GL_RGBA && source->internal_format!=GL_RGBA8 && source->internal_format!=GL_RGB10_A2){error(GL_INVALID_OPERATION);return;}
  size_t bytes=(size_t)sw*sh*4;
  unsigned char* pixels=ps4glBufferAlloc(bytes);if(!pixels){error(GL_OUT_OF_MEMORY);return;}
  VkImage display=current->default_image;
  int ok=finish_current_commands() && (source?
    (current->capture_texture && current->capture_texture(current,source,pixels)):
    ps4glReadNativeImage(current,display,sw,sh,pixels));
  if(ok){
    for(GLsizei row=0;row<height;++row){unsigned sy=source?(unsigned)(y+row):sh-1-(unsigned)(y+row);
      unsigned char* dst=destination+((size_t)(dy+row)*tw+dx)*4;
      const unsigned char* src=pixels+((size_t)sy*sw+x)*4;
      int source_packed=source && source->internal_format==GL_RGB10_A2,dest_packed=t->internal_format==GL_RGB10_A2;
      if(source_packed==dest_packed)memcpy(dst,src,(size_t)width*4);
      else for(GLsizei column=0;column<width;++column){
        if(dest_packed){uint32_t value=0;for(unsigned k=0;k<3;++k)value|=((src[column*4+k]*1023u+127)/255)<<(k*10);
          value|=((src[column*4+3]*3u+127)/255)<<30;memcpy(dst+column*4,&value,4);
        }else{uint32_t value;memcpy(&value,src+column*4,4);for(unsigned k=0;k<3;++k)dst[column*4+k]=(((value>>(k*10))&1023)*255+511)/1023;dst[column*4+3]=(value>>30)*85;}
      }}
    t->revision=++current->next_texture_revision;if(!level)t->cpu_contents_defined=GL_TRUE;
  }else error(GL_INVALID_OPERATION);
  ps4glBufferFree(pixels);
}
static void copy_tex_sub_image_selected(GLenum target, GLint level, GLint dx, GLint dy, GLint x, GLint y, GLsizei width, GLsizei height) {
  if(!fixed_outside()) return;
  if(target>=GL_TEXTURE_CUBE_MAP_POSITIVE_X && target<GL_TEXTURE_CUBE_MAP_POSITIVE_X+6){copy_cube_sub_image(target,level,dx,dy,x,y,width,height);return;}
  if(target!=GL_TEXTURE_2D && target!=GL_TEXTURE_RECTANGLE) {error(GL_INVALID_ENUM);return;}
  PS4GLTexture *t=bound_texture(target);if(!t) return;
  if(level || dx<0 || dy<0 || x<0 || y<0 || width<0 || height<0 || dx>t->width || dy>t->height || width>t->width-dx || height>t->height-dy) {error(GL_INVALID_VALUE);return;}
  if(!width || !height) return;
  if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){error(GL_INVALID_FRAMEBUFFER_OPERATION);return;}
  if(!current->copy_texture || (t->internal_format!=GL_RGBA && t->internal_format!=GL_RGBA8) || ps4glFramebufferSamplesTexture(current,t)) {error(GL_INVALID_OPERATION);return;}
  if(!current->command && current->begin_frame && !current->begin_frame(current)) {error(GL_INVALID_OPERATION);return;}
  if(!current->command || !current->copy_texture(current,t,dx,dy,x,y,width,height)) {if(!current->error) error(GL_INVALID_OPERATION);}
}
void glCopyTexSubImage2D(GLenum target,GLint level,GLint dx,GLint dy,GLint x,GLint y,GLsizei width,GLsizei height){
  if(!current)return;GLuint draw=current->framebuffer;int changed=draw!=current->read_framebuffer;
  if(changed && !end_target())return;
  current->framebuffer=current->read_framebuffer;
  PS4GLFramebuffer* reader=framebuffer_name(current,current->framebuffer);
  current->read_color_override=reader?reader->read_buffer:0;
  copy_tex_sub_image_selected(target,level,dx,dy,x,y,width,height);
  if(changed)end_target();current->read_color_override=0;current->framebuffer=draw;
}
static void read_pixels_selected(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void *data) {
  if(!current) return;
  if(format!=GL_RGBA || (type!=GL_UNSIGNED_BYTE && type!=GL_UNSIGNED_INT_2_10_10_10_REV)) { error(GL_INVALID_ENUM); return; }
  if(x<0 || y<0 || width<0 || height<0) { error(GL_INVALID_VALUE); return; }
  if(!width || !height) return;
  if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){error(GL_INVALID_FRAMEBUFFER_OPERATION);return;}
  if(!data || !current->read_pixels || !current->framebuffer || current->command) { error(GL_INVALID_OPERATION); return; }
  PS4GLTexture* texture=ps4glFramebufferTextureObject(current);
  int packed=texture && texture->internal_format==GL_RGB10_A2;
  if(type==GL_UNSIGNED_INT_2_10_10_10_REV && !packed){error(GL_INVALID_OPERATION);return;}
  if(!current->read_pixels(current,x,y,width,height,data)){if(!current->error)error(GL_INVALID_OPERATION);return;}
  if(packed && type==GL_UNSIGNED_BYTE){
    size_t stride=((size_t)width*4+current->pack_alignment-1)&~(size_t)(current->pack_alignment-1);
    for(GLsizei j=0;j<height;++j)for(GLsizei i=0;i<width;++i){
      unsigned char* out=(unsigned char*)data+j*stride+(size_t)i*4;uint32_t value;memcpy(&value,out,4);
      for(unsigned k=0;k<3;++k)out[k]=(((value>>(k*10))&1023)*255+511)/1023;
      out[3]=(value>>30)*85;
    }
  }
}
void glPixelStorei(GLenum pname, GLint value) {
  if(!current) return;
  if(pname!=GL_UNPACK_ALIGNMENT && pname!=GL_PACK_ALIGNMENT) { error(GL_INVALID_ENUM); return; }
  if(value!=1 && value!=2 && value!=4 && value!=8) { error(GL_INVALID_VALUE); return; }
  if(pname==GL_PACK_ALIGNMENT) current->pack_alignment=(unsigned)value;
  else current->unpack_alignment=(unsigned)value;
}
void glReadPixels(GLint x,GLint y,GLsizei width,GLsizei height,GLenum format,GLenum type,void* data){
  if(!current)return;GLuint draw=current->framebuffer;
  if(draw!=current->read_framebuffer && !end_target())return;
  current->framebuffer=current->read_framebuffer;
  PS4GLFramebuffer* reader=framebuffer_name(current,current->framebuffer);
  current->read_color_override=reader?reader->read_buffer:0;
  read_pixels_selected(x,y,width,height,format,type,data);
  current->read_color_override=0;current->framebuffer=draw;
}
void glTexParameteri(GLenum target, GLenum pname, GLint value) {
  if(!current) return;
  PS4GLTexture *t=bound_texture(target); if(!t) return;
  if(target==GL_TEXTURE_RECTANGLE && ((pname==GL_TEXTURE_MIN_FILTER && value!=GL_NEAREST && value!=GL_LINEAR) || ((pname==GL_TEXTURE_WRAP_S || pname==GL_TEXTURE_WRAP_T) && value!=GL_CLAMP_TO_EDGE))) {error(GL_INVALID_ENUM);return;}
  if(pname==GL_TEXTURE_MIN_FILTER || pname==GL_TEXTURE_MAG_FILTER) {
    if(value!=GL_NEAREST && value!=GL_LINEAR && !(pname==GL_TEXTURE_MIN_FILTER && value>=GL_NEAREST_MIPMAP_NEAREST && value<=GL_LINEAR_MIPMAP_LINEAR)) {
      error(GL_INVALID_ENUM); return;
    }
    if(pname==GL_TEXTURE_MIN_FILTER) t->min_filter=value; else t->mag_filter=value;
  } else if(pname==GL_TEXTURE_WRAP_S || pname==GL_TEXTURE_WRAP_T || pname==GL_TEXTURE_WRAP_R) {
    if(value!=GL_REPEAT && value!=GL_CLAMP_TO_EDGE) { error(GL_INVALID_ENUM); return; }
    if(pname==GL_TEXTURE_WRAP_S) t->wrap_s=value; else if(pname==GL_TEXTURE_WRAP_T) t->wrap_t=value; else t->wrap_r=value;
  } else error(GL_INVALID_ENUM);
}
/* Byte uploads normalize to RGBA8; packed RGB10 uploads keep their words. */
static unsigned texture_pixel_bytes(GLenum format, GLenum type) {
  if(format!=GL_BGR && format!=GL_BGRA && format!=GL_RED && format!=GL_RG && format!=GL_RGB && format!=GL_RGBA && format!=GL_ALPHA && format!=GL_LUMINANCE && format!=GL_LUMINANCE_ALPHA) { error(GL_INVALID_ENUM); return 0; }
  if(type==GL_UNSIGNED_BYTE) return (format==GL_RGB || format==GL_BGR) ? 3 : (format==GL_RGBA || format==GL_BGRA) ? 4 : (format==GL_LUMINANCE_ALPHA || format==GL_RG) ? 2 : 1;
  if(type==GL_UNSIGNED_SHORT_5_5_5_1){if(format==GL_RGBA)return 2;error(GL_INVALID_OPERATION);return 0;}
  if(type==GL_UNSIGNED_SHORT_5_6_5) {
    if(format==GL_RGB) return 2;
    error(GL_INVALID_OPERATION); return 0;
  }
  error(GL_INVALID_ENUM); return 0;
}
static void texture_copy(unsigned char *dst, size_t dst_stride, const void *pixels,
                         GLsizei width, GLsizei height, unsigned bpp, GLenum format, GLenum internal) {
  GLboolean rgb=internal==GL_RGB || internal==GL_RGB8;
  size_t row=(size_t)width*bpp;
  size_t stride=(row+current->unpack_alignment-1)&~(size_t)(current->unpack_alignment-1);
  if(format==GL_RGBA && bpp==4 && (internal==GL_RGBA || internal==GL_RGBA8 || internal==GL_RGB10_A2)) {
    for(GLsizei y=0;y<height;++y)
      memcpy(dst+(size_t)y*dst_stride,(const unsigned char *)pixels+(size_t)y*stride,row);
    return;
  }
  for(GLsizei y=0;y<height;++y) for(GLsizei x=0;x<width;++x) {
    const unsigned char *src=(const unsigned char *)pixels+(size_t)y*stride+(size_t)x*bpp;
    unsigned char *out=dst+(size_t)y*dst_stride+(size_t)x*4;
    if(format==GL_BGR || format==GL_BGRA) {out[0]=src[2];out[1]=src[1];out[2]=src[0];out[3]=format==GL_BGRA ? src[3] : 255;}
    else if(format==GL_RED || format==GL_RG) {out[0]=src[0];out[1]=format==GL_RG ? src[1] : 0;out[2]=0;out[3]=255;}
    else if(format==GL_ALPHA) { out[0]=out[1]=out[2]=0; out[3]=src[0]; }
    else if(format==GL_LUMINANCE || format==GL_LUMINANCE_ALPHA) {
      out[0]=out[1]=out[2]=src[0]; out[3]=format==GL_LUMINANCE_ALPHA ? src[1] : 255;
    } else if(bpp==2) {
      uint16_t packed; memcpy(&packed,src,2); /* Unaligned client pointers are valid. */
      if(format==GL_RGBA){
        out[0]=(((packed>>11)&31)*255+15)/31;out[1]=(((packed>>6)&31)*255+15)/31;
        out[2]=(((packed>>1)&31)*255+15)/31;out[3]=(packed&1)?255:0;
      }else{
      out[0]=(unsigned char)((((packed>>11)&31)*255+15)/31);
      out[1]=(unsigned char)((((packed>>5)&63)*255+31)/63);
      out[2]=(unsigned char)(((packed&31)*255+15)/31);out[3]=255;
      }
    } else memcpy(out,src,3);
    if((format==GL_RGB || format==GL_RGBA) && bpp!=2) out[3]=bpp==4 ? src[3] : 255;
    if(rgb) out[3]=255;
    if(internal==GL_RED || internal==GL_RG || internal==GL_R8 || internal==GL_RG8) {if(internal==GL_RED || internal==GL_R8) out[1]=0;out[2]=0;out[3]=255;}
    if(internal==GL_ALPHA) out[0]=out[1]=out[2]=0;
    if(internal==GL_LUMINANCE || internal==GL_LUMINANCE_ALPHA) out[1]=out[2]=out[0];
    if(internal==GL_LUMINANCE) out[3]=255;
  }
}
static void texture_image(GLenum target, GLint level, GLint internal, GLsizei width, GLsizei height,
                  GLint border, GLenum format, GLenum type, const void *pixels) {
  if(!current) return;
  int face=target>=GL_TEXTURE_CUBE_MAP_POSITIVE_X && target<GL_TEXTURE_CUBE_MAP_POSITIVE_X+6 ? (int)(target-GL_TEXTURE_CUBE_MAP_POSITIVE_X) : -1;
  PS4GLTexture *t=bound_texture(face>=0 ? GL_TEXTURE_CUBE_MAP : target); if(!t) return;
  if(t->immutable){error(GL_INVALID_OPERATION);return;}
  if(level || border || width<0 || height<0 || width>PS4GL_TEXTURE_LIMIT || height>PS4GL_TEXTURE_LIMIT) { error(GL_INVALID_VALUE); return; }
  if(internal!=GL_R8 && internal!=GL_RG8 && internal!=GL_RED && internal!=GL_RG && internal!=GL_RGB && internal!=GL_RGB8 && internal!=GL_RGBA && internal!=GL_RGBA8 && internal!=GL_ALPHA && internal!=GL_LUMINANCE && internal!=GL_LUMINANCE_ALPHA) { error(GL_INVALID_ENUM); return; }
  if(face>=0 && (width<=0 || width!=height || height>256 || (t->pixels && (t->width!=width || t->internal_format!=(GLenum)internal)))) {error(GL_INVALID_VALUE);return;}
  unsigned bpp=texture_pixel_bytes(format,type); if(!bpp) return;
  GLboolean rgb=internal==GL_RGB || internal==GL_RGB8;
  GLsizei storage_height=face>=0 ? height*6 : height;
  size_t bytes=(size_t)width*storage_height*4, old=(size_t)t->width*t->height*4;
  if(bytes>PS4GL_CPU_TEXTURE_BUDGET-(current->texture_bytes-old)) { fprintf(stderr,"PS4GL texture budget: texture=%u size=%dx%d requested=%zu resident=%zu limit=%u\n",t->name,width,height,bytes,current->texture_bytes,(unsigned)PS4GL_CPU_TEXTURE_BUDGET); error(GL_OUT_OF_MEMORY); return; }
  if(current->next_texture_revision==UINT64_MAX) { error(GL_OUT_OF_MEMORY); return; }
  unsigned char *copy=bytes ? ps4glBufferAllocZero(bytes) : NULL;
  if(bytes && !copy) { error(GL_OUT_OF_MEMORY); return; }
  if(face>=0 && t->pixels) memcpy(copy,t->pixels,bytes);
  unsigned char *destination=copy ? copy+(face>=0 ? (size_t)face*width*height*4 : 0) : NULL;
  if(pixels && bytes) texture_copy(destination,(size_t)width*4,pixels,width,height,bpp,format,internal);
  else if(rgb || ps4glFormatMask(internal)!=15) for(size_t i=3;i<(size_t)width*height*4;i+=4) destination[i]=255;
  end_target(); t->render_target=0; t->revision=++current->next_texture_revision;
  ps4glBufferFree(t->pixels); t->compressed_storage=GL_FALSE; t->compressed_format=0; t->cpu_contents_defined=pixels!=NULL || ps4glFormatMask(internal)!=15; t->rgb_storage=rgb; t->internal_format=internal; t->pixels=copy; t->width=width; t->height=storage_height;if(face>=0)t->cube_faces|=1u<<face; current->texture_bytes+=bytes; current->texture_bytes-=old;
  if(cordial_resource_event && pixels && bytes)cordial_resource_event(GL_PIXELS,t->name,t->revision,0,pixels,(size_t)width*height*bpp);
}
void glTexImage1D(GLenum target, GLint level, GLint internal, GLsizei width, GLint border, GLenum format, GLenum type, const void *pixels) {
  if(target!=GL_TEXTURE_1D) {error(GL_INVALID_ENUM);return;}
  texture_image(target,level,internal,width,1,border,format,type,pixels);
}
void glTexImage2D(GLenum target, GLint level, GLint internal, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void *pixels) {
  if(target==GL_TEXTURE_3D || target==GL_TEXTURE_1D || target==GL_TEXTURE_CUBE_MAP) {error(GL_INVALID_ENUM);return;}
  texture_image(target,level,internal,width,height,border,format,type,pixels);
}
#include "ps4gl-storage.inc"
#include "ps4gl-volume.inc"
#include "ps4gl-mipmap.inc"
/* Allocate and copy on the GPU using the same bounded RGBA path as subimages.
 * Other internal formats remain explicit errors until their conversion exists. */
static void copy_tex_image_selected(GLenum target, GLint level, GLenum internal, GLint x, GLint y,
                      GLsizei width, GLsizei height, GLint border) {
  if(!fixed_outside()) return;
  if(target!=GL_TEXTURE_2D && target!=GL_TEXTURE_RECTANGLE) {error(GL_INVALID_ENUM);return;}
  if(internal!=GL_RGBA && internal!=GL_RGBA8) {error(GL_INVALID_ENUM);return;}
  PS4GLTexture *t=bound_texture(target); if(!t) return;
  if(level || border || x<0 || y<0 || width<0 || height<0 || width>PS4GL_TEXTURE_LIMIT || height>PS4GL_TEXTURE_LIMIT) {error(GL_INVALID_VALUE);return;}
  if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){error(GL_INVALID_FRAMEBUFFER_OPERATION);return;}
  PS4GLTexture *source=ps4glFramebufferTextureObject(current);
  int sw=source ? source->width : current->width, sh=source ? source->height : current->height;
  if(x>sw || y>sh || width>sw-x || height>sh-y) {error(GL_INVALID_VALUE);return;}
  if(t==source || !current->copy_texture) {error(GL_INVALID_OPERATION);return;}
  uint64_t revision=t->revision;
  glTexImage2D(target,0,internal,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
  if(t->revision==revision) return; /* Allocation/validation failed; preserve its error. */
  glCopyTexSubImage2D(target,0,0,0,x,y,width,height);
}
void glCopyTexImage2D(GLenum target,GLint level,GLenum internal,GLint x,GLint y,GLsizei width,GLsizei height,GLint border){
  if(!current)return;GLuint draw=current->framebuffer;int changed=draw!=current->read_framebuffer;
  if(changed && !end_target())return;
  current->framebuffer=current->read_framebuffer;
  PS4GLFramebuffer* reader=framebuffer_name(current,current->framebuffer);
  current->read_color_override=reader?reader->read_buffer:0;
  copy_tex_image_selected(target,level,internal,x,y,width,height,border);
  if(changed)end_target();current->read_color_override=0;current->framebuffer=draw;
}
void glTexSubImage2D(GLenum target, GLint level, GLint x, GLint y, GLsizei width, GLsizei height,
                     GLenum format, GLenum type, const void *pixels) {
  if(!current) return;
  int face=target>=GL_TEXTURE_CUBE_MAP_POSITIVE_X && target<GL_TEXTURE_CUBE_MAP_POSITIVE_X+6?(int)(target-GL_TEXTURE_CUBE_MAP_POSITIVE_X):-1;
  if(face<0 && target!=GL_TEXTURE_2D && target!=GL_TEXTURE_RECTANGLE) { error(GL_INVALID_ENUM); return; }
  PS4GLTexture *t=bound_texture(face>=0?GL_TEXTURE_CUBE_MAP:target); if(!t) return;
  if(face>=0 && framebuffer_has_texture(current,t->name))end_target();
  int packed=t->internal_format==GL_RGB10_A2;
  if(packed && (format!=GL_RGBA || type!=GL_UNSIGNED_INT_2_10_10_10_REV)){error(GL_INVALID_OPERATION);return;}
  unsigned bpp=packed?4:texture_pixel_bytes(format,type); if(!bpp) return;
  if(level<0 || (level && (!t->immutable || (unsigned)level>=t->immutable_levels))){error(GL_INVALID_VALUE);return;}
  unsigned faces=face>=0?6:1;
  if(face>=0 && !(t->cube_faces&(1u<<face))){error(GL_INVALID_OPERATION);return;}
  unsigned tw=t->width,th=t->height/faces;size_t offset=0;
  for(GLint i=1;i<=level;++i){tw=tw>1?tw/2:1;th=th>1?th/2:1;if(i<level)offset+=(size_t)tw*th*4*faces;}
  if(x<0 || y<0 || width<0 || height<0 || (unsigned)x>tw || (unsigned)y>th || (unsigned)width>tw-(unsigned)x || (unsigned)height>th-(unsigned)y){error(GL_INVALID_VALUE);return;}
  if(t->immutable && !packed && !((t->internal_format==GL_RGB5_A1 || t->internal_format==GL_RGBA8) && format==GL_RGBA && type==GL_UNSIGNED_SHORT_5_5_5_1) && (type!=GL_UNSIGNED_BYTE || format!=(t->internal_format==GL_R8?GL_RED:t->internal_format==GL_RG8?GL_RG:t->internal_format==GL_RGB8?GL_RGB:GL_RGBA))){error(GL_INVALID_OPERATION);return;}
  if(!width || !height) return;
  if(t->render_target) { error(GL_INVALID_OPERATION); return; }
  if(!pixels || !t->pixels) { error(GL_INVALID_OPERATION); return; }
  if(current->next_texture_revision==UINT64_MAX) { error(GL_OUT_OF_MEMORY); return; }
  t->revision=++current->next_texture_revision; if(!level)t->cpu_contents_defined=GL_TRUE;
  unsigned char *destination=level?t->mip_pixels+offset:t->pixels;
  if(face>=0)destination+=(size_t)face*tw*th*4;
  texture_copy(destination+((size_t)y*tw+x)*4,(size_t)tw*4,pixels,width,height,bpp,format,t->internal_format);
  if(cordial_resource_event)cordial_resource_event(GL_PIXELS,t->name,t->revision,0,pixels,(size_t)width*height*bpp);
}

static PS4GLFramebuffer *framebuffer_name(PS4GLContext *ctx, GLuint name) {
  if(!name) return NULL;
  for(unsigned i=0;i<PS4GL_MAX_FRAMEBUFFERS;++i) if(ctx->framebuffers[i].name==name) return &ctx->framebuffers[i];
  return NULL;
}
/* A cube attachment is a real 2D render target for one face/mip. Synchronize
 * its completed GPU writes into the parent's packed CPU chain on target switch.
 * This deliberately uses readback until the native backend has image subviews. */
static unsigned char* slice_pixels(PS4GLTexture* t,unsigned face,unsigned level,unsigned* width){
  if(t->target!=GL_TEXTURE_CUBE_MAP || face>=6 || level>=t->mip_count || t->cube_faces!=63)return NULL;
  unsigned w=t->width;size_t offset=0;
  for(unsigned i=1;i<=level;++i){w=w>1?w/2:1;if(i<level)offset+=(size_t)w*w*6*4;}
  *width=w;return (level?t->mip_pixels+offset:t->pixels)+(size_t)face*w*w*4;
}
/* Keep rectangular volume slices separate from cube face packing. GPU writes
 * are copied back before changing targets so later sampling sees the new mip. */
static unsigned char* attachment_pixels(PS4GLTexture* t,unsigned layer,unsigned level,unsigned* width,unsigned* height){
  if(t->target==GL_TEXTURE_CUBE_MAP){unsigned char* p=slice_pixels(t,layer,level,width);*height=*width;return p;}
  if(t->target!=GL_TEXTURE_3D || !t->volume_depth || level>=t->mip_count)return NULL;
  unsigned w=t->width,h=t->height/t->volume_depth,d=t->volume_depth;size_t offset=0;
  for(unsigned i=1;i<=level;++i){w=w>1?w/2:1;h=h>1?h/2:1;d=d>1?d/2:1;if(i<level)offset+=(size_t)w*h*d*4;}
  if(layer>=d || !(level?t->mip_pixels:t->pixels))return NULL;
  *width=w;*height=h;return (level?t->mip_pixels+offset:t->pixels)+(size_t)layer*w*h*4;
}
static void destroy_framebuffer_slice(PS4GLColorAttachment* f){
  if(f->slice){ps4glBufferFree(f->slice->pixels);free(f->slice);f->slice=NULL;}f->slice_revision=0;
}
static int sync_framebuffer_slice(PS4GLContext* ctx){
  PS4GLFramebuffer* fb=framebuffer_name(ctx,ctx->framebuffer);
  if(!fb)return 1;
  for(unsigned attachment=0;attachment<PS4GL_MAX_DRAW_BUFFERS;++attachment){
  PS4GLColorAttachment* f=&fb->colors[attachment];
  if(!f->slice || !f->slice->render_target || f->slice->cpu_contents_defined)continue;
  if(!f->texture_slot || !ctx->sync_texture || !ctx->sync_texture(ctx,f->slice))return 0;
  PS4GLTexture* parent=&ctx->textures[f->texture_slot-1];unsigned width=0,height=0;
  unsigned char* destination=attachment_pixels(parent,f->slice_face,f->slice_level,&width,&height);
  if(!destination || width!=(unsigned)f->slice->width || height!=(unsigned)f->slice->height || ctx->next_texture_revision==UINT64_MAX)return 0;
  memcpy(destination,f->slice->pixels,(size_t)width*height*4);
  parent->revision=++ctx->next_texture_revision;f->slice_revision=parent->revision;
  }
  return 1;
}
static PS4GLTexture* framebuffer_slice(PS4GLContext* ctx,PS4GLColorAttachment* f,PS4GLTexture* parent){
  if(parent->target!=GL_TEXTURE_CUBE_MAP && parent->target!=GL_TEXTURE_3D)return parent;
  unsigned width=0,height=0;unsigned char* source=attachment_pixels(parent,f->slice_face,f->slice_level,&width,&height);if(!source)return NULL;
  if(!f->slice){f->slice=calloc(1,sizeof(*f->slice));if(!f->slice)return NULL;}
  if(f->slice_revision!=parent->revision){
    unsigned char* data=ps4glBufferAlloc((size_t)width*height*4);if(!data)return NULL;
    memcpy(data,source,(size_t)width*height*4);ps4glBufferFree(f->slice->pixels);
    *f->slice=(PS4GLTexture){.pixels=data,.width=width,.height=height,.internal_format=parent->internal_format,.target=GL_TEXTURE_2D,
      .cpu_contents_defined=GL_TRUE,.rgb_storage=parent->rgb_storage,.revision=parent->revision};
    f->slice_revision=parent->revision;
  }
  return f->slice;
}
PS4GLTexture *ps4glFramebufferColorObject(PS4GLContext *ctx,unsigned attachment) {
  if(!ctx || !ctx->framebuffer || attachment>=PS4GL_MAX_DRAW_BUFFERS)return NULL;
  PS4GLFramebuffer* fb=framebuffer_name(ctx,ctx->framebuffer);if(!fb)return NULL;
  PS4GLColorAttachment* f=&fb->colors[attachment];
  if(f->renderbuffer_slot && f->renderbuffer_slot<=PS4GL_MAX_RENDERBUFFERS)return &ctx->renderbuffers[f->renderbuffer_slot-1].storage;
  return f->texture_slot && f->texture_slot<=PS4GL_MAX_TEXTURES ? framebuffer_slice(ctx,f,&ctx->textures[f->texture_slot-1]) : NULL;
}
PS4GLTexture *ps4glFramebufferTextureObject(PS4GLContext *ctx) {
  return ps4glFramebufferColorObject(ctx,ctx?ctx->read_color_override:0);
}
int ps4glFramebufferSamplesTexture(PS4GLContext* ctx,const PS4GLTexture* texture){
  for(unsigned i=0;i<PS4GL_MAX_DRAW_BUFFERS;++i)if(texture && texture==ps4glFramebufferColorObject(ctx,i))return 1;
  return 0;
}
unsigned ps4glDrawBufferMask(const PS4GLContext* ctx){
  if(!ctx->framebuffer)return !ctx->default_draw_disabled;
  for(unsigned i=0;i<PS4GL_MAX_FRAMEBUFFERS;++i)if(ctx->framebuffers[i].name==ctx->framebuffer)
    return (!ctx->framebuffers[i].draw_disabled)|ctx->framebuffers[i].extra_draw_mask;
  return 0;
}
unsigned ps4glReadBufferIndex(const PS4GLContext* ctx){
  if(!ctx->framebuffer)return ctx->default_read_disabled?UINT32_MAX:0;
  for(unsigned i=0;i<PS4GL_MAX_FRAMEBUFFERS;++i)if(ctx->framebuffers[i].name==ctx->framebuffer)return ctx->framebuffers[i].read_buffer;
  return UINT32_MAX;
}
GLuint ps4glFramebufferTexture(const PS4GLContext *ctx) {
  if(!ctx || !ctx->framebuffer) return 0;
  for(unsigned i=0;i<PS4GL_MAX_FRAMEBUFFERS;++i) if(ctx->framebuffers[i].name==ctx->framebuffer) return ctx->read_color_override<PS4GL_MAX_DRAW_BUFFERS?ctx->framebuffers[i].colors[ctx->read_color_override].texture:0;
  return 0;
}
int ps4glHasDepthStencil(PS4GLContext *ctx) {
  if(!ctx->framebuffer)return ctx->default_depth_stencil?3:0;
  PS4GLFramebuffer* f=framebuffer_name(ctx,ctx->framebuffer);
  if(!f)return 0;
  if(f->depth_slot || f->stencil_slot)return (f->depth_slot?1:0)|(f->stencil_slot?2:0);
  PS4GLTexture* t=ps4glFramebufferTextureObject(ctx);
  return t && t->owned_depth_stencil?3:0;
}
void ps4glFramebufferDepthStencil(void) {
  if(!current) return;
  PS4GLTexture *t=ps4glFramebufferTextureObject(current);
  if(!t) { error(GL_INVALID_OPERATION); return; }
  if(t->owned_depth_stencil) return;
  /* Opt in before storage is first used; never discard recorded color work. */
  if(t->render_target) { error(GL_INVALID_OPERATION); return; }
  t->owned_depth_stencil=GL_TRUE;
}
int ps4glColorDrawEnabled(const PS4GLContext* ctx){
  if(!ctx->framebuffer)return !ctx->default_draw_disabled;
  for(unsigned i=0;i<PS4GL_MAX_FRAMEBUFFERS;++i)
    if(ctx->framebuffers[i].name==ctx->framebuffer)return !ctx->framebuffers[i].draw_disabled;
  return 0;
}
void glInvalidateFramebuffer(GLenum target,GLsizei count,const GLenum* attachments){
  if(!current)return;
  if(target!=GL_FRAMEBUFFER){error(GL_INVALID_ENUM);return;}
  if(count<0 || (count&&!attachments)){error(GL_INVALID_VALUE);return;}
  for(GLsizei i=0;i<count;++i){
    GLenum a=attachments[i];
    int valid=current->framebuffer?((a>=GL_COLOR_ATTACHMENT0 && a<GL_COLOR_ATTACHMENT0+PS4GL_MAX_DRAW_BUFFERS) || a==GL_DEPTH_ATTACHMENT || a==GL_STENCIL_ATTACHMENT):
      (a==0x1800 || a==0x1801 || a==0x1802);
    if(!valid){error(GL_INVALID_ENUM);return;}
  }
  /* Invalidation permits discarding contents; retaining them is legal.
   * Keep allocations and pending draws alive until their normal fence boundary. */
}
void glDrawBuffers(GLsizei count,const GLenum* buffers){
  if(!current)return;
  if(count<0 || count>PS4GL_MAX_DRAW_BUFFERS || (count&&!buffers)){error(GL_INVALID_VALUE);return;}
  if(!current->framebuffer && count>1){error(GL_INVALID_OPERATION);return;}
  unsigned mask=0;
  for(unsigned i=0;i<(unsigned)count;++i){
    if(buffers[i] && buffers[i]!=(current->framebuffer?GL_COLOR_ATTACHMENT0+i:GL_BACK)){error(GL_INVALID_OPERATION);return;}
    if(buffers[i])mask|=1u<<i;
  }
  if(mask!=ps4glDrawBufferMask(current) && !end_target())return;
  if(current->framebuffer){PS4GLFramebuffer* f=framebuffer_name(current,current->framebuffer);
    if(!f){error(GL_INVALID_OPERATION);return;}f->draw_disabled=!(mask&1);f->extra_draw_mask=mask&~1u;
  }else current->default_draw_disabled=!(mask&1);
}
void glReadBuffer(GLenum selected){
  if(!current)return;
  PS4GLFramebuffer* f=framebuffer_name(current,current->read_framebuffer);
  if(!f){if(selected && selected!=GL_BACK){error(GL_INVALID_OPERATION);return;}current->default_read_disabled=!selected;return;}
  if(selected && (selected<GL_COLOR_ATTACHMENT0 || selected>=GL_COLOR_ATTACHMENT0+PS4GL_MAX_DRAW_BUFFERS)){error(GL_INVALID_ENUM);return;}
  f->read_buffer=selected?selected-GL_COLOR_ATTACHMENT0:UINT32_MAX;
}
void glGenFramebuffers(GLsizei count, GLuint *names) {
  if(!current) return;
  if(count<0 || (count && !names)) { error(GL_INVALID_VALUE); return; }
  unsigned available=0;
  for(unsigned i=0;i<PS4GL_MAX_FRAMEBUFFERS;++i) available+=!current->framebuffers[i].name;
  if((unsigned)count>available) { fprintf(stderr,"PS4GL framebuffer record limit: requested=%d available=%u bytes=%zu\n",count,available,current->texture_bytes); error(GL_OUT_OF_MEMORY); return; }
  for(GLsizei n=0;n<count;++n) {
    while(current->next_framebuffer && framebuffer_name(current,current->next_framebuffer)) ++current->next_framebuffer;
    if(!current->next_framebuffer) { error(GL_OUT_OF_MEMORY); return; }
    for(unsigned i=0;i<PS4GL_MAX_FRAMEBUFFERS;++i) if(!current->framebuffers[i].name) {
      names[n]=current->framebuffers[i].name=current->next_framebuffer++; break;
    }
  }
}
void glBindFramebuffer(GLenum target, GLuint name) {
  if(!current) return;
  if(target!=GL_FRAMEBUFFER && target!=GL_READ_FRAMEBUFFER && target!=GL_DRAW_FRAMEBUFFER) { error(GL_INVALID_ENUM); return; }
  if(name) {
    PS4GLFramebuffer *f=framebuffer_name(current,name);
    if(!f) for(unsigned i=0;i<PS4GL_MAX_FRAMEBUFFERS;++i) if(!current->framebuffers[i].name) {
      f=&current->framebuffers[i]; f->name=name; break;
    }
    if(!f) { error(GL_OUT_OF_MEMORY); return; }
    f->created=1;
  }
  if(target!=GL_READ_FRAMEBUFFER){
    if(current->framebuffer!=name && !end_target())return;
    current->framebuffer=name;
  }
  if(target!=GL_DRAW_FRAMEBUFFER)current->read_framebuffer=name;
}
void glBlitFramebuffer(GLint sx0,GLint sy0,GLint sx1,GLint sy1,GLint dx0,GLint dy0,GLint dx1,GLint dy1,GLbitfield mask,GLenum filter){
  if(!current)return;
  if(filter!=GL_NEAREST && filter!=GL_LINEAR){error(GL_INVALID_ENUM);return;}
  if(mask&~(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT)){error(GL_INVALID_VALUE);return;}
  if(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE || glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){error(GL_INVALID_FRAMEBUFFER_OPERATION);return;}
  if(!mask)return;
  int64_t width=(int64_t)sx1-sx0,height=(int64_t)sy1-sy0;
  // Verified subset: equal-size, forward colour copies. Never silently ignore
  // depth/stencil, scaling, reversal or format conversion.
  if(mask!=GL_COLOR_BUFFER_BIT || width<0 || height<0 || width>INT32_MAX || height>INT32_MAX || width!=(int64_t)dx1-dx0 || height!=(int64_t)dy1-dy0){error(GL_INVALID_OPERATION);return;}
  if(!width || !height)return;
  if(!current->blit_color){error(GL_INVALID_OPERATION);return;}
  if(!current->command && current->begin_frame && !current->begin_frame(current)){error(GL_INVALID_OPERATION);return;}
  if(!current->command || !end_target() || !current->blit_color(current,sx0,sy0,dx0,dy0,(GLsizei)width,(GLsizei)height)){if(!current->error)error(GL_INVALID_OPERATION);}
}
GLboolean glIsFramebuffer(GLuint name) {
  PS4GLFramebuffer *f=current ? framebuffer_name(current,name) : NULL; return f && f->created;
}
void glDeleteFramebuffers(GLsizei count, const GLuint *names) {
  if(!current) return;
  if(count<0 || (count && !names)) { error(GL_INVALID_VALUE); return; }
  for(GLsizei n=0;n<count;++n) {
    PS4GLFramebuffer *f=framebuffer_name(current,names[n]); if(!f) continue;
    if(current->framebuffer==names[n]) { end_target(); current->framebuffer=0; }
    if(current->read_framebuffer==names[n])current->read_framebuffer=0;
    for(unsigned a=0;a<PS4GL_MAX_DRAW_BUFFERS;++a)destroy_framebuffer_slice(&f->colors[a]);
    *f=(PS4GLFramebuffer){0};
  }
  collect_deleted_textures(current); collect_deleted_renderbuffers(current);
}
void glFramebufferTexture2D(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level) {
  if(!current)return;
  int face=textarget>=GL_TEXTURE_CUBE_MAP_POSITIVE_X&&textarget<GL_TEXTURE_CUBE_MAP_POSITIVE_X+6?(int)(textarget-GL_TEXTURE_CUBE_MAP_POSITIVE_X):-1;
  if((target!=GL_FRAMEBUFFER && target!=GL_READ_FRAMEBUFFER && target!=GL_DRAW_FRAMEBUFFER) || (attachment<GL_COLOR_ATTACHMENT0 || attachment>=GL_COLOR_ATTACHMENT0+PS4GL_MAX_DRAW_BUFFERS) || (textarget!=GL_TEXTURE_2D&&face<0)){error(GL_INVALID_ENUM);return;}
  if(level<0 || (face<0&&level)){error(GL_INVALID_VALUE);return;}
  PS4GLFramebuffer* fb=framebuffer_name(current,target==GL_READ_FRAMEBUFFER?current->read_framebuffer:current->framebuffer);
  PS4GLColorAttachment* f=fb?&fb->colors[attachment-GL_COLOR_ATTACHMENT0]:NULL;
  if(!f || (texture&&!glIsTexture(texture))){error(GL_INVALID_OPERATION);return;}
  PS4GLTexture* t=texture?texture_name(current,texture):NULL;
  if(t && t->target!=(face<0?GL_TEXTURE_2D:GL_TEXTURE_CUBE_MAP)){error(GL_INVALID_OPERATION);return;}
  if(t && face>=0 && (unsigned)level>=t->mip_count){error(GL_INVALID_VALUE);return;}
  unsigned slot=t?(unsigned)(t-current->textures)+1:0;
  if(f->texture_slot!=slot || f->slice_face!=(unsigned)(face<0?0:face) || f->slice_level!=(unsigned)level || f->renderbuffer_slot){
    if(!end_target())return;destroy_framebuffer_slice(f);
  }
  f->renderbuffer_slot=0;f->texture=texture;f->texture_slot=slot;f->slice_face=face<0?0:face;f->slice_level=level;
  collect_deleted_renderbuffers(current);collect_deleted_textures(current);
}
void glFramebufferTextureLayer(GLenum target,GLenum attachment,GLuint texture,GLint level,GLint layer){
  if(!current)return;
  if(target!=GL_FRAMEBUFFER && target!=GL_READ_FRAMEBUFFER && target!=GL_DRAW_FRAMEBUFFER){error(GL_INVALID_ENUM);return;}
  if((attachment<GL_COLOR_ATTACHMENT0 || attachment>=GL_COLOR_ATTACHMENT0+PS4GL_MAX_DRAW_BUFFERS)){error(GL_INVALID_ENUM);return;}
  PS4GLFramebuffer* fb=framebuffer_name(current,target==GL_READ_FRAMEBUFFER?current->read_framebuffer:current->framebuffer);
  PS4GLColorAttachment* f=fb?&fb->colors[attachment-GL_COLOR_ATTACHMENT0]:NULL;
  if(!f){error(GL_INVALID_OPERATION);return;}
  PS4GLTexture* t=texture?texture_name(current,texture):NULL;
  if(texture && (!t || !glIsTexture(texture))){error(GL_INVALID_VALUE);return;}
  if(t){
    if(t->target!=GL_TEXTURE_3D){error(GL_INVALID_OPERATION);return;}
    unsigned max_level=0;for(unsigned n=PS4GL_VOLUME_LIMIT;n>1;n/=2)++max_level;
    if(level<0 || (unsigned)level>max_level || layer<0 || (unsigned)layer>=PS4GL_VOLUME_LIMIT){error(GL_INVALID_VALUE);return;}
  }
  unsigned slot=t?(unsigned)(t-current->textures)+1:0;
  unsigned selected_layer=t?(unsigned)layer:0,selected_level=t?(unsigned)level:0;
  if(f->texture_slot!=slot || f->slice_face!=selected_layer || f->slice_level!=selected_level || f->renderbuffer_slot){
    if(!end_target())return;destroy_framebuffer_slice(f);
  }
  f->renderbuffer_slot=0;f->texture=texture;f->texture_slot=slot;f->slice_face=selected_layer;f->slice_level=selected_level;
  collect_deleted_renderbuffers(current);collect_deleted_textures(current);
}
GLenum glCheckFramebufferStatus(GLenum target) {
  if(!current) return 0;
  if(target==GL_READ_FRAMEBUFFER){GLuint saved=current->framebuffer;current->framebuffer=current->read_framebuffer;GLenum result=glCheckFramebufferStatus(GL_FRAMEBUFFER);current->framebuffer=saved;return result;}
  if(target!=GL_FRAMEBUFFER && target!=GL_DRAW_FRAMEBUFFER) { error(GL_INVALID_ENUM); return 0; }
  if(!current->framebuffer) return GL_FRAMEBUFFER_COMPLETE;
  PS4GLFramebuffer *f=framebuffer_name(current,current->framebuffer);
  if(!f)return GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT;
  PS4GLTexture* first=NULL;
  for(unsigned i=0;i<PS4GL_MAX_DRAW_BUFFERS;++i){
    PS4GLColorAttachment* a=&f->colors[i];PS4GLTexture* t=ps4glFramebufferColorObject(current,i);
    if(a->renderbuffer_slot && ps4glRenderbufferAspects(&current->renderbuffers[a->renderbuffer_slot-1]))return GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT;
    if((a->texture_slot || a->renderbuffer_slot) && (!t || !t->pixels || t->width<=0 || t->height<=0))return GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT;
    if(!t)continue;
    if(t->rgb_storage && !a->renderbuffer_slot)return GL_FRAMEBUFFER_UNSUPPORTED;
    if(first && (t->width!=first->width || t->height!=first->height))return GL_FRAMEBUFFER_INCOMPLETE_DIMENSIONS;
    if(!first)first=t;
    for(unsigned j=0;j<i;++j)if(t==ps4glFramebufferColorObject(current,j))return GL_FRAMEBUFFER_UNSUPPORTED;
  }
  if(!first && !f->depth_slot && !f->stencil_slot)return GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT;
  for(unsigned aspect=0;aspect<2;++aspect){
    unsigned slot=aspect?f->stencil_slot:f->depth_slot;if(!slot)continue;
    PS4GLRenderbuffer* r=&current->renderbuffers[slot-1];
    if(!(ps4glRenderbufferAspects(r)&(1u<<aspect)) || r->storage.width<=0 || r->storage.height<=0)return GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT;
    if(first && (first->width!=r->storage.width || first->height!=r->storage.height))return GL_FRAMEBUFFER_INCOMPLETE_DIMENSIONS;
  }
  if(!first || (f->depth_slot && f->stencil_slot && f->depth_slot!=f->stencil_slot))return GL_FRAMEBUFFER_UNSUPPORTED;
  return GL_FRAMEBUFFER_COMPLETE;
}
void ps4glDestroyFramebuffers(PS4GLContext *ctx) {
  if(!ctx) return;
  if(ctx->command) { if(!ctx->error) ctx->error=GL_INVALID_OPERATION; return; }
  for(unsigned i=0;i<PS4GL_MAX_FRAMEBUFFERS;++i)for(unsigned a=0;a<PS4GL_MAX_DRAW_BUFFERS;++a)destroy_framebuffer_slice(&ctx->framebuffers[i].colors[a]);
  memset(ctx->framebuffers,0,sizeof(ctx->framebuffers)); ctx->framebuffer=ctx->read_framebuffer=0;
  collect_deleted_textures(ctx); collect_deleted_renderbuffers(ctx);
}

#include "ps4gl-renderbuffer.inc"
#include "ps4gl-etc2.inc"
#include "ps4gl-s3tc.inc"
