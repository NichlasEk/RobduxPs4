#ifndef PS4GL_BINDINGS_H
#define PS4GL_BINDINGS_H
#include <stddef.h>
#define PS4GL_MAX_SAMPLERS 16
#define PS4GL_NAMED_UBO_BINDING 2
#define PS4GL_SAMPLER_BINDING 16
#define PS4GL_MAX_ATTRIBS 16
#define PS4GL_MAX_DRAW_BUFFERS 4
/* Combined named UBO slots, shared by translation, reflection and GPU upload. */
#define PS4GL_MAX_UNIFORM_BLOCKS 14
typedef struct PS4GLAttributeBinding { char name[64]; unsigned index; } PS4GLAttributeBinding;
/* Internal synthesized sampler-size uniforms can have two-digit slots. */
static inline int ps4glParseSamplerSlot(const char *suffix, unsigned *slot) {
  if(!suffix || !*suffix)return 0;
  unsigned n=0;
  for(const char *p=suffix;*p;++p){
    if(*p<'0'||*p>'9')return 0;
    n=n*10u+(unsigned)(*p-'0');if(n>=PS4GL_MAX_SAMPLERS)return 0;
  }
  *slot=n;return 1;
}
#endif
