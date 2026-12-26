#ifndef PS4GL_H
#define PS4GL_H
/* Experimental single-thread GL state/draw subset, not a complete GL context.
 * Owner supplies a full-target color render pass. Offscreen targets support
 * RGBA8 and packed RGB10_A2;
 * imported draws also work with the tested RGBA8 SRGB presentation pass.
 * Programs own Vulkan pipelines; SDL and a GL version are not advertised. */
#include <vulkan/vulkan.h>
#include <stdint.h>
#include <stddef.h>
#include "ps4gl-bindings.h"
#include "ps4gl-profile.h"
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_READ_FRAMEBUFFER_BINDING 0x8CAA
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#define GL_VENDOR 0x1F00
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02
#define GL_EXTENSIONS 0x1F03
#define GL_SHADING_LANGUAGE_VERSION 0x8B8C
#define GL_TEXTURE_RECTANGLE 0x84f5
#define GL_TEXTURE_BINDING_RECTANGLE 0x84f6
#define GL_POLYGON_OFFSET_FACTOR 0x8038
#define GL_POLYGON_OFFSET_UNITS 0x2A00
#define GL_MAX_TEXTURE_SIZE 0x0D33
#define GL_MAX_TEXTURE_IMAGE_UNITS 0x8872
#define GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS 0x8B4D
#define GL_MAX_VERTEX_ATTRIBS 0x8869
#define GL_RED_BITS 0x0D52
#define GL_GREEN_BITS 0x0D53
#define GL_BLUE_BITS 0x0D54
#define GL_ALPHA 0x1906
#define GL_LUMINANCE 0x1909
#define GL_LUMINANCE_ALPHA 0x190A
#define GL_ALPHA_BITS 0x0D55
#define GL_DEPTH_BITS 0x0D56
#define GL_STENCIL_BITS 0x0D57
#define GL_DOUBLEBUFFER 0x0C32
#define GL_STEREO 0x0C33
#define GL_SAMPLE_BUFFERS 0x80A8
#define GL_SAMPLES 0x80A9
typedef ptrdiff_t GLsizeiptr;
typedef ptrdiff_t GLintptr;
typedef unsigned int GLuint;
typedef struct PS4GLSyncOpaque* GLsync;
typedef uint64_t GLuint64;
#define GL_SYNC_GPU_COMMANDS_COMPLETE 0x9117
#define GL_SYNC_FENCE 0x9116
#define GL_OBJECT_TYPE 0x9112
#define GL_SYNC_CONDITION 0x9113
#define GL_SYNC_STATUS 0x9114
#define GL_SYNC_FLAGS 0x9115
#define GL_UNSIGNALED 0x9118
#define GL_TIMEOUT_EXPIRED 0x911B
#define GL_CONDITION_SATISFIED 0x911C
#define GL_SIGNALED 0x9119
#define GL_ALREADY_SIGNALED 0x911A
#define GL_WAIT_FAILED 0x911D
#define GL_SYNC_FLUSH_COMMANDS_BIT 1
#define GL_TIMEOUT_IGNORED UINT64_MAX
#define PS4GL_SYNC_OBJECTS 128
typedef unsigned int GLenum;
const unsigned char *glGetString(GLenum);
typedef unsigned int GLbitfield;
typedef int GLint;
typedef int GLsizei;
typedef float GLfloat;
typedef char GLchar;
typedef unsigned char GLboolean;
GLsync glFenceSync(GLenum,GLbitfield);
GLboolean glIsSync(GLsync);
void glDeleteSync(GLsync);
GLenum glClientWaitSync(GLsync,GLbitfield,GLuint64);
void glWaitSync(GLsync,GLbitfield,GLuint64);
void glGetSynciv(GLsync,GLenum,GLsizei,GLsizei*,GLint*);

