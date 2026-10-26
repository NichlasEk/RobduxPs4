#include <GLES2/gl2.h>
#include <stddef.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
unsigned char cordial_compressed_observed[4];
static void block(unsigned char* p,unsigned format,int green){
 unsigned stride=format<=0x83f1?8:16;for(unsigned i=0;i<stride;++i)p[i]=0;
 unsigned off=stride==16?8:0;p[off]=green?0xe0:0;p[off+1]=green?7:0xf8;
 if(format==0x83f2)for(unsigned i=0;i<8;++i)p[i]=green?0x88:0xff;
 if(format==0x83f3)p[0]=green?96:255;
}
static int pixels(unsigned format,unsigned w,unsigned h,int changed){
 unsigned char data[8*8*4];glReadPixels(0,0,8,8,GL_RGBA,GL_UNSIGNED_BYTE,data);
 if(glGetError())return 0;
 for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x){
  unsigned sx=(2*x+1)*w/16,sy=(2*y+1)*h/16;int green=changed && sx>=4 && sy>=4;
  unsigned expected[4]={green?0:255,green?255:0,0,green?(format==0x83f2?136:format==0x83f3?96:255):255};
  for(unsigned c=0;c<4;++c){cordial_compressed_observed[c]=data[(y*8+x)*4+c];int delta=(int)cordial_compressed_observed[c]-(int)expected[c];if(delta < -2 || delta > 2)return 0;}
 }
 return 1;
}
int cordial_compressed_subimage_test(void){
 GLuint input,output,fb;glGenTextures(1,&input);glGenTextures(1,&output);glGenFramebuffers(1,&fb);
 glBindTexture(GL_TEXTURE_2D,output);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,8,8,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
 glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,output,0);
 glBindTexture(GL_TEXTURE_2D,input);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
 const char* v="#version 100\nattribute vec2 position;varying vec2 uv;void main(){uv=(position+1.0)*0.5;gl_Position=vec4(position,0,1);}";
 const char* f="#version 100\nprecision mediump float;varying vec2 uv;uniform sampler2D image;void main(){gl_FragColor=texture2D(image,uv);}";
 GLuint vs=glCreateShader(GL_VERTEX_SHADER),fs=glCreateShader(GL_FRAGMENT_SHADER);GLint ok;
 glShaderSource(vs,1,&v,NULL);glCompileShader(vs);glGetShaderiv(vs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 glShaderSource(fs,1,&f,NULL);glCompileShader(fs);glGetShaderiv(fs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 GLuint program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glBindAttribLocation(program,0,"position");glLinkProgram(program);glGetProgramiv(program,GL_LINK_STATUS,&ok);CHECK(ok);glUseProgram(program);glUniform1i(glGetUniformLocation(program,"image"),0);
 GLfloat vertices[]={-1,-1,3,-1,-1,3};GLuint vbo;glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,0);glEnableVertexAttribArray(0);glViewport(0,0,8,8);
 glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_CULL_FACE);
 for(unsigned format=0x83f0;format<=0x83f3;++format)for(unsigned edge=0;edge<2;++edge){
  unsigned w=edge?6:8,h=edge?5:8,stride=format<=0x83f1?8:16;unsigned char base[64],update[16];
  for(unsigned i=0;i<4;++i)block(base+i*stride,format,0);block(update,format,1);
  glCompressedTexImage2D(GL_TEXTURE_2D,0,format,w,h,0,4*stride,base);CHECK(!glGetError());
  glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixels(format,w,h,0));
  glPixelStorei(GL_UNPACK_ALIGNMENT,8);
  glCompressedTexSubImage2D(GL_TEXTURE_2D,0,4,4,w-4,h-4,format,stride,update);CHECK(!glGetError());
  GLint align=0;glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);CHECK(align==8);
  glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixels(format,w,h,1));
  glCompressedTexSubImage2D(GL_TEXTURE_2D,0,1,0,4,4,format,stride,base);CHECK(glGetError()==GL_INVALID_OPERATION);
  glCompressedTexSubImage2D(GL_TEXTURE_2D,0,0,0,2,4,format,stride,base);CHECK(glGetError()==GL_INVALID_OPERATION);
  glCompressedTexSubImage2D(GL_TEXTURE_2D,0,4,4,w-4,h-4,format,stride-1,base);CHECK(glGetError()==GL_INVALID_VALUE);
  glCompressedTexSubImage2D(GL_TEXTURE_2D,0,4,4,w,h,format,stride,base);CHECK(glGetError()==GL_INVALID_VALUE);
  glCompressedTexSubImage2D(GL_TEXTURE_2D,0,0,0,4,4,format==0x83f0?0x83f1:0x83f0,8,base);CHECK(glGetError()==GL_INVALID_OPERATION);
  glCompressedTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,format,0,NULL);CHECK(!glGetError());
  glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixels(format,w,h,1));
  glPixelStorei(GL_UNPACK_ALIGNMENT,4);
 }
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,8,8,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
 unsigned char block_data[8]={0};glCompressedTexSubImage2D(GL_TEXTURE_2D,0,0,0,4,4,0x83f0,8,block_data);CHECK(glGetError()==GL_INVALID_OPERATION);
 glUseProgram(0);glDisableVertexAttribArray(0);glDeleteBuffers(1,&vbo);glDeleteProgram(program);glDeleteShader(vs);glDeleteShader(fs);glDeleteFramebuffers(1,&fb);glDeleteTextures(1,&input);glDeleteTextures(1,&output);CHECK(!glGetError());return 0;
}
