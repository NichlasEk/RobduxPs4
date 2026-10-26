#include <GLES2/gl2.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
unsigned char cordial_rgb_observed[4];
unsigned cordial_rgb_error;
static GLint zloc,tintloc;
static void draw(float r,float g,float b,float a){glUniform1f(zloc,0);glUniform4f(tintloc,r,g,b,a);glDrawArrays(GL_TRIANGLES,0,3);}
static int pixel_at(int x,int y,int r,int g,int b,int a){
 glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_rgb_observed);cordial_rgb_error=glGetError();
 int expected[]={r,g,b,a};
 for(int i=0;i<4;++i){int d=(int)cordial_rgb_observed[i]-expected[i];if(d < -2 || d > 2)return 0;}
 return !cordial_rgb_error;
}
#define pixel(r,g,b,a) pixel_at(1,1,r,g,b,a)
int cordial_renderbuffer_rgb_test(void){
 GLuint rb[2],fb[2];glGenRenderbuffers(2,rb);glGenFramebuffers(2,fb);
 for(int i=0;i<2;++i){glBindRenderbuffer(GL_RENDERBUFFER,rb[i]);glRenderbufferStorage(GL_RENDERBUFFER,i?GL_RGBA4:GL_RGB565,16,16);
  glBindFramebuffer(GL_FRAMEBUFFER,fb[i]);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,rb[i]);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);}
 glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);glBindRenderbuffer(GL_RENDERBUFFER,rb[0]);
 GLint value=-1;glGetIntegerv(GL_ALPHA_BITS,&value);CHECK(value==0);
 glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_ALPHA_SIZE,&value);CHECK(value==0);
 glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_INTERNAL_FORMAT,&value);CHECK(value==GL_RGB565);
 const char* vertex="#version 100\nattribute vec2 position;uniform float depth;void main(){gl_Position=vec4(position,depth,1.0);}";
 const char* fragment="#version 100\nprecision mediump float;uniform vec4 tint;void main(){gl_FragColor=tint;}";
 GLuint vs=glCreateShader(GL_VERTEX_SHADER),fs=glCreateShader(GL_FRAGMENT_SHADER);GLint ok;
 glShaderSource(vs,1,&vertex,0);glCompileShader(vs);glGetShaderiv(vs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 glShaderSource(fs,1,&fragment,0);glCompileShader(fs);glGetShaderiv(fs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 GLuint program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glBindAttribLocation(program,0,"position");glLinkProgram(program);glGetProgramiv(program,GL_LINK_STATUS,&ok);CHECK(ok);glUseProgram(program);
 zloc=glGetUniformLocation(program,"depth");tintloc=glGetUniformLocation(program,"tint");CHECK(zloc>=0 && tintloc>=0);
 const GLfloat vertices[]={-1,-1,3,-1,-1,3};GLuint vbo;glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,0);glEnableVertexAttribArray(0);glViewport(0,0,16,16);

 // First use is a draw: destination alpha must already be one without a clear.
 glEnable(GL_BLEND);glBlendFunc(GL_DST_ALPHA,GL_ZERO);draw(1,0,0,0);CHECK(pixel(255,0,0,255));
 glClearColor(0,0,1,0);glClear(GL_COLOR_BUFFER_BIT);CHECK(pixel(0,0,255,255));
 glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);draw(1,0,0,.25f);CHECK(pixel(64,0,191,255));
 glBlendFunc(GL_DST_ALPHA,GL_ONE_MINUS_DST_ALPHA);draw(0,1,0,.125f);CHECK(pixel(0,255,0,255));
 glBlendFunc(GL_ONE_MINUS_DST_ALPHA,GL_ONE);draw(1,0,0,1);CHECK(pixel(0,255,0,255));
 glDisable(GL_BLEND);draw(1,0,1,0);CHECK(pixel(255,0,255,255));
 glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_TRUE);glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);draw(0,0,0,0);CHECK(pixel(255,0,255,255));
 GLboolean mask[4];glGetBooleanv(GL_COLOR_WRITEMASK,mask);CHECK(!mask[0]&&!mask[1]&&!mask[2]&&mask[3]);
 glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_FALSE);glClearColor(0,0,1,0);glClear(GL_COLOR_BUFFER_BIT);CHECK(pixel(0,0,255,255));
 glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
 glEnable(GL_SCISSOR_TEST);glScissor(0,0,4,4);glClearColor(1,0,0,0);glClear(GL_COLOR_BUFFER_BIT);glDisable(GL_SCISSOR_TEST);
 CHECK(pixel(255,0,0,255));CHECK(pixel_at(8,8,0,0,255,255));
 // Copies must carry real alpha=1 into an ordinary RGBA texture attachment.
 GLuint tex,copyfb;glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
 glCopyTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,0,0,16,16,0);
 glGenFramebuffers(1,&copyfb);glBindFramebuffer(GL_FRAMEBUFFER,copyfb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);
 CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);CHECK(pixel(255,0,0,255));CHECK(pixel_at(8,8,0,0,255,255));
 glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);glClearColor(0,1,0,0);glClear(GL_COLOR_BUFFER_BIT);glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,4,4);
 glBindFramebuffer(GL_FRAMEBUFFER,copyfb);CHECK(pixel(0,255,0,255));
 // RGB pipeline variants must not suppress alpha on an RGBA framebuffer.
 glBindFramebuffer(GL_FRAMEBUFFER,fb[1]);glGetIntegerv(GL_ALPHA_BITS,&value);CHECK(value==8);
 glClearColor(0,0,1,.25f);glClear(GL_COLOR_BUFFER_BIT);CHECK(pixel(0,0,255,64));
 draw(1,0,0,.5f);CHECK(pixel(255,0,0,128));
 glUseProgram(0);glDisableVertexAttribArray(0);glDeleteBuffers(1,&vbo);glDeleteProgram(program);glDeleteShader(vs);glDeleteShader(fs);
 glDeleteFramebuffers(1,&copyfb);glDeleteTextures(1,&tex);glDeleteFramebuffers(2,fb);glDeleteRenderbuffers(2,rb);CHECK(glGetError()==0);
 return 0;
}