#define GL_FRAMEBUFFER 0x8d40
#define GL_FRAMEBUFFER_BINDING 0x8ca6
#define GL_COLOR_ATTACHMENT0 0x8ce0
#define GL_DEPTH_ATTACHMENT 0x8d00
#define GL_STENCIL_ATTACHMENT 0x8d20
#define GL_DEPTH_COMPONENT16 0x81a5
#define GL_DEPTH_COMPONENT32F 0x8cac
#define GL_STENCIL_INDEX8 0x8d48
#define GL_DEPTH24_STENCIL8 0x88f0
#define GL_FRAMEBUFFER_INCOMPLETE_DIMENSIONS 0x8cd9
#define GL_FRAMEBUFFER_COMPLETE 0x8cd5
#define GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT 0x8cd6
#define GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT 0x8cd7
#define GL_INVALID_FRAMEBUFFER_OPERATION 0x0506
#define PS4GL_MAX_FRAMEBUFFERS 256
#define PS4GL_MAX_TARGETS 128
typedef struct PS4GLColorAttachment {
  GLuint texture; unsigned texture_slot,renderbuffer_slot;
  struct PS4GLTexture *slice; unsigned slice_face,slice_level; uint64_t slice_revision;
} PS4GLColorAttachment;
typedef struct PS4GLFramebuffer {
  GLuint name;
  union {
    struct { GLuint texture; unsigned texture_slot,renderbuffer_slot;
      struct PS4GLTexture *slice; unsigned slice_face,slice_level; uint64_t slice_revision; };
    PS4GLColorAttachment colors[PS4GL_MAX_DRAW_BUFFERS];
  };
  unsigned depth_slot,stencil_slot,extra_draw_mask,read_buffer;
  GLboolean created,draw_disabled;
} PS4GLFramebuffer;
#define GL_DRAW_BUFFER0 0x8825
#define GL_MAX_DRAW_BUFFERS 0x8824
#define GL_MAX_COLOR_ATTACHMENTS 0x8cdf
#define GL_READ_BUFFER 0x0c02
void glReadBuffer(GLenum);
void glDrawBuffers(GLsizei,const GLenum*);
void glInvalidateFramebuffer(GLenum,GLsizei,const GLenum*);
void glClearBufferfv(GLenum,GLint,const GLfloat*);
void glClearBufferiv(GLenum,GLint,const GLint*);
void glClearBufferfi(GLenum,GLint,GLfloat,GLint);
struct PS4GLContext;
int ps4glColorDrawEnabled(const struct PS4GLContext*);
#define GL_UNSIGNED_SHORT_5_5_5_1 0x8034
#define GL_RGB10_A2 0x8059
#define GL_UNSIGNED_INT_2_10_10_10_REV 0x8368
static inline VkFormat ps4glColorFormat(GLenum internal) { return internal==GL_RGB10_A2 ? VK_FORMAT_A2B10G10R10_UNORM_PACK32 : VK_FORMAT_R8G8B8A8_UNORM; }
typedef struct PS4GLRenderTarget {
  VkFormat format;
  VkImage image; VkDeviceMemory memory; VkImageView view; VkFramebuffer framebuffer;
  GLsizei width,height;
  VkImageLayout layout;
  VkImage depth_image; VkDeviceMemory depth_memory; VkImageView depth_view;
  size_t depth_bytes;
} PS4GLRenderTarget;
#define PS4GL_MAX_DEPTH_STORES 64
#define PS4GL_MAX_ATTACHMENT_TARGETS 64
typedef struct PS4GLDepthStore {VkImage image; VkDeviceMemory memory; VkImageView view; size_t bytes;} PS4GLDepthStore;
typedef struct PS4GLAttachmentTarget {unsigned color,depth;VkFramebuffer framebuffer;
  unsigned extra_colors[PS4GL_MAX_DRAW_BUFFERS-1],draw_mask;
  VkRenderPass pass;
} PS4GLAttachmentTarget;
typedef struct PS4GLMrtPass {VkRenderPass pass;VkFormat formats[PS4GL_MAX_DRAW_BUFFERS];unsigned draw_mask,depth;} PS4GLMrtPass;
#define GL_BLEND 0x0be2
#define GL_ZERO 0
#define GL_ONE 1
#define GL_SRC_COLOR 0x0300
#define GL_ONE_MINUS_SRC_COLOR 0x0301
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_DST_ALPHA 0x0304
#define GL_ONE_MINUS_DST_ALPHA 0x0305
#define GL_DST_COLOR 0x0306
#define GL_ONE_MINUS_DST_COLOR 0x0307
#define GL_FUNC_ADD 0x8006
#define GL_MIN 0x8007
#define GL_MAX 0x8008
#define GL_FUNC_SUBTRACT 0x800a
#define GL_FUNC_REVERSE_SUBTRACT 0x800b
#define GL_BLEND_SRC_RGB 0x80c9
#define GL_BLEND_DST_RGB 0x80c8
#define GL_BLEND_SRC_ALPHA 0x80cb
#define GL_BLEND_DST_ALPHA 0x80ca
#define GL_BLEND_EQUATION_RGB 0x8009
#define GL_BLEND_EQUATION_ALPHA 0x883d
#define PS4GL_BLEND_VARIANTS 16
typedef struct PS4GLBlend {
  unsigned enabled;
  GLenum src_rgb,dst_rgb,src_alpha,dst_alpha,equation_rgb,equation_alpha;
} PS4GLBlend;
#define GL_STENCIL_TEST 0x0b90
#define GL_POLYGON_OFFSET_FILL 0x8037
#define GL_COLOR_WRITEMASK 0x0c23
#define GL_NEVER 0x0200
#define GL_LESS 0x0201
#define GL_EQUAL 0x0202
#define GL_LEQUAL 0x0203
#define GL_GREATER 0x0204
#define GL_NOTEQUAL 0x0205
#define GL_GEQUAL 0x0206
#define GL_ALWAYS 0x0207
#define GL_KEEP 0x1e00
#define GL_REPLACE 0x1e01
#define GL_TEXTURE_ENV 0x2300
#define GL_TEXTURE_ENV_MODE 0x2200
#define GL_MODULATE 0x2100
#define GL_ADD 0x0104
#define GL_COMBINE 0x8570
#define GL_COMBINE_RGB 0x8571
#define GL_COMBINE_ALPHA 0x8572
#define GL_TEXTURE 0x1702
#define GL_TEXTURE_ENV_COLOR 0x2201
#define GL_CONSTANT 0x8576
#define GL_PRIMARY_COLOR 0x8577
#define GL_PREVIOUS 0x8578
#define GL_INTERPOLATE 0x8575
#define GL_SOURCE0_RGB 0x8580
#define GL_SOURCE1_RGB 0x8581
#define GL_SOURCE2_RGB 0x8582
#define GL_SOURCE0_ALPHA 0x8588
#define GL_SOURCE1_ALPHA 0x8589
#define GL_SOURCE2_ALPHA 0x858a
#define GL_OPERAND0_RGB 0x8590
#define GL_OPERAND1_RGB 0x8591
#define GL_OPERAND2_RGB 0x8592
#define GL_OPERAND0_ALPHA 0x8598
#define GL_OPERAND1_ALPHA 0x8599
#define GL_OPERAND2_ALPHA 0x859a
#define GL_INCR 0x1e02
#define GL_DECR 0x1e03
#define GL_INVERT 0x150a
#define GL_INCR_WRAP 0x8507
#define GL_DECR_WRAP 0x8508
typedef struct PS4GLRaster {
  VkFormat native_vertex_formats[PS4GL_MAX_ATTRIBS];
  unsigned instance_mask,front_clockwise,cull_enabled;
  GLenum cull_face;
  unsigned color_mask,depth_enabled,depth_write,stencil_enabled;
  unsigned color_count,extra_color_masks[PS4GL_MAX_DRAW_BUFFERS-1];
  GLenum depth_func,stencil_func,stencil_fail,stencil_depth_fail,stencil_pass;
  unsigned stencil_ref,stencil_mask,stencil_write_mask;
  GLenum back_stencil_func,back_stencil_fail,back_stencil_depth_fail,back_stencil_pass;
  unsigned back_stencil_ref,back_stencil_mask,back_stencil_write_mask;
} PS4GLRaster;
#define PS4GL_RASTER_DEFAULT { .cull_face=GL_BACK,.color_mask=15,.depth_write=1,.depth_func=GL_LESS, .stencil_func=GL_ALWAYS, .stencil_fail=GL_KEEP,.stencil_depth_fail=GL_KEEP,.stencil_pass=GL_KEEP,.stencil_mask=255,.stencil_write_mask=255, .back_stencil_func=GL_ALWAYS,.back_stencil_fail=GL_KEEP,.back_stencil_depth_fail=GL_KEEP,.back_stencil_pass=GL_KEEP,.back_stencil_mask=255,.back_stencil_write_mask=255 }
typedef struct PS4GLBlendVariant { PS4GLBlend state; PS4GLRaster raster; VkPipeline pipeline; VkRenderPass pass; } PS4GLBlendVariant;
#define GL_BGR 0x80e0
#define GL_BGRA 0x80e1
#define GL_RED 0x1903
#define GL_RG 0x8227
#define GL_TEXTURE_CUBE_MAP 0x8513
#define GL_TEXTURE_CUBE_MAP_POSITIVE_X 0x8515
#define GL_TEXTURE_BINDING_CUBE_MAP 0x8514
#define GL_TEXTURE_1D 0x0de0
#define GL_TEXTURE_BINDING_1D 0x8068
#define GL_TEXTURE_2D 0x0de1
#define GL_TEXTURE0 0x84c0
#define GL_ACTIVE_TEXTURE 0x84e0
#define GL_SAMPLER_BINDING 0x8919
#define PS4GL_SAMPLER_OBJECTS 128
#define GL_TEXTURE_BINDING_2D 0x8069
#define GL_R8 0x8229
#define GL_RG8 0x822b
#define GL_TEXTURE_IMMUTABLE_FORMAT 0x912f
#define GL_TEXTURE_IMMUTABLE_LEVELS 0x82df
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_TEXTURE_WRAP_R 0x8072
#define GL_NEAREST 0x2600
#define GL_LINEAR 0x2601
#define GL_NEAREST_MIPMAP_NEAREST 0x2700
#define GL_LINEAR_MIPMAP_NEAREST 0x2701
#define GL_NEAREST_MIPMAP_LINEAR 0x2702
#define GL_LINEAR_MIPMAP_LINEAR 0x2703
#define GL_REPEAT 0x2901
#define GL_CLAMP_TO_EDGE 0x812f
#define GL_FRAMEBUFFER_UNSUPPORTED 0x8cdd
#define GL_RGB 0x1907
#define GL_RGB8 0x8051
#define GL_UNSIGNED_SHORT_5_6_5 0x8363
#define GL_RGBA 0x1908
#define GL_RGBA8 0x8058
#define GL_UNSIGNED_BYTE 0x1401
#define GL_UNPACK_ALIGNMENT 0x0cf5
#define GL_PACK_ALIGNMENT 0x0d05
#define PS4GL_TEXTURE_UNITS PS4GL_MAX_SAMPLERS
#define PS4GL_MAX_TEXTURES 1024
#define PS4GL_TEXTURE_LIMIT 2048
#define PS4GL_MIP_LEVELS 12
#define PS4GL_TEXTURE_BUDGET (256u*1024u*1024u)
/* CPU RGBA mirrors include expanded ETC2 chains; GPU budgets stay separate. */
#define PS4GL_CPU_TEXTURE_BUDGET (512u*1024u*1024u)
typedef struct PS4GLTexture {
  GLuint name;
  GLboolean created;
  unsigned char *pixels;
  unsigned char *mip_pixels;
  size_t mip_bytes;
  unsigned volume_depth; /* Volume CPU height stacks all depth slices. */
  unsigned mip_count,immutable_levels;
  GLboolean immutable;
  GLenum mip_internal_format;
  GLsizei mip_width,mip_height;
  GLsizei width,height;
  GLenum min_filter,mag_filter,wrap_s,wrap_t,wrap_r;
  GLenum compressed_format;
  GLboolean rgb_storage, cpu_contents_defined, owned_depth_stencil, compressed_storage;
  GLenum internal_format, target;
  unsigned cube_faces; /* Six base-level faces packed vertically for the 2D-only native sampler. */
  unsigned render_target;
  uint64_t revision;
  GLboolean deleted;
} PS4GLTexture;
#define GL_RENDERBUFFER 0x8d41
#define GL_RENDERBUFFER_BINDING 0x8ca7
#define GL_MAX_RENDERBUFFER_SIZE 0x84e8
#define GL_RGB565 0x8d62
#define GL_RGBA4 0x8056
#define GL_RGB5_A1 0x8057
#define PS4GL_MAX_RENDERBUFFERS 32
/* Distinct object namespace; embedded storage is never texture-name-addressable. */
typedef struct PS4GLRenderbuffer {
  GLuint name; GLboolean created, deleted; GLenum format; unsigned depth_storage;
  PS4GLTexture storage;
} PS4GLRenderbuffer;
struct PS4GLContext;
void glGenRenderbuffers(GLsizei, GLuint*);
void glBindRenderbuffer(GLenum, GLuint);
void glDeleteRenderbuffers(GLsizei, const GLuint*);
GLboolean glIsRenderbuffer(GLuint);
void glRenderbufferStorage(GLenum, GLenum, GLsizei, GLsizei);
void glGetRenderbufferParameteriv(GLenum, GLenum, GLint*);
void glFramebufferRenderbuffer(GLenum, GLenum, GLenum, GLuint);
void glGetFramebufferAttachmentParameteriv(GLenum,GLenum,GLenum,GLint*);
unsigned ps4glRenderbufferAspects(const PS4GLRenderbuffer*);
PS4GLRenderbuffer* ps4glFramebufferDepthObject(struct PS4GLContext*);
struct PS4GLContext;
void ps4glDestroyRenderbuffers(struct PS4GLContext*);

