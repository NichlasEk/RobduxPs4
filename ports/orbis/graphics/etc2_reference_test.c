/* Standalone decoder control: compare the vendored CPU decoder with a real
 * GLES3 implementation. No client process or proprietary texture data is used.
 * cc -O2 etc2_reference_test.c third_party/detex/{decompress-etc,decompress-eac,clamp}.c -lEGL -lGLESv2 -o etc2-reference
 */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <string.h>
#include "third_party/detex/detex.h"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line %d GL=%x\n",__LINE__,glGetError());return 1;}}while(0)
static uint32_t state=0x17c2eac;
static unsigned random_byte(void){state^=state<<13;state^=state>>17;state^=state<<5;return state&255;}
int main(void){
 EGLDisplay d=eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA,EGL_DEFAULT_DISPLAY,0);
 EGLint major,minor;CHECK(eglInitialize(d,&major,&minor));CHECK(eglBindAPI(EGL_OPENGL_ES_API));
 EGLConfig config;EGLint n;EGLint attrs[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_NONE};
 CHECK(eglChooseConfig(d,attrs,&config,1,&n)&&n);EGLint ca[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
 EGLContext context=eglCreateContext(d,config,EGL_NO_CONTEXT,ca);CHECK(eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,context));
 printf("Renderer: %s\nVersion: %s\n",glGetString(GL_RENDERER),glGetString(GL_VERSION));
 const char* source[]={"#version 300 es\nvoid main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.-1.,0,1);}",
 "#version 300 es\nprecision highp float;uniform sampler2D tex;out vec4 color;void main(){color=texelFetch(tex,ivec2(gl_FragCoord.xy),0);}"};
 GLuint program=glCreateProgram();for(int i=0;i<2;++i){GLuint shader=glCreateShader(i?GL_FRAGMENT_SHADER:GL_VERTEX_SHADER);glShaderSource(shader,1,&source[i],NULL);glCompileShader(shader);GLint ok;glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);CHECK(ok);glAttachShader(program,shader);glDeleteShader(shader);}
 glLinkProgram(program);GLint ok;glGetProgramiv(program,GL_LINK_STATUS,&ok);CHECK(ok);glUseProgram(program);
 GLuint target,fb,tex;glGenTextures(1,&target);glBindTexture(GL_TEXTURE_2D,target);glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,4,4);
 glGenFramebuffers(1,&fb);glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);glDisable(GL_DITHER);/* Explicit raw-colour control when the implementation exposes it. */
 GLint extensions=0;glGetIntegerv(GL_NUM_EXTENSIONS,&extensions);for(GLint e=0;e<extensions;++e)
  if(!strcmp((const char*)glGetStringi(GL_EXTENSIONS,e),"GL_EXT_sRGB_write_control"))glDisable(0x8DB9);
 glViewport(0,0,4,4);
 GLint encoding=0;glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING,&encoding);printf("Target encoding=%x GL=%x\n",encoding,glGetError());
 unsigned modes[5]={};
 for(unsigned alpha=0;alpha<2;++alpha)for(unsigned i=0;i<4096;++i){
  uint8_t data[16];for(unsigned k=0;k<sizeof(data);++k)data[k]=random_byte();
  uint32_t decoded[16],actual[16];unsigned mode=detexGetModeETC2(data+(alpha?8:0));CHECK(mode<5);++modes[mode];
  CHECK(alpha?detexDecompressBlockETC2_EAC(data,DETEX_MODE_MASK_ALL,0,(uint8_t*)decoded):detexDecompressBlockETC2(data,DETEX_MODE_MASK_ALL,0,(uint8_t*)decoded));
  glCompressedTexImage2D(GL_TEXTURE_2D,0,alpha?GL_COMPRESSED_RGBA8_ETC2_EAC:GL_COMPRESSED_RGB8_ETC2,4,4,0,alpha?16:8,data);CHECK(glGetError()==0);
  glFinish();glClearColor(1,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);glFinish();glReadPixels(0,0,4,4,GL_RGBA,GL_UNSIGNED_BYTE,actual);CHECK(glGetError()==0);
  if(memcmp(decoded,actual,sizeof(decoded))){fprintf(stderr,"Mismatch alpha=%u block=%u mode=%u\n",alpha,i,mode);for(unsigned k=0;k<16;++k)if(decoded[k]!=actual[k])fprintf(stderr,"pixel=%u cpu=%08x gpu=%08x\n",k,decoded[k],actual[k]);return 1;}
 }
 for(unsigned i=0;i<5;++i){printf("mode %u blocks %u\n",i,modes[i]);CHECK(modes[i]>0);}
 puts("PASS 8192 ETC2/EAC blocks exactly match GLES3 GPU decoding across all five colour modes");
 glDeleteTextures(1,&tex);glDeleteTextures(1,&target);glDeleteFramebuffers(1,&fb);glDeleteProgram(program);
 eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);eglDestroyContext(d,context);eglTerminate(d);return 0;
}
