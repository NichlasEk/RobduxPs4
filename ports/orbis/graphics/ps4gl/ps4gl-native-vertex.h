#ifndef PS4GL_NATIVE_VERTEX_H
#define PS4GL_NATIVE_VERTEX_H
#include "ps4gl.h"
/* Keep the existing output row layout, attribute offsets and immutable ownership.
 * Only a non-instanced array with all required components retains its type.
 * Missing components, constants and scaled floats use existing conversion.
 * Three components use a four-component fetch with a zero-padded unused lane.
 * Both packer and pipeline use this same decision. */
static inline VkFormat ps4glNativeVertexFormat(const PS4GLContext *ctx,const PS4GLProgram *p,unsigned i){
  const PS4GLAttrib *a=&ctx->attribs[i];unsigned n=p->components[i];
  if(!ctx->native_vertex_fetch || ctx->pack_scalar || !a->enabled || a->divisor ||
     a->size<(GLint)n || n<1 || n>4)return VK_FORMAT_UNDEFINED;
  int integer=p->input_types[i]==GL_INT || p->input_types[i]==GL_UNSIGNED_INT;
  if(!integer && !a->normalized)return VK_FORMAT_UNDEFINED;
#define PICK(A,B,C) (n==1?(A):n==2?(B):(C))
  switch(a->type){
  case GL_UNSIGNED_BYTE:return integer?PICK(VK_FORMAT_R8_UINT,VK_FORMAT_R8G8_UINT,VK_FORMAT_R8G8B8A8_UINT):PICK(VK_FORMAT_R8_UNORM,VK_FORMAT_R8G8_UNORM,VK_FORMAT_R8G8B8A8_UNORM);
  case GL_BYTE:return integer?PICK(VK_FORMAT_R8_SINT,VK_FORMAT_R8G8_SINT,VK_FORMAT_R8G8B8A8_SINT):PICK(VK_FORMAT_R8_SNORM,VK_FORMAT_R8G8_SNORM,VK_FORMAT_R8G8B8A8_SNORM);
  case GL_UNSIGNED_SHORT:return integer?PICK(VK_FORMAT_R16_UINT,VK_FORMAT_R16G16_UINT,VK_FORMAT_R16G16B16A16_UINT):PICK(VK_FORMAT_R16_UNORM,VK_FORMAT_R16G16_UNORM,VK_FORMAT_R16G16B16A16_UNORM);
  case GL_SHORT:return integer?PICK(VK_FORMAT_R16_SINT,VK_FORMAT_R16G16_SINT,VK_FORMAT_R16G16B16A16_SINT):PICK(VK_FORMAT_R16_SNORM,VK_FORMAT_R16G16_SNORM,VK_FORMAT_R16G16B16A16_SNORM);
  default:return VK_FORMAT_UNDEFINED;
  }
#undef PICK
}
#endif