typedef struct PS4GLTextureSnapshot {
  VkImage image;
  VkDeviceMemory memory;
  VkImageView view;
  VkSampler sampler;
  GLboolean borrowed_view, borrowed_snapshot;
  size_t allocation_bytes;
  GLuint source_name;
  uint32_t frame_index_next; /* Index only; survives snapshot-array relocation. */
  uint64_t source_revision;
  unsigned source_target;
  unsigned pending_transition_levels; /* Unsubmitted until the complete draw snapshot commits. */
  GLenum min_filter,mag_filter,wrap_s,wrap_t,wrap_r;
} PS4GLTextureSnapshot;
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_ELEMENT_ARRAY_BUFFER_BINDING 0x8895
#define GL_BYTE 0x1400
#define GL_SHORT 0x1402
#define GL_INT 0x1404
#define GL_UNSIGNED_SHORT 0x1403
#define GL_UNSIGNED_INT 0x1405
#define GL_ARRAY_BUFFER 0x8892
#define GL_ARRAY_BUFFER_BINDING 0x8894
#define GL_COPY_READ_BUFFER 0x8f36
#define GL_COPY_WRITE_BUFFER 0x8f37
#define GL_COPY_READ_BUFFER_BINDING GL_COPY_READ_BUFFER
#define GL_COPY_WRITE_BUFFER_BINDING GL_COPY_WRITE_BUFFER
#define GL_STREAM_READ 0x88e1
#define GL_STREAM_COPY 0x88e2
#define GL_STATIC_READ 0x88e5
#define GL_STATIC_COPY 0x88e6
#define GL_DYNAMIC_READ 0x88e9
#define GL_DYNAMIC_COPY 0x88ea
#define GL_MAP_READ_BIT 0x0001
#define GL_MAP_WRITE_BIT 0x0002
#define GL_MAP_INVALIDATE_RANGE_BIT 0x0004
#define GL_MAP_INVALIDATE_BUFFER_BIT 0x0008
#define GL_MAP_FLUSH_EXPLICIT_BIT 0x0010
#define GL_MAP_UNSYNCHRONIZED_BIT 0x0020
#define GL_BUFFER_MAPPED 0x88bc
#define GL_BUFFER_MAP_POINTER 0x88bd
#define GL_BUFFER_ACCESS_FLAGS 0x911f
#define GL_BUFFER_MAP_LENGTH 0x9120
#define GL_BUFFER_MAP_OFFSET 0x9121
#define GL_BUFFER_SIZE 0x8764
#define GL_BUFFER_USAGE 0x8765
#define GL_STATIC_DRAW 0x88e4
#define GL_DYNAMIC_DRAW 0x88e8
#define GL_STREAM_DRAW 0x88e0
#define GL_FLOAT 0x1406
#define PS4GL_MAX_BUFFERS 4096
#define PS4GL_MAP_STAGING_SLOTS 8
#define PS4GL_MAP_STAGING_LIMIT (1024u*1024u)
#define PS4GL_MAP_STAGING_BUDGET (4u*1024u*1024u)
typedef struct { unsigned char* data; size_t capacity; } PS4GLMapStaging;
#define PS4GL_MAX_VERTEX_ARRAYS 128
#define GL_VERTEX_ARRAY_BINDING 0x85B5
#define PS4GL_MAX_SNAPSHOTS 4096
#define PS4GL_UPLOAD_PAGE_BYTES (1024u*1024u)
#define PS4GL_UPLOAD_RETAIN_BUDGET (32u*1024u*1024u)
#define PS4GL_UPLOAD_BUDGET (256u*1024u*1024u)
#define PS4GL_MAX_UPLOAD_PAGES 256
#define PS4GL_MAX_BUFFER_BYTES (16u*1024u*1024u)
typedef struct PS4GLIndexRange {
  uint64_t generation;
  size_t offset;
  GLsizei count;
  GLenum type;
  uint32_t low,high;
} PS4GLIndexRange;
typedef struct PS4GLBuffer {
  GLuint name;
  unsigned char *data;
  size_t size;
  GLenum usage;
  unsigned char *map_data;
  size_t map_offset,map_length,map_capacity;
  uint64_t index_generation;
  unsigned packed_references; /* Attribute references in live CPU cache entries. */
  GLbitfield map_access;
  GLboolean created, deleted;
} PS4GLBuffer;
typedef struct PS4GLAttrib {
  GLuint buffer,divisor;
  PS4GLBuffer *object;
  GLint size;
  GLsizei stride;
  uintptr_t offset;
  GLboolean enabled, integer, normalized;
  GLenum type;
  uint32_t iconstant[4];
  GLfloat constant[4]; /* Current generic value when the array is disabled. */
} PS4GLAttrib;
typedef struct PS4GLVertexArray {
  GLuint name;
  GLboolean created;
  PS4GLAttrib attribs[PS4GL_MAX_ATTRIBS];
  GLuint element_buffer;
  PS4GLBuffer *element_object;
} PS4GLVertexArray;
void glGenVertexArrays(GLsizei, GLuint*);
void glBindVertexArray(GLuint);
void glDeleteVertexArrays(GLsizei, const GLuint*);
GLboolean glIsVertexArray(GLuint);
typedef struct PS4GLUploadPage {
  VkBuffer buffer;
  VkDeviceMemory memory;
  void *mapped;
  size_t size,used,allocation_bytes;
} PS4GLUploadPage;
typedef struct PS4GLSnapshot {
  VkBuffer buffer;
  VkDescriptorPool pool;
  VkDescriptorSet set;
  VkDescriptorSetLayout descriptor_layout;
  VkDeviceSize offset; /* Slice in a frame-owned upload page. */
  PS4GLTextureSnapshot textures[PS4GL_MAX_SAMPLERS];
} PS4GLSnapshot;
#define PS4GL_TEXTURE_LOOKUP_HINTS 256
#define PS4GL_GPU_PACKED_SLOTS 512
#define PS4GL_TEXTURE_CACHE_SLOTS 128
#define PS4GL_MAX_QUERIES 128
/* Owned by one recording or submitted command buffer. Persistent caches and
 * aggregate allocation accounting remain in the context; no overlap implied. */
