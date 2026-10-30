#ifndef PS4GL_BINDINGS_H
#define PS4GL_BINDINGS_H
#include <stddef.h>
#define PS4GL_MAX_SAMPLERS 8
#define PS4GL_MAX_ATTRIBS 16
/* Combined named UBO slots, shared by translation, reflection and GPU upload. */
#define PS4GL_MAX_UNIFORM_BLOCKS 6
typedef struct PS4GLAttributeBinding { char name[64]; unsigned index; } PS4GLAttributeBinding;
#endif
