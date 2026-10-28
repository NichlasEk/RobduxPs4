#include <GLES3/gl3.h>
#include <stdint.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
unsigned char cordial_depth_observed[4];
unsigned cordial_depth_error;
static GLint zloc,tintloc;
static void draw(float z,float r,float g,float b){glUniform1f(zloc,z);glUniform4f(tintloc,r,g,b,1);glDrawArrays(GL_TRIANGLES,0,3);}
static int pixel(int r,int g,int b){
 glReadPixels(1,1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_depth_observed);cordial_depth_error=glGetError();
 return !cordial_depth_error && cordial_depth_observed[0]==r && cordial_depth_observed[1]==g && cordial_depth_observed[2]==b && cordial_depth_observed[3]==255;
}
int cordial_renderbuffer_depth_test(void){
 GLuint rb[4],fb[2];glGenRenderbuffers(4,rb);glGenFramebuffers(2,fb);
 for(int i=0;i<2;++i){glBindRenderbuffer(GL_RENDERBUFFER,rb[i]);glRenderbufferStorage(GL_RENDERBUFFER,GL_RGBA4,16,16);
  glBindFramebuffer(GL_FRAMEBUFFER,fb[i]);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,rb[i]);}
 glBindRenderbuffer(GL_RENDERBUFFER,rb[2]);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT16,16,16);
 GLint value=-1;glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_DEPTH_SIZE,&value);CHECK(value==32);
 glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_STENCIL_SIZE,&value);CHECK(value==0);
 for(int i=0;i<2;++i){glBindFramebuffer(GL_FRAMEBUFFER,fb[i]);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,rb[2]);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);}
 glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&value);CHECK(value==GL_RENDERBUFFER);
 glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&value);CHECK(value==(GLint)rb[2]);
 value=123;glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL,&value);CHECK(glGetError()==GL_INVALID_ENUM && value==123);
 glGetIntegerv(GL_DEPTH_BITS,&value);CHECK(value==32);glGetIntegerv(GL_STENCIL_BITS,&value);CHECK(value==0);
 // Incomplete size must reject reads without modifying output.
 glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT16,8,8);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_INCOMPLETE_DIMENSIONS);
 unsigned char untouched[4]={9,8,7,6};glReadPixels(0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,untouched);
 CHECK(glGetError()==GL_INVALID_FRAMEBUFFER_OPERATION && untouched[0]==9 && untouched[3]==6);
 GLuint copy_texture;glGenTextures(1,&copy_texture);glBindTexture(GL_TEXTURE_2D,copy_texture);
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,4,4,0,GL_RGBA,GL_UNSIGNED_BYTE,0);
 glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,1,1);CHECK(glGetError()==GL_INVALID_FRAMEBUFFER_OPERATION);
 glCopyTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,0,0,1,1,0);CHECK(glGetError()==GL_INVALID_FRAMEBUFFER_OPERATION);
 glDeleteTextures(1,&copy_texture);
 glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT16,16,16);
 const char* vertex="#version 100\nattribute vec2 position;uniform float depth;uniform float slope;void main(){gl_Position=vec4(position,depth+position.x*slope,1.0);}";
 const char* fragment="#version 100\nprecision mediump float;uniform vec4 tint;void main(){gl_FragColor=tint;}";
 GLuint vs=glCreateShader(GL_VERTEX_SHADER),fs=glCreateShader(GL_FRAGMENT_SHADER);GLint ok;
 glShaderSource(vs,1,&vertex,0);glCompileShader(vs);glGetShaderiv(vs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 glShaderSource(fs,1,&fragment,0);glCompileShader(fs);glGetShaderiv(fs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 GLuint program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glBindAttribLocation(program,0,"position");glLinkProgram(program);glGetProgramiv(program,GL_LINK_STATUS,&ok);CHECK(ok);glUseProgram(program);
 zloc=glGetUniformLocation(program,"depth");tintloc=glGetUniformLocation(program,"tint");CHECK(zloc>=0 && tintloc>=0);
 const GLfloat vertices[]={-1,-1,3,-1,-1,3};GLuint vbo;glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,0);glEnableVertexAttribArray(0);glViewport(0,0,16,16);
 glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glDepthMask(GL_TRUE);
 GLint slope=glGetUniformLocation(program,"slope");CHECK(slope>=0);
 GLfloat factor=99,units=99;glGetFloatv(GL_POLYGON_OFFSET_FACTOR,&factor);glGetFloatv(GL_POLYGON_OFFSET_UNITS,&units);CHECK(factor==0 && units==0 && !glIsEnabled(GL_POLYGON_OFFSET_FILL));
 for(unsigned winding=0;winding<2;++winding)for(unsigned tilted=0;tilted<2;++tilted)for(unsigned positive=0;positive<2;++positive){
  const GLfloat reverse[]={-1,-1,-1,3,3,-1};
  glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),winding?reverse:vertices,GL_STATIC_DRAW);
  glUniform1f(slope,tilted?.125f:0);
  glDisable(GL_POLYGON_OFFSET_FILL);glDepthFunc(positive?GL_GREATER:GL_LESS);glClearDepthf(positive?0:1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
  draw(.5f,1,0,0);draw(.5f,0,1,0);CHECK(pixel(255,0,0));
  glPolygonOffset(tilted?(positive?1:-1):0,tilted?0:(positive?8:-8));
  glGetFloatv(GL_POLYGON_OFFSET_FACTOR,&factor);glGetFloatv(GL_POLYGON_OFFSET_UNITS,&units);CHECK(factor==(tilted?(positive?1:-1):0) && units==(tilted?0:(positive?8:-8)));
  glEnable(GL_POLYGON_OFFSET_FILL);CHECK(glIsEnabled(GL_POLYGON_OFFSET_FILL));draw(.5f+(tilted?(positive?-.008f:.008f):0),0,1,0);CHECK(pixel(0,255,0));
  glDisable(GL_POLYGON_OFFSET_FILL);draw(.5f,0,0,1);CHECK(pixel(0,255,0));
 }
 glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);
 glPolygonOffset(0,0);glUniform1f(slope,0);glDepthFunc(GL_LESS);

 // A depth-only attachment must not enable the physical image's hidden stencil.
 glEnable(GL_STENCIL_TEST);glStencilFunc(GL_NEVER,0,255);glStencilMask(255);
 glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);glClearDepthf(1);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
 GLenum none=GL_NONE,colour=GL_COLOR_ATTACHMENT0;glDrawBuffers(1,&none);draw(-.5f,1,0,0);
 glDrawBuffers(1,&colour);draw(.75f,0,1,0);CHECK(pixel(0,0,255));
 glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);glClearDepthf(1);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
 draw(.25f,1,0,0);draw(.75f,0,1,0);CHECK(pixel(255,0,0));
 glBindFramebuffer(GL_FRAMEBUFFER,fb[1]);glClear(GL_COLOR_BUFFER_BIT);draw(.75f,0,1,0);CHECK(pixel(0,0,255));
 draw(.125f,1,1,0);CHECK(pixel(255,255,0));
 glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);draw(.2f,0,1,1);CHECK(pixel(255,0,0));
 glClear(GL_DEPTH_BUFFER_BIT);draw(.2f,0,1,1);CHECK(pixel(0,255,255));
 // Deletion detaches only current FBO; old depth contents survive name reuse.
 glBindFramebuffer(GL_FRAMEBUFFER,fb[1]);glDeleteRenderbuffers(1,&rb[2]);
 glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&value);CHECK(value==GL_NONE);
 glBindRenderbuffer(GL_RENDERBUFFER,rb[2]);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT16,16,16);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,rb[2]);
 glClear(GL_DEPTH_BUFFER_BIT);draw(.75f,0,1,0);CHECK(pixel(0,255,0));
 glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);draw(.3f,0,1,0);CHECK(pixel(0,255,255));
 for(int i=0;i<2;++i){glBindFramebuffer(GL_FRAMEBUFFER,fb[i]);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,0);}
 glDeleteRenderbuffers(1,&rb[2]);
 // Shared stencil-only storage must ignore hidden depth even with NEVER set.
 glBindRenderbuffer(GL_RENDERBUFFER,rb[3]);glRenderbufferStorage(GL_RENDERBUFFER,GL_STENCIL_INDEX8,16,16);
 for(int i=0;i<2;++i){glBindFramebuffer(GL_FRAMEBUFFER,fb[i]);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,rb[3]);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);}
 glGetIntegerv(GL_DEPTH_BITS,&value);CHECK(value==0);glGetIntegerv(GL_STENCIL_BITS,&value);CHECK(value==8);
 glDepthFunc(GL_NEVER);glStencilFunc(GL_ALWAYS,3,255);glStencilOp(GL_KEEP,GL_KEEP,GL_REPLACE);
 glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);glClearStencil(0);glClear(GL_COLOR_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);draw(.5f,1,0,0);CHECK(pixel(255,0,0));
 glBindFramebuffer(GL_FRAMEBUFFER,fb[1]);glClear(GL_COLOR_BUFFER_BIT);glStencilFunc(GL_EQUAL,3,255);glStencilOp(GL_KEEP,GL_KEEP,GL_KEEP);draw(.5f,0,1,0);CHECK(pixel(0,255,0));
 glStencilFunc(GL_EQUAL,4,255);draw(.5f,1,1,0);CHECK(pixel(0,255,0));
 GLint four=4;glClearBufferiv(GL_STENCIL,0,&four);glGetIntegerv(GL_STENCIL_CLEAR_VALUE,&value);CHECK(value==0);draw(.5f,1,1,0);CHECK(pixel(255,255,0));
 glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);draw(.5f,0,1,1);CHECK(pixel(0,255,255));
 // Packed storage can expose both aspects, while distinct DS images remain unsupported.
 glBindRenderbuffer(GL_RENDERBUFFER,rb[3]);glRenderbufferStorage(GL_RENDERBUFFER,0x88f0,16,16);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,rb[3]);
 CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 glGetIntegerv(GL_DEPTH_BITS,&value);CHECK(value==32);glGetIntegerv(GL_STENCIL_BITS,&value);CHECK(value==8);
 glDepthFunc(GL_LESS);glStencilFunc(GL_EQUAL,2,255);glClearDepthf(.125f);glClearStencil(9);
 glClear(GL_COLOR_BUFFER_BIT);glClearBufferfi(GL_DEPTH_STENCIL,0,1,2);
 glGetIntegerv(GL_STENCIL_CLEAR_VALUE,&value);CHECK(value==9);GLfloat retained;glGetFloatv(GL_DEPTH_CLEAR_VALUE,&retained);CHECK(retained==.125f);
 draw(.25f,1,0,0);draw(.75f,0,1,0);CHECK(pixel(255,0,0));
 glStencilFunc(GL_NEVER,2,255);draw(.125f,1,1,0);CHECK(pixel(255,0,0));
 glStencilFunc(GL_ALWAYS,2,255);draw(.125f,1,1,0);CHECK(pixel(255,255,0));
 glBindRenderbuffer(GL_RENDERBUFFER,rb[2]);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT16,16,16);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,rb[2]);
 CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_UNSUPPORTED);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,rb[0]);
 CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,0);
 value=123;glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&value);
 CHECK(glGetError()==GL_INVALID_ENUM && value==123);
 glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glUseProgram(0);glDisableVertexAttribArray(0);glDeleteBuffers(1,&vbo);glDeleteProgram(program);glDeleteShader(vs);glDeleteShader(fs);
 glDeleteFramebuffers(2,fb);glDeleteRenderbuffers(4,rb);CHECK(glGetError()==0);
 return 0;
}