typedef struct PS4GLRecordingResources {
  PS4GLSnapshot *snapshots;
  unsigned snapshot_count,snapshot_capacity;
  size_t snapshot_bytes;
  PS4GLUploadPage upload_pages[PS4GL_MAX_UPLOAD_PAGES];
  unsigned upload_page_count;
  uint32_t texture_frame_hints[PS4GL_TEXTURE_LOOKUP_HINTS];
  uint32_t texture_frame_heads[PS4GL_TEXTURE_LOOKUP_HINTS],texture_frame_tails[PS4GL_TEXTURE_LOOKUP_HINTS];
  unsigned texture_frame_indexed;
  uint32_t gpu_packed_pins[PS4GL_GPU_PACKED_SLOTS/32];
  uint32_t texture_cache_pins[PS4GL_TEXTURE_CACHE_SLOTS/32];
  uint32_t target_pins[PS4GL_MAX_TARGETS/32];
  uint32_t depth_pins[PS4GL_MAX_DEPTH_STORES/32];
  uint32_t attachment_pins[PS4GL_MAX_ATTACHMENT_TARGETS/32];
  uint32_t query_pins[PS4GL_MAX_QUERIES/32];
} PS4GLRecordingResources;
#define GL_TRIANGLES 0x0004
#define GL_TRIANGLE_STRIP 0x0005
#define GL_CURRENT_PROGRAM 0x8b8d
#define GL_VERTEX_SHADER 0x8b31
#define GL_FRAGMENT_SHADER 0x8b30
#define GL_COMPILE_STATUS 0x8b81
#define GL_INFO_LOG_LENGTH 0x8b84
#define GL_SHADER_SOURCE_LENGTH 0x8b88
#define GL_SHADER_TYPE 0x8b4f
#define GL_ATTACHED_SHADERS 0x8b85
#define PS4GL_MAX_SHADERS 4096
#define PS4GL_SHADER_SOURCE_LIMIT (256u*1024u)
typedef int (*PS4GLCompileSource)(int, const char *, uint32_t **, size_t *, char *, size_t);
typedef int (*PS4GLLinkSources)(const char *, const char *, const PS4GLAttributeBinding *, size_t, uint32_t **, size_t *, uint32_t **, size_t *, char *, size_t);
typedef struct PS4GLShader {
  GLuint name;
  GLenum type;
  char *source, *compiled_source;
  char log[2048];
  unsigned references;
  GLboolean deleted, compiled;
} PS4GLShader;
#define GL_LINK_STATUS 0x8b82
#define GL_DELETE_STATUS 0x8b80
#define GL_OUT_OF_MEMORY 0x0505
#define GL_SAMPLES_PASSED 0x8914
#define GL_QUERY_RESULT 0x8866
#define GL_QUERY_RESULT_AVAILABLE 0x8867
typedef struct PS4GLQuery {
  GLuint name;
  VkQueryPool pool;
  GLboolean used, deleted, pending, available, recorded;
  GLuint result;
} PS4GLQuery;
#define PS4GL_MAX_PROGRAMS 4096
/* Slots are retained through context teardown: recorded GPU commands may still
 * refer to programs after glDeleteProgram. Names are never recycled. */
