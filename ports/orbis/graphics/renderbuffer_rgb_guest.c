#include <GLES3/gl3.h>
#include <stdint.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
unsigned char cordial_rgb_observed[4];
unsigned cordial_rgb_error;
uint32_t cordial_rgb_packed;
char cordial_rgb_log[1024];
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
 // Draw-buffer selection is per framebuffer and does not alter ColorMask.
 GLenum none=GL_NONE,colour=GL_COLOR_ATTACHMENT0;GLint selected;
 glDrawBuffers(1,&none);glGetIntegerv(GL_DRAW_BUFFER0,&selected);CHECK(selected==GL_NONE);
 glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);draw(0,1,0,1);CHECK(pixel(255,0,0,128));
 glGetBooleanv(GL_COLOR_WRITEMASK,mask);CHECK(mask[0]&&mask[1]&&mask[2]&&mask[3]);
 glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);glGetIntegerv(GL_DRAW_BUFFER0,&selected);CHECK(selected==GL_COLOR_ATTACHMENT0);
 glBindFramebuffer(GL_FRAMEBUFFER,fb[1]);glGetIntegerv(GL_DRAW_BUFFER0,&selected);CHECK(selected==GL_NONE);
 glDrawBuffers(1,&colour);draw(0,0,1,1);CHECK(pixel(0,0,255,255));
 glDrawBuffers(0,0);draw(1,0,0,1);CHECK(pixel(0,0,255,255));
 GLenum invalid=GL_COLOR_ATTACHMENT1;glDrawBuffers(1,&invalid);CHECK(glGetError()==GL_INVALID_OPERATION);
 glGetIntegerv(GL_DRAW_BUFFER0,&selected);CHECK(selected==GL_NONE);glDrawBuffers(1,&colour);
 // Explicit clears preserve glClear state and respect the draw buffer selection.
 GLfloat clear_saved[4],clear_after[4],explicit_colour[]={.25f,.5f,.75f,1};
 glGetFloatv(GL_COLOR_CLEAR_VALUE,clear_saved);glClearBufferfv(GL_COLOR,0,explicit_colour);CHECK(pixel(64,128,191,255));
 glGetFloatv(GL_COLOR_CLEAR_VALUE,clear_after);for(int i=0;i<4;++i)CHECK(clear_saved[i]==clear_after[i]);
 glDrawBuffers(1,&none);GLfloat black[]={0,0,0,0};glClearBufferfv(GL_COLOR,0,black);CHECK(pixel(64,128,191,255));glDrawBuffers(1,&colour);
 glClearBufferfv(GL_COLOR,1,black);CHECK(glGetError()==GL_INVALID_VALUE);CHECK(pixel(64,128,191,255));
 glInvalidateFramebuffer(GL_FRAMEBUFFER,1,&colour);CHECK(glGetError()==0);
 glClearBufferfv(GL_COLOR,0,explicit_colour);CHECK(pixel(64,128,191,255));
 glInvalidateFramebuffer(GL_FRAMEBUFFER,-1,&colour);CHECK(glGetError()==GL_INVALID_VALUE);
 glInvalidateFramebuffer(GL_FRAMEBUFFER,1,&none);CHECK(glGetError()==GL_INVALID_ENUM);
 // R/RG attachments keep absent channels invariant across clear, draw and blend.
 for(int channels=1;channels<=2;++channels){
  GLuint rg,rgfb;glGenTextures(1,&rg);glBindTexture(GL_TEXTURE_2D,rg);glTexStorage2D(GL_TEXTURE_2D,1,channels==1?GL_R8:GL_RG8,16,16);
  glGenFramebuffers(1,&rgfb);glBindFramebuffer(GL_FRAMEBUFFER,rgfb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,rg,0);
  CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
  glGetIntegerv(GL_GREEN_BITS,&value);CHECK(value==(channels==2?8:0));glGetIntegerv(GL_ALPHA_BITS,&value);CHECK(value==0);
  glEnable(GL_BLEND);glBlendFunc(GL_DST_ALPHA,GL_ZERO);draw(.25f,.5f,1,0);CHECK(pixel(64,channels==2?128:0,0,255));glDisable(GL_BLEND);
  glClearColor(.5f,.25f,1,0);glClear(GL_COLOR_BUFFER_BIT);CHECK(pixel(128,channels==2?64:0,0,255));
  glColorMask(GL_FALSE,GL_FALSE,GL_TRUE,GL_TRUE);glClearColor(1,1,1,0);glClear(GL_COLOR_BUFFER_BIT);draw(1,1,1,0);CHECK(pixel(128,channels==2?64:0,0,255));glColorMask(1,1,1,1);
  glDeleteFramebuffers(1,&rgfb);glDeleteTextures(1,&rg);
 }
 // Packed 10-bit components must survive upload, clear and shader output.
 // 513/1023 and 2/1023 cannot both survive an intermediate RGBA8 surface.
 GLuint ten,tenfb,depth;glGenTextures(1,&ten);glBindTexture(GL_TEXTURE_2D,ten);
 glTexStorage2D(GL_TEXTURE_2D,1,GL_RGB10_A2,16,16);CHECK(glGetError()==0);
 uint32_t texels[256];for(int i=0;i<256;++i)texels[i]=513u|(2u<<10)|(777u<<20)|(2u<<30);
 glTexSubImage2D(GL_TEXTURE_2D,0,0,0,16,16,GL_RGBA,GL_UNSIGNED_INT_2_10_10_10_REV,texels);CHECK(glGetError()==0);
 glGenFramebuffers(1,&tenfb);glBindFramebuffer(GL_FRAMEBUFFER,tenfb);
 glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,ten,0);
 CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 glGetIntegerv(GL_RED_BITS,&value);CHECK(value==10);glGetIntegerv(GL_ALPHA_BITS,&value);CHECK(value==2);
 cordial_rgb_packed=0;glReadPixels(1,1,1,1,GL_RGBA,GL_UNSIGNED_INT_2_10_10_10_REV,&cordial_rgb_packed);CHECK(glGetError()==0 && cordial_rgb_packed==texels[0]);
 glClearColor(513.0f/1023,2.0f/1023,777.0f/1023,2.0f/3);glClear(GL_COLOR_BUFFER_BIT);
 glReadPixels(1,1,1,1,GL_RGBA,GL_UNSIGNED_INT_2_10_10_10_REV,&cordial_rgb_packed);CHECK(glGetError()==0 && cordial_rgb_packed==texels[0]);
 CHECK(pixel(128,0,194,170));
 draw(2.0f/1023,513.0f/1023,777.0f/1023,1.0f/3);
 glReadPixels(1,1,1,1,GL_RGBA,GL_UNSIGNED_INT_2_10_10_10_REV,&cordial_rgb_packed);
 CHECK(glGetError()==0 && cordial_rgb_packed==(2u|(513u<<10)|(777u<<20)|(1u<<30)));
 glGenRenderbuffers(1,&depth);glBindRenderbuffer(GL_RENDERBUFFER,depth);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT32F,16,16);
 glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_INTERNAL_FORMAT,&value);CHECK(value==GL_DEPTH_COMPONENT32F);
 glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_DEPTH_SIZE,&value);CHECK(value==32);
 glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_STENCIL_SIZE,&value);CHECK(value==0);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glClearDepthf(.25f);GLfloat depth_one=1;glClearBufferfv(GL_DEPTH,0,&depth_one);
 GLfloat retained_depth=0;glGetFloatv(GL_DEPTH_CLEAR_VALUE,&retained_depth);CHECK(retained_depth==.25f);
 draw(513.0f/1023,2.0f/1023,777.0f/1023,2.0f/3);
 draw(0,0,0,0); // Equal-depth draw must not replace the packed colour.
 glReadPixels(1,1,1,1,GL_RGBA,GL_UNSIGNED_INT_2_10_10_10_REV,&cordial_rgb_packed);CHECK(glGetError()==0 && cordial_rgb_packed==texels[0]);
 glDisable(GL_DEPTH_TEST);
 const char* sample_source="#version 100\nprecision highp float;uniform sampler2D image;void main(){vec4 v=texture2D(image,vec2(.5));bool ok=abs(v.r*1023.0-513.0)<.25 && abs(v.g*1023.0-2.0)<.25 && abs(v.b*1023.0-777.0)<.25 && abs(v.a*3.0-2.0)<.25;gl_FragColor=ok?vec4(0,1,0,1):vec4(1,0,0,1);}";
 GLuint sampler_fs=glCreateShader(GL_FRAGMENT_SHADER);glShaderSource(sampler_fs,1,&sample_source,0);glCompileShader(sampler_fs);glGetShaderiv(sampler_fs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 GLuint sampler_program=glCreateProgram();glAttachShader(sampler_program,vs);glAttachShader(sampler_program,sampler_fs);glBindAttribLocation(sampler_program,0,"position");glLinkProgram(sampler_program);glGetProgramiv(sampler_program,GL_LINK_STATUS,&ok);CHECK(ok);
 glUseProgram(sampler_program);glUniform1i(glGetUniformLocation(sampler_program,"image"),0);
 glBindFramebuffer(GL_FRAMEBUFFER,fb[1]);glActiveTexture(GL_TEXTURE0);
 GLuint uploaded;glGenTextures(1,&uploaded);
 for(int i=0;i<2;++i){
  glBindTexture(GL_TEXTURE_2D,i?uploaded:ten);
  if(i){glTexStorage2D(GL_TEXTURE_2D,1,GL_RGB10_A2,16,16);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,16,16,GL_RGBA,GL_UNSIGNED_INT_2_10_10_10_REV,texels);}
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(0,255,0,255));
 }
 // Match the client's main target size, including native tiled sampling.
 GLuint large,large_fb;glGenTextures(1,&large);glBindTexture(GL_TEXTURE_2D,large);glTexStorage2D(GL_TEXTURE_2D,1,GL_RGB10_A2,1280,720);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
 glGenFramebuffers(1,&large_fb);glBindFramebuffer(GL_FRAMEBUFFER,large_fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,large,0);
 glClearColor(513.0f/1023,2.0f/1023,777.0f/1023,2.0f/3);glClear(GL_COLOR_BUFFER_BIT);
 glBindFramebuffer(GL_FRAMEBUFFER,fb[1]);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(0,255,0,255));
 glDeleteFramebuffers(1,&large_fb);glDeleteTextures(1,&large);
 // 5/5/5/1 unpacking must preserve its one-bit alpha, including odd row padding.
 GLuint packed_tex;glGenTextures(1,&packed_tex);glBindTexture(GL_TEXTURE_2D,packed_tex);glTexStorage2D(GL_TEXTURE_2D,2,GL_RGB5_A1,3,2);
 uint16_t packed_rows[]={0xf800,0x07c1,0x003e,0xdead,0x003f,0xffff,0x0000,0xbeef};
 glPixelStorei(GL_UNPACK_ALIGNMENT,4);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,3,2,GL_RGBA,GL_UNSIGNED_SHORT_5_5_5_1,packed_rows);
 uint16_t mip=0xffff;glTexSubImage2D(GL_TEXTURE_2D,1,0,0,1,1,GL_RGBA,GL_UNSIGNED_SHORT_5_5_5_1,&mip);CHECK(glGetError()==0);
 const char* packed_vertex="#version 300 es\nlayout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 GLuint packed_vs=glCreateShader(GL_VERTEX_SHADER);glShaderSource(packed_vs,1,&packed_vertex,0);glCompileShader(packed_vs);glGetShaderiv(packed_vs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 const char* packed_fs="#version 300 es\nprecision highp float;uniform sampler2D image;out vec4 result;void main(){vec4 a=textureLod(image,vec2(1.0/6.0,.25),0.0);vec4 b=textureLod(image,vec2(1.0/6.0,.75),0.0);vec4 c=textureLod(image,vec2(.5,.25),0.0);vec4 d=textureLod(image,vec2(.5),1.0);bool ok=all(equal(a,vec4(1,0,0,0)))&&all(equal(b,vec4(0,0,1,1)))&&all(equal(c,vec4(0,1,0,1)))&&all(equal(d,vec4(1)));result=ok?vec4(0,1,0,1):vec4(1,0,0,1);}";
 glUseProgram(0);glDeleteProgram(sampler_program);sampler_program=glCreateProgram();glAttachShader(sampler_program,packed_vs);glBindAttribLocation(sampler_program,0,"position");glShaderSource(sampler_fs,1,&packed_fs,0);glCompileShader(sampler_fs);glGetShaderiv(sampler_fs,GL_COMPILE_STATUS,&ok);CHECK(ok);glAttachShader(sampler_program,sampler_fs);glLinkProgram(sampler_program);glGetProgramiv(sampler_program,GL_LINK_STATUS,&ok);if(!ok){glGetProgramInfoLog(sampler_program,sizeof(cordial_rgb_log),0,cordial_rgb_log);return __LINE__;}glUseProgram(sampler_program);glUniform1i(glGetUniformLocation(sampler_program,"image"),0);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
 glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(0,255,0,255));glDeleteTextures(1,&packed_tex);
 glDeleteTextures(1,&uploaded);glUseProgram(0);glDeleteProgram(sampler_program);glDeleteShader(sampler_fs);glDeleteShader(packed_vs);
 glDeleteRenderbuffers(1,&depth);glDeleteFramebuffers(1,&tenfb);glDeleteTextures(1,&ten);
 glUseProgram(0);glDisableVertexAttribArray(0);glDeleteBuffers(1,&vbo);glDeleteProgram(program);glDeleteShader(vs);glDeleteShader(fs);
 glDeleteFramebuffers(1,&copyfb);glDeleteTextures(1,&tex);glDeleteFramebuffers(2,fb);glDeleteRenderbuffers(2,rb);CHECK(glGetError()==0);
 return 0;
}
