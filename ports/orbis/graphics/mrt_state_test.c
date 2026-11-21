#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "ps4gl/ps4gl.h"
static PS4GLContext ctx;
int main(void){
 assert(ps4glInit(&ctx,32,32));ps4glMakeCurrent(&ctx);
 GLuint textures[4],fb[2];glGenTextures(4,textures);glGenFramebuffers(2,fb);
 glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);
 for(unsigned i=0;i<4;++i){glBindTexture(GL_TEXTURE_2D,textures[i]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,8,8,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
  glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0+i,GL_TEXTURE_2D,textures[i],0);}
 assert(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 GLenum buffers[]={0,GL_COLOR_ATTACHMENT0+1,0,GL_COLOR_ATTACHMENT0+3};glDrawBuffers(4,buffers);
 GLint value;for(unsigned i=0;i<4;++i){glGetIntegerv(GL_DRAW_BUFFER0+i,&value);assert(value==(GLint)buffers[i]);}
 glDrawBuffers(5,buffers);assert(glGetError()==GL_INVALID_VALUE);
 GLenum wrong[]={GL_COLOR_ATTACHMENT0+1};glDrawBuffers(1,wrong);assert(glGetError()==GL_INVALID_OPERATION);
 glGetIntegerv(GL_DRAW_BUFFER0+3,&value);assert(value==GL_COLOR_ATTACHMENT0+3);
 glReadBuffer(GL_COLOR_ATTACHMENT0+2);glGetIntegerv(GL_READ_BUFFER,&value);assert(value==GL_COLOR_ATTACHMENT0+2);
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fb[1]);glGetIntegerv(GL_READ_BUFFER,&value);assert(value==GL_COLOR_ATTACHMENT0+2);
 glGetIntegerv(GL_DRAW_BUFFER0,&value);assert(value==GL_COLOR_ATTACHMENT0);
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fb[0]);glGetIntegerv(GL_DRAW_BUFFER0+3,&value);assert(value==GL_COLOR_ATTACHMENT0+3);
 glBindTexture(GL_TEXTURE_2D,textures[3]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,4,8,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
 assert(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_INCOMPLETE_DIMENSIONS);
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,8,8,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
 glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0+4,GL_TEXTURE_2D,textures[3],0);assert(glGetError()==GL_INVALID_ENUM);
 assert(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fb[1]);glDeleteTextures(1,&textures[1]);
 glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0+1,0x8cd0,&value);assert(value==0);
 glReadBuffer(0);glGetIntegerv(GL_READ_BUFFER,&value);assert(value==0);
 glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(2,fb);glDeleteTextures(4,textures);
 assert(glGetError()==GL_NO_ERROR);assert(!ctx.texture_bytes);
 ps4glDestroyFramebuffers(&ctx);ps4glDestroyTextures(&ctx);ps4glMakeCurrent(NULL);
 puts("PASS MRT state: bounds, rejected-call preservation, per-FBO draw/read selection, dimensions and secondary lifetime");
}