#define PS4GL_UNIFORM_BINDINGS 16
#define GL_UNIFORM_BUFFER 0x8A11
#define GL_UNIFORM_BUFFER_BINDING 0x8A28
#define GL_UNIFORM_BUFFER_START 0x8A29
#define GL_UNIFORM_BUFFER_SIZE 0x8A2A
#define GL_MAX_VERTEX_UNIFORM_BLOCKS 0x8A2B
#define GL_MAX_FRAGMENT_UNIFORM_BLOCKS 0x8A2D
#define GL_MAX_COMBINED_UNIFORM_BLOCKS 0x8A2E
#define GL_MAX_UNIFORM_BUFFER_BINDINGS 0x8A2F
#define GL_MAX_UNIFORM_BLOCK_SIZE 0x8A30
#define GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT 0x8A34
#define GL_ACTIVE_UNIFORM_BLOCKS 0x8A36
#define GL_ACTIVE_UNIFORM_BLOCK_MAX_NAME_LENGTH 0x8A35
#define GL_UNIFORM_BLOCK_BINDING 0x8A3F
#define GL_UNIFORM_BLOCK_DATA_SIZE 0x8A40
#define GL_UNIFORM_BLOCK_NAME_LENGTH 0x8A41
#define GL_UNIFORM_BLOCK_ACTIVE_UNIFORMS 0x8A42
#define GL_UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES 0x8A43
#define GL_UNIFORM_BLOCK_REFERENCED_BY_VERTEX_SHADER 0x8A44
#define GL_UNIFORM_BLOCK_REFERENCED_BY_FRAGMENT_SHADER 0x8A46
#define GL_ACTIVE_UNIFORMS 0x8B86
#define GL_ACTIVE_UNIFORM_MAX_LENGTH 0x8B87
#define GL_UNIFORM_TYPE 0x8A37
#define GL_UNIFORM_SIZE 0x8A38
#define GL_UNIFORM_NAME_LENGTH 0x8A39
#define GL_UNIFORM_BLOCK_INDEX 0x8A3A
#define GL_UNIFORM_OFFSET 0x8A3B
#define GL_UNIFORM_ARRAY_STRIDE 0x8A3C
#define GL_UNIFORM_MATRIX_STRIDE 0x8A3D
#define GL_UNIFORM_IS_ROW_MAJOR 0x8A3E
#define GL_FLOAT_VEC2 0x8B50
#define GL_FLOAT_VEC3 0x8B51
#define GL_FLOAT_VEC4 0x8B52
#define GL_INT_VEC2 0x8B53
#define GL_INT_VEC3 0x8B54
#define GL_INT_VEC4 0x8B55
#define GL_BOOL 0x8B56
#define GL_FLOAT_MAT4 0x8B5C
#define GL_SAMPLER_1D 0x8B5D
#define GL_SAMPLER_2D 0x8B5E
#define GL_SAMPLER_3D 0x8B5F
#define GL_TEXTURE_3D 0x806F
#define GL_TEXTURE_BINDING_3D 0x806A
#define GL_MAX_3D_TEXTURE_SIZE 0x8073
#define PS4GL_VOLUME_LIMIT 128
#define GL_SAMPLER_CUBE 0x8B60
#define GL_SAMPLER_2D_RECT 0x8B63
#define GL_UNSIGNED_INT_VEC2 0x8DC6
#define GL_UNSIGNED_INT_VEC3 0x8DC7
#define GL_UNSIGNED_INT_VEC4 0x8DC8
#define GL_INVALID_INDEX 0xFFFFFFFFu
void glGetUniformIndices(GLuint,GLsizei,const GLchar* const*,GLuint*);
void glGetActiveUniformsiv(GLuint,GLsizei,const GLuint*,GLenum,GLint*);
void glGetActiveUniform(GLuint,GLuint,GLsizei,GLsizei*,GLint*,GLenum*,GLchar*);
typedef struct PS4GLUniformBlock {char name[64];unsigned stages,size,binding;} PS4GLUniformBlock;
typedef struct PS4GLUniformRange {PS4GLBuffer *object;size_t offset,size;GLboolean whole;} PS4GLUniformRange;
void glBindBufferBase(GLenum,GLuint,GLuint);
void glBindBufferRange(GLenum,GLuint,GLuint,GLintptr,GLsizeiptr);
void glGetIntegeri_v(GLenum,GLuint,GLint*);
void glGetInteger64i_v(GLenum,GLuint,int64_t*);
GLuint glGetUniformBlockIndex(GLuint,const GLchar*);
void glUniformBlockBinding(GLuint,GLuint,GLuint);
void glGetActiveUniformBlockiv(GLuint,GLuint,GLenum,GLint*);
void glGetActiveUniformBlockName(GLuint,GLuint,GLsizei,GLsizei*,GLchar*);
#define PS4GL_MAX_UNIFORMS 64
#define PS4GL_UNIFORM_BYTES 16384
/* Imported default-uniform blocks: set 0, binding 0 vertex / 1 fragment. */
typedef struct PS4GLUniform {
  char name[64];
  unsigned width; /* 1..4 floats or 16 for column-major mat4 */
  unsigned integer; /* 0=float, 1=signed int32, 2=translated scalar bool, 3=uint32 */
  int offset[2];
  unsigned block; /* zero=default, otherwise named block index plus one */
  unsigned sampler_binding; /* 0 for block uniforms, 16..31 for texture samplers */
  unsigned array_length, array_stride[2]; /* zero length means non-array */
} PS4GLUniform;
typedef struct PS4GLProgram {
  GLboolean allocated;
  GLuint attached[2];
  PS4GLAttributeBinding bindings[PS4GL_MAX_ATTRIBS];
  unsigned binding_count;
  char attribute_names[PS4GL_MAX_ATTRIBS][64];
  char log[2048];
  VkPipeline pipeline;
  VkShaderModule modules[2];
  PS4GLBlendVariant variants[PS4GL_BLEND_VARIANTS];
  unsigned variant_count;
  VkPipelineLayout layout;
  VkDescriptorSetLayout descriptors;
  unsigned uniform_stages, uniform_count, sampler_mask, volume_sampler_mask, rectangle_sampler_mask, one_dimensional_sampler_mask, cube_sampler_mask;
  GLint sampler_units[PS4GL_MAX_SAMPLERS];
  unsigned block_count;
  PS4GLUniformBlock blocks[PS4GL_MAX_UNIFORM_BLOCKS];
  PS4GLUniform uniforms[PS4GL_MAX_UNIFORMS];
  unsigned char uniform_data[2][PS4GL_UNIFORM_BYTES];
  GLboolean deleted, retired;
  unsigned components[PS4GL_MAX_ATTRIBS], vertex_stride;
  GLenum input_types[PS4GL_MAX_ATTRIBS];
} PS4GLProgram;
#define GL_FALSE 0
#define GL_TRUE 1
#define GL_NO_ERROR 0
#define GL_INVALID_ENUM 0x0500
#define GL_INVALID_VALUE 0x0501
#define GL_INVALID_OPERATION 0x0502
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_DEPTH_BUFFER_BIT 0x0100
#define GL_STENCIL_BUFFER_BIT 0x0400
#define GL_CULL_FACE 0x0b44
#define GL_CULL_FACE_MODE 0x0b45
#define GL_FRONT_FACE 0x0b46
#define GL_DEPTH_TEST 0x0b71
#define GL_DEPTH_WRITEMASK 0x0b72
#define GL_DITHER 0x0bd0
#define GL_SCISSOR_TEST 0x0c11
#define GL_SCISSOR_BOX 0x0c10
#define GL_VIEWPORT 0x0ba2
#define GL_COLOR_CLEAR_VALUE 0x0c22
/* Bounded immediate-mode adapter used by the experimental Watchmaker port. */
#define GL_MODELVIEW 0x1700
#define GL_PROJECTION 0x1701
#define GL_MATRIX_MODE 0x0ba0
#define GL_MODELVIEW_MATRIX 0x0ba6
#define GL_PROJECTION_MATRIX 0x0ba7
#define GL_QUADS 0x0007
#define GL_ALPHA_TEST 0x0bc0
#define GL_SMOOTH 0x1d01
#define GL_BACK 0x0405
#define GL_FRONT 0x0404
#define GL_FRONT_AND_BACK 0x0408
#define GL_CW 0x0900
#define GL_CCW 0x0901
#define GL_STACK_OVERFLOW 0x0503
#define GL_STACK_UNDERFLOW 0x0504
// Keep whole triangles/quads while amortizing draw/descriptor work.
#define PS4GL_FIXED_VERTICES 3072
#define PS4GL_MATRIX_DEPTH 32
typedef struct PS4GLFixedVertex { GLfloat position[3], color[4], uv[3], extra_uv[PS4GL_TEXTURE_UNITS-1][3]; } PS4GLFixedVertex;
typedef struct PS4GLClientArray {
  GLint size; GLenum type; GLsizei stride; const void *pointer; GLuint buffer; GLboolean enabled;
} PS4GLClientArray;
typedef struct PS4GLFixed {
  PS4GLClientArray clients[10]; /* position, color, normal, seven UV sets */
  unsigned client_texture;

  GLfloat matrix[2][PS4GL_MATRIX_DEPTH][16], color[4], uv[3], extra_uv[PS4GL_TEXTURE_UNITS-1][3], alpha_ref;
  unsigned top[2], matrix_mode, count, pending_count;
  GLenum primitive, alpha_func, cull_face, front_face;
  GLboolean active, texture_enabled[PS4GL_TEXTURE_UNITS], alpha_enabled;
  GLenum env_mode[PS4GL_TEXTURE_UNITS], env_rgb[PS4GL_TEXTURE_UNITS], env_alpha[PS4GL_TEXTURE_UNITS];
  GLenum env_source_rgb[PS4GL_TEXTURE_UNITS][3], env_source_alpha[PS4GL_TEXTURE_UNITS][3];
  GLenum env_operand_rgb[PS4GL_TEXTURE_UNITS][3], env_operand_alpha[PS4GL_TEXTURE_UNITS][3];
  GLfloat env_color[PS4GL_TEXTURE_UNITS][4];
  GLuint programs[2], buffer;
  PS4GLFixedVertex vertices[PS4GL_FIXED_VERTICES], pending[4];
} PS4GLFixed;
void glTexEnvi(GLenum, GLenum, GLint);
void glTexEnvfv(GLenum, GLenum, const GLfloat *);
void glGenQueries(GLsizei, GLuint *);
void glDeleteQueries(GLsizei, const GLuint *);
GLboolean glIsQuery(GLuint);
void glBeginQuery(GLenum, GLuint);
void glEndQuery(GLenum);
void glGetQueryObjectiv(GLuint, GLenum, GLint *);
void glGetQueryObjectuiv(GLuint, GLenum, GLuint *);
void glHint(GLenum, GLenum);
void glEnableClientState(GLenum);
void glDisableClientState(GLenum);
void glClientActiveTexture(GLenum);
void glVertexPointer(GLint, GLenum, GLsizei, const void *);
void glColorPointer(GLint, GLenum, GLsizei, const void *);
void glNormalPointer(GLenum, GLsizei, const void *);
void glTexCoordPointer(GLint, GLenum, GLsizei, const void *);
void glOrtho(double, double, double, double, double, double);
void glMatrixMode(GLenum);
void glLoadIdentity(void);
void glLoadMatrixf(const GLfloat *);
void glPushMatrix(void);
void glPopMatrix(void);
void glScalef(GLfloat, GLfloat, GLfloat);
void glTranslatef(GLfloat, GLfloat, GLfloat);
void glBegin(GLenum);
void glEnd(void);
void glVertex3f(GLfloat, GLfloat, GLfloat);
void glColor3f(GLfloat, GLfloat, GLfloat);
void glColor4f(GLfloat, GLfloat, GLfloat, GLfloat);
void glMultiTexCoord3f(GLenum, GLfloat, GLfloat, GLfloat);
void glTexCoord3f(GLfloat, GLfloat, GLfloat);
void glTexCoord2f(GLfloat, GLfloat);
void glAlphaFunc(GLenum, GLfloat);
void glShadeModel(GLenum);
void glCullFace(GLenum);
void glFrontFace(GLenum);
void glFlush(void);
void glFinish(void);
void glCompressedTexSubImage2D(GLenum,GLint,GLint,GLint,GLsizei,GLsizei,GLenum,GLsizei,const void*);
void glCompressedTexImage2D(GLenum, GLint, GLenum, GLsizei, GLsizei, GLint, GLsizei, const void *);
typedef struct PS4GLContext {
  PS4GLTiming timing;
  PS4GLFixed fixed;
  VkCommandBuffer command;
  GLint width, height, scissor[4], viewport[4];
  GLfloat clear[4];
  GLenum error;
  GLfloat polygon_offset_factor,polygon_offset_units;
  GLboolean scissor_enabled, depth_write_mask, default_depth_stencil, polygon_offset_fill;
  PS4GLRaster raster;
  GLfloat clear_depth;
  GLint clear_stencil;
  PS4GLBlend blend;
  GLuint program;
  VkDevice program_device;
  VkRenderPass program_pass;
  PS4GLQuery queries[PS4GL_MAX_QUERIES];
  GLuint next_query;
  unsigned active_query;
  int (*query_command)(struct PS4GLContext *, PS4GLQuery *, int);
  void (*complete_queries)(struct PS4GLContext *, const PS4GLRecordingResources *);
  PS4GLProgram *programs;
  unsigned program_capacity;
  PS4GLShader *shaders;
  unsigned shader_capacity;
  GLuint next_shader, link_destination;
  PS4GLCompileSource compile_source;
  PS4GLLinkSources link_sources;
  GLuint (*import_program)(VkDevice, VkRenderPass, const uint32_t *, size_t, const uint32_t *, size_t);
  PS4GLMapStaging map_staging[PS4GL_MAP_STAGING_SLOTS];
  size_t map_staging_bytes;
  unsigned map_staging_transient;
  uint64_t map_staging_allocations,map_staging_reuses;
  /* Non-owning slot hints. Name reuse and deferred deletion are checked on lookup. */
  uint16_t buffer_slots[PS4GL_MAX_BUFFERS],texture_slots[PS4GL_MAX_TEXTURES];
  unsigned deleted_buffer_count;
  PS4GLBuffer buffers[PS4GL_MAX_BUFFERS];
  PS4GLAttrib attribs[PS4GL_MAX_ATTRIBS];
  GLuint array_buffer, element_buffer, next_buffer, uniform_buffer, copy_read_buffer, copy_write_buffer;
  PS4GLUniformRange uniform_ranges[PS4GL_UNIFORM_BINDINGS];
  PS4GLBuffer *element_object;
  PS4GLVertexArray vertex_arrays[PS4GL_MAX_VERTEX_ARRAYS+1];
  GLuint vertex_array, next_vertex_array;
  PS4GLTexture textures[PS4GL_MAX_TEXTURES];
  PS4GLFramebuffer framebuffers[PS4GL_MAX_FRAMEBUFFERS];
  PS4GLRenderbuffer renderbuffers[PS4GL_MAX_RENDERBUFFERS];
  GLuint renderbuffer, next_renderbuffer; size_t renderbuffer_bytes;
  GLuint framebuffer, read_framebuffer, next_framebuffer;
  PS4GLRenderTarget targets[PS4GL_MAX_TARGETS];
  PS4GLDepthStore depth_stores[PS4GL_MAX_DEPTH_STORES];
  PS4GLAttachmentTarget attachment_targets[PS4GL_MAX_ATTACHMENT_TARGETS];
  unsigned target_refs[PS4GL_MAX_TARGETS],depth_refs[PS4GL_MAX_DEPTH_STORES];
  unsigned attachment_refs[PS4GL_MAX_ATTACHMENT_TARGETS];
  size_t target_bytes;
  GLboolean default_draw_disabled,default_read_disabled;
  VkRenderPass offscreen_pass, offscreen_depth_pass, rgb10_pass, rgb10_depth_pass, active_pass, default_pass;
  PS4GLMrtPass mrt_passes[128];
  VkFramebuffer default_framebuffer, active_framebuffer;
  VkImage default_image;
  GLint default_width,default_height;
  unsigned active_target,active_extra_targets[PS4GL_MAX_DRAW_BUFFERS-1],active_color_count;
  unsigned read_color_override,clear_color_selection;
  GLboolean managed_frame,pass_open,discard_target_contents;
  int (*prepare_target)(struct PS4GLContext *);
  void (*end_target)(struct PS4GLContext *);
  struct { GLboolean live; GLenum min_filter,mag_filter,wrap_s,wrap_t,wrap_r; } samplers[PS4GL_SAMPLER_OBJECTS];
  GLuint sampler_bindings[PS4GL_TEXTURE_UNITS];
  GLuint volume_bindings[PS4GL_TEXTURE_UNITS], texture_bindings[PS4GL_TEXTURE_UNITS], rectangle_bindings[PS4GL_TEXTURE_UNITS], one_dimensional_bindings[PS4GL_TEXTURE_UNITS], cube_bindings[PS4GL_TEXTURE_UNITS], next_texture;
  unsigned active_texture, unpack_alignment, pack_alignment;
  size_t texture_bytes;
  uint64_t next_texture_revision;
#define PS4GL_TEXTURE_CACHE_BUDGET (32u*1024u*1024u)
  uint32_t texture_persistent_hints[PS4GL_TEXTURE_LOOKUP_HINTS];
  unsigned texture_lookup_scan,texture_frame_index;
  uint64_t texture_frame_index_build_probes;
  int64_t last_flip_argument;
  uint64_t present_trace_errors,fence_ready_before_wait,fence_pending_before_wait,fence_status_errors;
  uint64_t texture_persistent_probes,texture_frame_probes,texture_persistent_hint_hits,texture_frame_hint_hits;
  PS4GLTextureSnapshot texture_cache[PS4GL_TEXTURE_CACHE_SLOTS];
  unsigned texture_cache_refs[PS4GL_TEXTURE_CACHE_SLOTS];
  size_t texture_cache_bytes;
  uint64_t texture_cache_epoch,texture_cache_used[PS4GL_TEXTURE_CACHE_SLOTS];
  uint64_t texture_profile_hits,texture_profile_builds,texture_profile_reuses;
  uint64_t texture_profile_budget_rejects,texture_profile_slot_rejects,texture_profile_evictions;
  uint64_t texture_profile_rejected_bytes,texture_profile_largest_reject;
  unsigned texture_cache_keep_first,texture_cache_large,texture_cache_extended;
  unsigned texture_snapshot_uploads, texture_snapshot_reuses;
  unsigned texture_build_trace,texture_build_trace_remaining;
  unsigned texture_sampler_variants,volume_slice_major;
  VkPhysicalDevice physical;
#define PS4GL_DESCRIPTOR_CACHE_SLOTS 512
  unsigned descriptor_cache_keep_first;
  uint64_t descriptor_cache_clock;
  struct { VkDescriptorPool pool; VkDescriptorSet set; VkDescriptorSetLayout layout; uint64_t age; } descriptor_cache[PS4GL_DESCRIPTOR_CACHE_SLOTS];
  unsigned descriptor_cache_count,descriptor_cache_disabled,descriptor_cache_limit;
  uint64_t descriptor_cache_reuses,descriptor_cache_misses,descriptor_cache_evictions;
  uint64_t texture_owned_barriers;
  unsigned texture_owned_transitions; /* Opt-in: barriers in the owning draw recording. */
  unsigned texture_upload_transient; /* Explicit profiling control, default off. */
  VkCommandPool texture_upload_pool;
  VkCommandBuffer texture_upload_command;
  VkFence texture_upload_fence;
  struct {const void *data;size_t bytes,vertex_bytes;GLenum type;uint64_t hash;} upload_samples[64];
  unsigned upload_sample_count;
  GLuint diagnostic_omit_program; /* Profiling-only leased draw isolation. Never a rendering fix. */
  uint64_t diagnostic_omitted_draws;
  unsigned diagnostic_sample_ordinal;
  void (*diagnostic_upload)(struct PS4GLContext*,const PS4GLProgram*,const void*,size_t,size_t,GLenum,GLsizei,GLint);
  size_t upload_sample_frame_bytes;
  unsigned native_vertex_fetch;
  uint64_t native_vertex_bytes;
  unsigned pack_scalar,pack_full_prefix,pack_unorm8,pack_typed,pack_skip_prefix_zero;
  unsigned pack_cache_enabled,pack_invalidation_scan;
  uint64_t pack_invalidation_scans,pack_invalidation_skips;
  struct PS4GLPackedCache *packed_cache;
  uint64_t next_packed_token;
  unsigned gpu_packed_cache_enabled,gpu_packed_recycle,gpu_packed_fit;
  unsigned gpu_packed_suffix,index_range_cache;
  uint64_t next_index_generation;
  struct { PS4GLIndexRange ways[2]; unsigned replace; } index_ranges[512];
  uint64_t issued_draws,gpu_packed_skipped_bytes,index_range_hits,index_range_scanned,index_range_saved;
  uint64_t gpu_packed_fit_reuses,gpu_packed_reuploads;
  struct PS4GLGpuPackedCache *gpu_packed_cache;
  size_t gpu_packed_bytes;
  uint64_t gpu_packed_reuses,gpu_packed_hits,gpu_packed_uploads,gpu_packed_hit_bytes,gpu_packed_upload_bytes,gpu_packed_fallbacks;
  int (*bind_packed_vertices)(struct PS4GLContext *,uint64_t,const void *,size_t,size_t);
  void (*discard_packed_vertices)(struct PS4GLContext *,uint64_t);
  void (*retire_packed_vertices)(struct PS4GLContext *,int);
  size_t pack_cache_bytes;
  unsigned cpu_packed_recycle,cpu_packed_large,cpu_packed_page_pool;
  uint64_t cpu_packed_slot_evictions,cpu_packed_budget_evictions;
  uint64_t cpu_packed_size_allocations[4];
  size_t pack_cache_pool_bytes;
  uint64_t cpu_packed_allocations,cpu_packed_reuses;
  uint64_t pack_cache_hits,pack_cache_misses,pack_cache_hit_bytes,pack_cache_invalidations;
  uint64_t pack_exact_bytes,pack_prefix_bytes,pack_unorm8_bytes,pack_typed_bytes;
  uint64_t pack_conversion_bytes[8],pack_conversion_missing_rows[8];
  uint64_t upload_probe_draws,upload_probe_bytes,upload_probe_checked,upload_probe_checked_bytes,upload_probe_matches,upload_probe_match_bytes;
  PS4GLRecordingResources recording;
  unsigned detached_recordings; /* Serial backend: at most one submitted owner. */
  unsigned snapshot_pool_enabled;
  PS4GLSnapshot *snapshot_pool[2];
  unsigned snapshot_pool_capacity[2];
  uint64_t snapshot_record_allocations,snapshot_record_reuses;
  unsigned upload_pages_transient,upload_pages_large;
  uint64_t upload_page_creates,upload_page_reuses;
  size_t upload_memory_bytes;
  const char *allocation_failure;
  /* Immutable payload: packed vertices followed by indices; index type 0 for arrays. */
  VkPipeline (*select_pipeline)(struct PS4GLContext *, PS4GLProgram *);
  size_t (*draw_uniform_bytes)(struct PS4GLContext *, const PS4GLProgram *);
  unsigned upload_rollovers;
  int (*upload_uniforms)(struct PS4GLContext *, const PS4GLProgram *);
  int (*begin_frame)(struct PS4GLContext *); /* optional lazy owner: 1 success */
  int (*blit_color)(struct PS4GLContext *, GLint, GLint, GLint, GLint, GLsizei, GLsizei);
  int (*copy_texture)(struct PS4GLContext *, PS4GLTexture *, GLint, GLint, GLint, GLint, GLsizei, GLsizei);
  int (*capture_texture)(struct PS4GLContext *, PS4GLTexture *, void *);
  int (*finish_commands)(struct PS4GLContext *);
  uintptr_t sync_tokens[PS4GL_SYNC_OBJECTS];
  uint64_t sync_serials[PS4GL_SYNC_OBJECTS];
  unsigned diagnostic_async_sync;
  uint64_t diagnostic_dispatch_lookups;
  uint64_t async_sync_fences,async_sync_guards;
  int (*insert_sync)(struct PS4GLContext *,uint64_t *);
  /* 0 already complete, 1 timeout, 2 completed during wait, -1 failure. */
  int (*wait_sync)(struct PS4GLContext *,uint64_t,uint64_t);
  int (*sync_texture)(struct PS4GLContext *, PS4GLTexture *);
  int (*read_pixels)(struct PS4GLContext *, GLint, GLint, GLsizei, GLsizei, void *);
  /* Reserve immutable upload storage and record bindings. Writable only until
   * command submission; even a rejected draw retains it until retirement. */
  void *(*map_vertices)(struct PS4GLContext *, size_t, size_t, GLenum);
  int (*upload_vertices)(struct PS4GLContext *, const void *, size_t, size_t, GLenum);
} PS4GLContext;
typedef void (*PS4GLProc)(void);
int ps4glInit(PS4GLContext *, GLint width, GLint height);
void ps4glMakeCurrent(PS4GLContext *);
/* Attach/detach only while the caller owns the command buffer's recording. */
void ps4glBeginPass(VkCommandBuffer);
void ps4glEndPass(void);
/* Managed frame: command recording is active, but no Vulkan render pass is open.
 * Default pass must LOAD/STORE in GENERAL; owner transitions default image.
 * Native backend must support signed viewport heights (OpenGNM does). */
