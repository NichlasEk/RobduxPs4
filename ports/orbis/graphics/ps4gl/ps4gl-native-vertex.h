#ifndef PS4GL_NATIVE_VERTEX_H
#define PS4GL_NATIVE_VERTEX_H
#include "ps4gl.h"
/* Keep the existing output row layout, attribute offsets and immutable ownership.
 * Only a non-instanced array with all required components retains its type.
 * Missing components, constants and divisors use existing conversion.
 * Three components use a four-component fetch with a zero-padded unused lane.
 * Both packer and pipeline use this same decision. */
static inline VkFormat ps4glNativeVertexFormat(const PS4GLContext *ctx,const PS4GLProgram *p,unsigned i){
  const PS4GLAttrib *a=&ctx->attribs[i];unsigned n=p->components[i];
  if(!ctx->native_vertex_fetch || ctx->pack_scalar || !a->enabled || a->divisor ||
     a->size<(GLint)n || n<1 || n>4)return VK_FORMAT_UNDEFINED;
  int integer=p->input_types[i]==GL_INT || p->input_types[i]==GL_UNSIGNED_INT;
#define PICK(A,B,C) (n==1?(A):n==2?(B):(C))
  switch(a->type){
  case GL_UNSIGNED_BYTE:return integer?PICK(VK_FORMAT_R8_UINT,VK_FORMAT_R8G8_UINT,VK_FORMAT_R8G8B8A8_UINT):a->normalized?PICK(VK_FORMAT_R8_UNORM,VK_FORMAT_R8G8_UNORM,VK_FORMAT_R8G8B8A8_UNORM):PICK(VK_FORMAT_R8_USCALED,VK_FORMAT_R8G8_USCALED,VK_FORMAT_R8G8B8A8_USCALED);
  case GL_BYTE:return integer?PICK(VK_FORMAT_R8_SINT,VK_FORMAT_R8G8_SINT,VK_FORMAT_R8G8B8A8_SINT):a->normalized?PICK(VK_FORMAT_R8_SNORM,VK_FORMAT_R8G8_SNORM,VK_FORMAT_R8G8B8A8_SNORM):PICK(VK_FORMAT_R8_SSCALED,VK_FORMAT_R8G8_SSCALED,VK_FORMAT_R8G8B8A8_SSCALED);
  case GL_UNSIGNED_SHORT:return integer?PICK(VK_FORMAT_R16_UINT,VK_FORMAT_R16G16_UINT,VK_FORMAT_R16G16B16A16_UINT):a->normalized?PICK(VK_FORMAT_R16_UNORM,VK_FORMAT_R16G16_UNORM,VK_FORMAT_R16G16B16A16_UNORM):PICK(VK_FORMAT_R16_USCALED,VK_FORMAT_R16G16_USCALED,VK_FORMAT_R16G16B16A16_USCALED);
  case GL_SHORT:return integer?PICK(VK_FORMAT_R16_SINT,VK_FORMAT_R16G16_SINT,VK_FORMAT_R16G16B16A16_SINT):a->normalized?PICK(VK_FORMAT_R16_SNORM,VK_FORMAT_R16G16_SNORM,VK_FORMAT_R16G16B16A16_SNORM):PICK(VK_FORMAT_R16_SSCALED,VK_FORMAT_R16G16_SSCALED,VK_FORMAT_R16G16B16A16_SSCALED);
  default:return VK_FORMAT_UNDEFINED;
  }
#undef PICK
}
#endif
