#include <GLES2/gl2.h>
#include <stddef.h>
#define CHECK(x) do{if(!(x)){unsigned e=glGetError();if(e)cordial_cube_error=e;return __LINE__;}}while(0)
unsigned char cordial_cube_observed[4];unsigned cordial_cube_error,cordial_cube_face;
static const unsigned char colors[6][3]={{255,0,0},{0,255,0},{0,0,255},{255,255,0},{0,255,255},{255,0,255}};
static unsigned side=16;
static void face_image(unsigned face,int checker,int white){
 static unsigned char data[256*256*4];
 for(unsigned y=0;y<side;++y)for(unsigned x=0;x<side;++x){unsigned i=(y*side+x)*4;
  for(unsigned c=0;c<3;++c)data[i+c]=checker && ((x+y)&1)?0:white?255:colors[face][c];data[i+3]=255;}
 glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X+face,0,GL_RGBA,side,side,0,GL_RGBA,GL_UNSIGNED_BYTE,data);
}
static int pixel(unsigned face,int reduced,int white){
 cordial_cube_face=face;
 glReadPixels(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_cube_observed);cordial_cube_error=glGetError();
 for(unsigned c=0;c<3;++c){int expected=white?255:colors[face][c]?(reduced?128:255):0;int d=(int)cordial_cube_observed[c]-expected;if(d < -2 || d > 2)return 0;}
 return !cordial_cube_error && cordial_cube_observed[3]==255;
}
int cordial_mipmap_cube_test(void){
 side=16;GLint limit=0;glGetIntegerv(GL_MAX_CUBE_MAP_TEXTURE_SIZE,&limit);CHECK(limit==256);
 GLuint texture,output,fb;glGenTextures(1,&texture);glGenTextures(1,&output);glGenFramebuffers(1,&fb);
 glBindTexture(GL_TEXTURE_2D,output);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
 glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,output,0);
 glBindTexture(GL_TEXTURE_CUBE_MAP,texture);
 for(unsigned face=0;face<5;++face)face_image(face,1,0);
 glGenerateMipmap(GL_TEXTURE_CUBE_MAP);CHECK(glGetError()==GL_INVALID_OPERATION);
 face_image(5,1,0);glGenerateMipmap(GL_TEXTURE_CUBE_MAP);CHECK(!glGetError());
 glTexParameteri(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_NEAREST);glTexParameteri(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
 glTexParameteri(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
 const char* vertex="#version 100\nattribute vec2 position;varying vec2 uv;void main(){uv=(position+1.0)*0.5;gl_Position=vec4(position,0,1);}";
 const char* fragment="#version 100\nprecision mediump float;varying vec2 uv;uniform samplerCube image;uniform float scale;uniform int face;uniform vec2 edge;void main(){vec2 q=(uv-vec2(0.46875))*scale+edge;vec3 d;if(face==0)d=vec3(1,-q.y,-q.x);else if(face==1)d=vec3(-1,-q.y,q.x);else if(face==2)d=vec3(q.x,1,q.y);else if(face==3)d=vec3(q.x,-1,-q.y);else if(face==4)d=vec3(q.x,-q.y,1);else d=vec3(-q.x,-q.y,-1);gl_FragColor=textureCube(image,d);}";
 GLuint vs=glCreateShader(GL_VERTEX_SHADER),fs=glCreateShader(GL_FRAGMENT_SHADER);GLint ok;
 glShaderSource(vs,1,&vertex,NULL);glCompileShader(vs);glGetShaderiv(vs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 glShaderSource(fs,1,&fragment,NULL);glCompileShader(fs);glGetShaderiv(fs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 GLuint program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glBindAttribLocation(program,0,"position");glLinkProgram(program);glGetProgramiv(program,GL_LINK_STATUS,&ok);CHECK(ok);glUseProgram(program);
 GLint scale=glGetUniformLocation(program,"scale"),which=glGetUniformLocation(program,"face"),edge=glGetUniformLocation(program,"edge");CHECK(scale>=0 && which>=0 && edge>=0);glUniform1i(glGetUniformLocation(program,"image"),0);
 GLfloat vertices[]={-1,-1,3,-1,-1,3};GLuint vbo;glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,0);glEnableVertexAttribArray(0);glViewport(0,0,16,16);
 for(unsigned face=0;face<6;++face){glUniform1i(which,face);glUniform1f(scale,4);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(face,1,0));}
 // Replacing one face keeps the other faces and previously generated levels.
 face_image(0,0,1);glUniform1i(which,0);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(0,1,0));
 glGenerateMipmap(GL_TEXTURE_CUBE_MAP);CHECK(!glGetError());
 for(unsigned face=0;face<6;++face){glUniform1i(which,face);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(face,face!=0,face==0));}
 for(unsigned face=0;face<6;++face)face_image(face,0,0);glGenerateMipmap(GL_TEXTURE_CUBE_MAP);CHECK(!glGetError());
 glTexParameteri(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);glTexParameteri(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
 for(unsigned face=0;face<6;++face)for(unsigned corner=0;corner<4;++corner){
  glUniform1i(which,face);glUniform1f(scale,32);glUniform2f(edge,(corner&1)?.99f:-.99f,(corner&2)?.99f:-.99f);
  glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(face,0,0));
 }
 // The same padded addressing must work for ordinary base-level filtering.
 glTexParameteri(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
 for(unsigned face=0;face<6;++face){glUniform1i(which,face);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(face,0,0));}
 glTexParameteri(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_NEAREST);
 glTexParameteri(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_MAG_FILTER,GL_NEAREST);glUniform2f(edge,0,0);glUniform1f(scale,4);
 for(unsigned size_case=0;size_case<2;++size_case){
  glDeleteTextures(1,&texture);glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_CUBE_MAP,texture);
  glTexParameteri(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_NEAREST);
  glTexParameteri(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  glTexParameteri(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
  side=size_case?256:1;
  for(unsigned face=0;face<6;++face)face_image(face,1,0);
  glGenerateMipmap(GL_TEXTURE_CUBE_MAP);CHECK(!glGetError());
  for(unsigned face=0;face<6;++face){glUniform1i(which,face);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(face,size_case,0));}
 }
 glUseProgram(0);glDisableVertexAttribArray(0);glDeleteBuffers(1,&vbo);glDeleteProgram(program);glDeleteShader(vs);glDeleteShader(fs);
 glDeleteFramebuffers(1,&fb);glDeleteTextures(1,&texture);glDeleteTextures(1,&output);CHECK(!glGetError());return 0;
}