void ps4glBeginFrame(VkCommandBuffer, VkRenderPass, VkFramebuffer, GLint, GLint);
void ps4glEndFrame(void);
/* Private attachment storage for the backend 3D target, not general renderbuffers. */
void ps4glFramebufferDepthStencil(void);
int ps4glHasDepthStencil(PS4GLContext *);
void glGenFramebuffers(GLsizei, GLuint *);
void glBindFramebuffer(GLenum, GLuint);
void glBlitFramebuffer(GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLbitfield,GLenum);
void glDeleteFramebuffers(GLsizei, const GLuint *);
GLboolean glIsFramebuffer(GLuint);
void glFramebufferTexture2D(GLenum, GLenum, GLenum, GLuint, GLint);
void glFramebufferTextureLayer(GLenum, GLenum, GLuint, GLint, GLint);
GLenum glCheckFramebufferStatus(GLenum);
GLuint ps4glFramebufferTexture(const PS4GLContext *);
PS4GLTexture *ps4glFramebufferTextureObject(PS4GLContext *);
PS4GLTexture *ps4glFramebufferColorObject(PS4GLContext *,unsigned);
unsigned ps4glDrawBufferMask(const PS4GLContext *);
int ps4glFramebufferSamplesTexture(PS4GLContext *,const PS4GLTexture *);
unsigned ps4glReadBufferIndex(const PS4GLContext *);
void ps4glDestroyFramebuffers(PS4GLContext *);
void ps4glConfigureShaderCompiler(VkRenderPass, PS4GLCompileSource, PS4GLLinkSources);
GLuint glCreateShader(GLenum);
void glShaderSource(GLuint, GLsizei, const char *const *, const GLint *);
void glCompileShader(GLuint);
void glReleaseShaderCompiler(void);
void glDeleteShader(GLuint);
GLboolean glIsShader(GLuint);
void glGetShaderiv(GLuint, GLenum, GLint *);
void glGetShaderInfoLog(GLuint, GLsizei, GLsizei *, char *);
void glGetShaderSource(GLuint, GLsizei, GLsizei *, char *);
GLuint glCreateProgram(void);
void glAttachShader(GLuint, GLuint);
void glDetachShader(GLuint, GLuint);
void glLinkProgram(GLuint);
void glBindAttribLocation(GLuint, GLuint, const GLchar *);
GLint glGetAttribLocation(GLuint, const GLchar *);
void glGetProgramInfoLog(GLuint, GLsizei, GLsizei *, char *);

