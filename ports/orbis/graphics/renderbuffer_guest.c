#include <GLES2/gl2.h>
#include <stdint.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
static int pixel(int red,int green,int blue){
 struct {uint32_t before;unsigned char rgba[4];uint32_t after;} p={0x12345678,{0},0xfedcba98};
 glReadPixels(1,1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p.rgba);
 return glGetError()==GL_NO_ERROR && p.before==0x12345678 && p.after==0xfedcba98 && p.rgba[0]==red && p.rgba[1]==green && p.rgba[2]==blue && p.rgba[3]==255;
}
int cordial_renderbuffer_test(void){
 GLuint rb=0,fb[2]={0};GLint value=-1;
 glGenRenderbuffers(1,&rb);CHECK(rb && !glIsRenderbuffer(rb));
 glBindRenderbuffer(GL_RENDERBUFFER,rb);CHECK(glIsRenderbuffer(rb));
 glGetIntegerv(GL_RENDERBUFFER_BINDING,&value);CHECK(value==(GLint)rb);
 glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_WIDTH,&value);CHECK(value==0);
 glRenderbufferStorage(GL_RENDERBUFFER,GL_RGBA4,16,16);CHECK(glGetError()==0);
 glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_INTERNAL_FORMAT,&value);CHECK(value==GL_RGBA4);
 glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_RED_SIZE,&value);CHECK(value==8);
 glGenFramebuffers(2,fb);glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,rb);
 CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 glViewport(0,0,16,16);glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);CHECK(pixel(255,0,0));
 glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);CHECK(pixel(0,0,255));
 // Allocation validation is transactional; previous storage and GPU pixels survive.
 glRenderbufferStorage(GL_RENDERBUFFER,GL_RGBA4,-1,16);CHECK(glGetError()==GL_INVALID_VALUE && pixel(0,0,255));
 glRenderbufferStorage(GL_RENDERBUFFER,GL_RGBA4,8,8);CHECK(glGetError()==0);
 glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_WIDTH,&value);CHECK(value==8);
 glViewport(0,0,8,8);glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);CHECK(pixel(0,255,0));
 // Draw through the Vulkan pipeline into the renderbuffer, not only clears.
 const char* vertex="#version 100\nattribute vec2 position;void main(){gl_Position=vec4(position,0.0,1.0);}";
 const char* fragment="#version 100\nprecision mediump float;void main(){gl_FragColor=vec4(1.0,1.0,0.0,1.0);}";
 GLuint vs=glCreateShader(GL_VERTEX_SHADER),fs=glCreateShader(GL_FRAGMENT_SHADER);GLint ok=0;
 glShaderSource(vs,1,&vertex,0);glCompileShader(vs);glGetShaderiv(vs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 glShaderSource(fs,1,&fragment,0);glCompileShader(fs);glGetShaderiv(fs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 GLuint program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glBindAttribLocation(program,0,"position");
 glLinkProgram(program);glGetProgramiv(program,GL_LINK_STATUS,&ok);CHECK(ok);glUseProgram(program);
 const GLfloat vertices[]={-1,-1,3,-1,-1,3};GLuint vbo;glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,0);glEnableVertexAttribArray(0);
 glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(255,255,0));
 glDisableVertexAttribArray(0);glDeleteBuffers(1,&vbo);glUseProgram(0);glDeleteProgram(program);glDeleteShader(vs);glDeleteShader(fs);
 // Retained attachment identity must not follow a recycled numeric name.
 glBindFramebuffer(GL_FRAMEBUFFER,fb[1]);glDeleteRenderbuffers(1,&rb);CHECK(!glIsRenderbuffer(rb));
 glGetIntegerv(GL_RENDERBUFFER_BINDING,&value);CHECK(value==0);
 glBindRenderbuffer(GL_RENDERBUFFER,rb);glRenderbufferStorage(GL_RENDERBUFFER,GL_RGB5_A1,4,4);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,rb);
 glViewport(0,0,4,4);glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);CHECK(pixel(255,0,0));
 glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);CHECK(pixel(255,255,0));
 glBindFramebuffer(GL_FRAMEBUFFER,fb[1]);glDeleteRenderbuffers(1,&rb);
 CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT);
 glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);CHECK(pixel(255,255,0));
 glDeleteFramebuffers(2,fb);CHECK(glGetError()==0);
 // Texture namespace is independent, including deletion and attachment replacement.
 GLuint tex=77;glBindTexture(GL_TEXTURE_2D,tex);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,4,4,0,GL_RGBA,GL_UNSIGNED_BYTE,0);
 rb=77;glBindRenderbuffer(GL_RENDERBUFFER,rb);glRenderbufferStorage(GL_RENDERBUFFER,GL_RGBA4,4,4);
 glGenFramebuffers(1,fb);glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,rb);
 glDeleteTextures(1,&tex);CHECK(glIsRenderbuffer(rb) && glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);CHECK(pixel(0,0,255));
 glRenderbufferStorage(GL_RENDERBUFFER,GL_RGBA4,0,0);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT);
 tex=78;glBindTexture(GL_TEXTURE_2D,tex);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,4,4,0,GL_RGBA,GL_UNSIGNED_BYTE,0);
 glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);
 glDeleteRenderbuffers(1,&rb);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 glClearColor(1,0,1,1);glClear(GL_COLOR_BUFFER_BIT);CHECK(pixel(255,0,255));
 glDeleteTextures(1,&tex);glDeleteFramebuffers(1,fb);CHECK(glGetError()==0);
 GLuint names[32],extra=0xabcdef;glGenRenderbuffers(32,names);CHECK(glGetError()==0);
 glGenRenderbuffers(1,&extra);CHECK(glGetError()==GL_OUT_OF_MEMORY && extra==0xabcdef);
 glDeleteRenderbuffers(32,names);CHECK(glGetError()==0);
 return 0;
}