/* Return a free program slot, growing metadata only; -1 on allocation/cap failure. */
int ps4glFreeProgramSlot(PS4GLContext*);
void ps4glDestroyShaderObjects(PS4GLContext *);
PS4GLProc ps4glGetProcAddress(const char *);
PS4GLContext *ps4glCurrentContext(void);
/* Explicit Vulkan-SPIR-V import, not glCompileShader/glLinkProgram. Bounded float default-uniform blocks;
 * 32-bit float/int/uint vertex inputs at locations 0..7 are supported. Clip coordinates must already
 * use Vulkan conventions (Y flipped and depth mapped to [0,1]). */
GLuint ps4glCreateProgramSPIRV(VkDevice, VkRenderPass,
                             const uint32_t *, size_t, const uint32_t *, size_t);
/* Owner must end recording and retire ALL commands using these objects first. */
void ps4glDestroyPrograms(VkDevice, PS4GLContext *);
void glGenBuffers(GLsizei, GLuint *);
void glBindBuffer(GLenum, GLuint);
void glDeleteBuffers(GLsizei, const GLuint *);
GLboolean glIsBuffer(GLuint);
void glBufferData(GLenum, GLsizeiptr, const void *, GLenum);
void glBufferSubData(GLenum, GLintptr, GLsizeiptr, const void *);
void *glMapBufferRange(GLenum,GLintptr,GLsizeiptr,GLbitfield);
GLboolean glUnmapBuffer(GLenum);
void glFlushMappedBufferRange(GLenum,GLintptr,GLsizeiptr);
void glGetBufferPointerv(GLenum,GLenum,void**);
void glCopyBufferSubData(GLenum,GLenum,GLintptr,GLintptr,GLsizeiptr);
void glGetBufferParameteri64v(GLenum,GLenum,int64_t*);
void glGetBufferParameteriv(GLenum, GLenum, GLint *);
void glVertexAttribPointer(GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
void glVertexAttribDivisor(GLuint,GLuint);
void glDrawArraysInstanced(GLenum,GLint,GLsizei,GLsizei);
void glDrawElementsInstanced(GLenum,GLsizei,GLenum,const void*,GLsizei);
void glVertexAttribIPointer(GLuint, GLint, GLenum, GLsizei, const void *);
void glVertexAttribI4i(GLuint, GLint, GLint, GLint, GLint);
void glVertexAttribI4ui(GLuint, GLuint, GLuint, GLuint, GLuint);
void glVertexAttribI4iv(GLuint, const GLint *);
void glVertexAttribI4uiv(GLuint, const GLuint *);
void glVertexAttrib1f(GLuint,GLfloat);
void glVertexAttrib1fv(GLuint,const GLfloat *);
void glVertexAttrib2f(GLuint,GLfloat,GLfloat);
void glVertexAttrib3f(GLuint,GLfloat,GLfloat,GLfloat);
void glVertexAttrib4f(GLuint,GLfloat,GLfloat,GLfloat,GLfloat);
void glDrawRangeElements(GLenum,GLuint,GLuint,GLsizei,GLenum,const void *);
void glVertexAttrib2fv(GLuint, const GLfloat *);
void glVertexAttrib3fv(GLuint, const GLfloat *);
void glVertexAttrib4fv(GLuint, const GLfloat *);
void glEnableVertexAttribArray(GLuint);
void glDisableVertexAttribArray(GLuint);
/* Pack active inputs into the imported program's canonical float layout. */
int ps4glPackVertices(PS4GLContext *, const PS4GLProgram *, GLsizei, void *);
void ps4glClearPackedCache(PS4GLContext *);
void ps4glClearPackedPool(PS4GLContext *);
void ps4glClearMapStaging(struct PS4GLContext *);
void ps4glDestroyBuffers(PS4GLContext *);
void ps4glConfigureVertexDevice(VkPhysicalDevice, VkDevice);
/* Only after fences complete AND all referencing command buffers are reset. */
/* Caller must prove this bundle completed and reset/discard its command buffer.
 * Retains reusable pages in that bundle; never swaps the active recording.
 * Does not alter frame-owner registration or enable overlapping submission. */
void ps4glRetireRecordingResources(PS4GLContext *,PS4GLRecordingResources *);
void ps4glDiscardRecordingResources(PS4GLContext *,PS4GLRecordingResources *);
void ps4glReleaseVertexSnapshots(PS4GLContext *);
void glUseProgram(GLuint);
void glDeleteProgram(GLuint);
GLboolean glIsProgram(GLuint);
void glGetProgramiv(GLuint, GLenum, GLint *);
GLint glGetUniformLocation(GLuint, const char *);
void glUniform2iv(GLint,GLsizei,const GLint*);
void glUniform2i(GLint,GLint,GLint);
void glUniform3iv(GLint,GLsizei,const GLint*);
void glUniform3i(GLint,GLint,GLint,GLint);
void glUniform4iv(GLint,GLsizei,const GLint*);
void glUniform4i(GLint,GLint,GLint,GLint,GLint);
void glUniform1uiv(GLint,GLsizei,const GLuint*);
void glUniform1ui(GLint,GLuint);
void glUniform2uiv(GLint,GLsizei,const GLuint*);
void glUniform2ui(GLint,GLuint,GLuint);
void glUniform3uiv(GLint,GLsizei,const GLuint*);
void glUniform3ui(GLint,GLuint,GLuint,GLuint);
void glUniform4uiv(GLint,GLsizei,const GLuint*);
void glUniform4ui(GLint,GLuint,GLuint,GLuint,GLuint);
void glUniform1i(GLint, GLint);
void glUniform1iv(GLint, GLsizei, const GLint *);
void glGenSamplers(GLsizei,GLuint*);
void glDeleteSamplers(GLsizei,const GLuint*);
void glBindSampler(GLuint,GLuint);
void glSamplerParameteri(GLuint,GLenum,GLint);
void glSamplerParameteriv(GLuint,GLenum,const GLint*);
void glSamplerParameterf(GLuint,GLenum,GLfloat);
void glSamplerParameterfv(GLuint,GLenum,const GLfloat*);
void glGetSamplerParameteriv(GLuint,GLenum,GLint*);
void glGetSamplerParameterfv(GLuint,GLenum,GLfloat*);
GLboolean glIsSampler(GLuint);
void glGenTextures(GLsizei, GLuint *);
void glBindTexture(GLenum, GLuint);
void glDeleteTextures(GLsizei, const GLuint *);
GLboolean glIsTexture(GLuint);
void glActiveTexture(GLenum);
void glPixelStorei(GLenum, GLint);
void glReadPixels(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
void glTexStorage3D(GLenum,GLsizei,GLenum,GLsizei,GLsizei,GLsizei);
void glTexSubImage3D(GLenum,GLint,GLint,GLint,GLint,GLsizei,GLsizei,GLsizei,GLenum,GLenum,const void*);
void glTexStorage2D(GLenum,GLsizei,GLenum,GLsizei,GLsizei);
void glGetTexParameteriv(GLenum,GLenum,GLint*);
void glGetTexParameterfv(GLenum,GLenum,GLfloat*);
void glTexParameteriv(GLenum,GLenum,const GLint*);
void glTexParameteri(GLenum, GLenum, GLint);
void glCopyTexImage2D(GLenum, GLint, GLenum, GLint, GLint, GLsizei, GLsizei, GLint);
void glCopyTexSubImage2D(GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei);
void glTexImage1D(GLenum, GLint, GLint, GLsizei, GLint, GLenum, GLenum, const void *);
int ps4glMarkTextureWritten(PS4GLContext*,PS4GLTexture*);
void glGenerateMipmap(GLenum target);
void glTexImage2D(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
void glTexSubImage2D(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *);
const PS4GLTexture *ps4glVolumeAtUnit(PS4GLContext *, unsigned);
const PS4GLTexture *ps4glCubeAtUnit(PS4GLContext *, unsigned);
const PS4GLTexture *ps4glOneDimensionalAtUnit(PS4GLContext *, unsigned);
const PS4GLTexture *ps4glRectangleAtUnit(PS4GLContext *, unsigned);
const PS4GLTexture *ps4glTextureAtUnit(PS4GLContext *, unsigned);
void ps4glDestroyTextures(PS4GLContext *);
void glUniform1f(GLint, GLfloat);
void glUniform2f(GLint, GLfloat, GLfloat);
void glUniform3f(GLint, GLfloat, GLfloat, GLfloat);
void glUniform4f(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
void glUniform1fv(GLint, GLsizei, const GLfloat *);
void glUniform2fv(GLint, GLsizei, const GLfloat *);
void glUniform3fv(GLint, GLsizei, const GLfloat *);
void glUniform4fv(GLint, GLsizei, const GLfloat *);
void glUniformMatrix4fv(GLint, GLsizei, GLboolean, const GLfloat *);
void glDrawArrays(GLenum, GLint, GLsizei);
void glDrawElements(GLenum, GLsizei, GLenum, const void *);
void glClearColor(GLfloat, GLfloat, GLfloat, GLfloat);
void glClear(GLbitfield);
void glScissor(GLint, GLint, GLsizei, GLsizei);
void glViewport(GLint, GLint, GLsizei, GLsizei);
void glBlendFunc(GLenum, GLenum);
void glBlendFuncSeparate(GLenum, GLenum, GLenum, GLenum);
void glBlendEquation(GLenum);
void glBlendEquationSeparate(GLenum, GLenum);
void glEnable(GLenum);
void glDisable(GLenum);
GLboolean glIsEnabled(GLenum);
void glColorMask(GLboolean,GLboolean,GLboolean,GLboolean);
void glClearDepth(double);
void glClearStencil(GLint);
void glDepthFunc(GLenum);
void glStencilFuncSeparate(GLenum, GLenum, GLint, GLuint);
void glStencilOpSeparate(GLenum, GLenum, GLenum, GLenum);
void glStencilMaskSeparate(GLenum, GLuint);
void glStencilFunc(GLenum,GLint,GLuint);
void glStencilOp(GLenum,GLenum,GLenum);
void glStencilMask(GLuint);
void glPolygonOffset(GLfloat,GLfloat);
int ps4glNativePolygonOffset(PS4GLContext*,int);
void glDepthMask(GLboolean);
void glGetBooleanv(GLenum, GLboolean *);
GLenum glGetError(void);
void glGetIntegerv(GLenum, GLint *);
void glGetFloatv(GLenum, GLfloat *);
static inline unsigned ps4glFormatMask(GLenum internal){
  return internal==GL_R8 || internal==GL_RED ? 1 : internal==GL_RG8 || internal==GL_RG ? 3 : 15;
}
int ps4glReadNativeImage(PS4GLContext*,VkImage,GLsizei,GLsizei,void*);
#endif
