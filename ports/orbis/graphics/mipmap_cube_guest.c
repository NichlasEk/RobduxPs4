#include <GLES3/gl3.h>
#include <stddef.h>
#include <stdint.h>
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

/* Independent ES300 fixture: each face and mip has a distinct known color. */
static int cube_storage_format(int packed){
 GLuint texture,output,fb,vbo;glGenTextures(1,&texture);glGenTextures(1,&output);glGenFramebuffers(1,&fb);
 glBindTexture(GL_TEXTURE_2D,output);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
 glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,output,0);
 glBindTexture(GL_TEXTURE_CUBE_MAP,texture);
 glTexStorage2D(GL_TEXTURE_CUBE_MAP,3,packed?GL_RGB10_A2:GL_RGBA8,4,4);CHECK(!glGetError());
 GLint levels=0;glGetTexParameteriv(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_IMMUTABLE_LEVELS,&levels);CHECK(levels==3);
 unsigned char data[4*4*4];uint32_t words[16];const unsigned intensity[3]={32,96,224};
 for(unsigned level=0;level<3;++level)for(unsigned face=0;face<6;++face){
  unsigned width=4>>level;
  for(unsigned i=0;i<width*width;++i){for(unsigned c=0;c<3;++c)data[i*4+c]=colors[face][c]?intensity[level]:0;data[i*4+3]=255;}
  for(unsigned i=0;i<width*width;++i)words[i]=((uint32_t)data[i*4]*1023/255)|(((uint32_t)data[i*4+1]*1023/255)<<10)|(((uint32_t)data[i*4+2]*1023/255)<<20)|(3u<<30);
  glTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X+face,level,0,0,width,width,GL_RGBA,packed?GL_UNSIGNED_INT_2_10_10_10_REV:GL_UNSIGNED_BYTE,packed?(void*)words:(void*)data);CHECK(!glGetError());
 }
 glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X,0,GL_RGBA,4,4,0,GL_RGBA,GL_UNSIGNED_BYTE,data);CHECK(glGetError()==GL_INVALID_OPERATION);
 glTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X,3,0,0,1,1,GL_RGBA,packed?GL_UNSIGNED_INT_2_10_10_10_REV:GL_UNSIGNED_BYTE,packed?(void*)words:(void*)data);CHECK(glGetError()==GL_INVALID_VALUE);
 glTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X,1,2,0,1,1,GL_RGBA,packed?GL_UNSIGNED_INT_2_10_10_10_REV:GL_UNSIGNED_BYTE,packed?(void*)words:(void*)data);CHECK(glGetError()==GL_INVALID_VALUE);
 glTexParameteri(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);glTexParameteri(GL_TEXTURE_CUBE_MAP,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
 const char* vertex="#version 300 es\nlayout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* fragment="#version 300 es\nprecision highp float;uniform samplerCube image;uniform vec3 direction;uniform float lod;uniform float gain;out vec4 result;void main(){result=textureLod(image,direction,lod)*gain;}";
 GLuint vs=glCreateShader(GL_VERTEX_SHADER),fs=glCreateShader(GL_FRAGMENT_SHADER);GLint ok=0;
 glShaderSource(vs,1,&vertex,NULL);glCompileShader(vs);glGetShaderiv(vs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 glShaderSource(fs,1,&fragment,NULL);glCompileShader(fs);glGetShaderiv(fs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 GLuint program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glLinkProgram(program);glGetProgramiv(program,GL_LINK_STATUS,&ok);CHECK(ok);glUseProgram(program);glUniform1f(glGetUniformLocation(program,"gain"),1);
 GLint direction=glGetUniformLocation(program,"direction"),lod=glGetUniformLocation(program,"lod");CHECK(direction>=0&&lod>=0);glUniform1i(glGetUniformLocation(program,"image"),0);
 const GLfloat vertices[]={-1,-1,3,-1,-1,3};glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,0);glEnableVertexAttribArray(0);glViewport(0,0,16,16);
 const GLfloat directions[6][3]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
 const GLfloat lods[6]={-2,0,1,2,1.5,8};const unsigned expected[6]={32,32,96,224,160,224};
 for(unsigned face=0;face<6;++face)for(unsigned test=0;test<6;++test){
  glUniform3fv(direction,1,directions[face]);glUniform1f(lod,lods[test]);glDrawArrays(GL_TRIANGLES,0,3);
  glReadPixels(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_cube_observed);CHECK(!glGetError());
  for(unsigned c=0;c<3;++c){int delta=(int)cordial_cube_observed[c]-(colors[face][c]?(int)expected[test]:0);CHECK(delta>=-2&&delta<=2);}CHECK(cordial_cube_observed[3]==255);
 }
 glUniform3f(direction,1,.25,.25);glUniform1f(lod,0);glDrawArrays(GL_TRIANGLES,0,3);
 const unsigned char white[4]={255,255,255,255};const uint32_t packed_white=0xffffffff;glTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X,0,1,1,1,1,GL_RGBA,packed?GL_UNSIGNED_INT_2_10_10_10_REV:GL_UNSIGNED_BYTE,packed?(const void*)&packed_white:(const void*)white);CHECK(!glGetError());
 glReadPixels(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_cube_observed);CHECK(!glGetError()&&cordial_cube_observed[0]==32&&cordial_cube_observed[1]==0);
 glDrawArrays(GL_TRIANGLES,0,3);glReadPixels(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_cube_observed);CHECK(!glGetError());
 for(unsigned c=0;c<4;++c)CHECK(cordial_cube_observed[c]==255);
 glUniform1f(lod,1);glDrawArrays(GL_TRIANGLES,0,3);glReadPixels(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_cube_observed);CHECK(!glGetError()&&cordial_cube_observed[0]==96&&cordial_cube_observed[1]==0);
 // Render to each cube face and mip, then sample it after switching targets.
 GLuint cube_fb;glGenFramebuffers(1,&cube_fb);
 for(unsigned level=0;level<3;++level)for(unsigned face=0;face<6;++face){
  glBindFramebuffer(GL_FRAMEBUFFER,cube_fb);
  glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_CUBE_MAP_POSITIVE_X+face,texture,level);CHECK(!glGetError());
  CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
  GLint attached=0;glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL,&attached);CHECK(attached==(GLint)level);
  glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE,&attached);CHECK(attached==(GLint)(GL_TEXTURE_CUBE_MAP_POSITIVE_X+face));
  float r=colors[face][0]?0.25f:0,g=colors[face][1]?0.5f:0,b=colors[face][2]?0.75f:0;
  glClearColor(r,g,b,1);glClear(GL_COLOR_BUFFER_BIT);CHECK(!glGetError());
  glBindFramebuffer(GL_FRAMEBUFFER,fb);CHECK(!glGetError());
  glUniform3fv(direction,1,directions[face]);glUniform1f(lod,(float)level);glDrawArrays(GL_TRIANGLES,0,3);
  glReadPixels(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_cube_observed);CHECK(!glGetError());
  int want[4]={colors[face][0]?64:0,colors[face][1]?128:0,colors[face][2]?191:0,255};
  for(unsigned c=0;c<4;++c){int delta=(int)cordial_cube_observed[c]-want[c];CHECK(delta>=-1&&delta<=1);}
 }
 glDeleteFramebuffers(1,&cube_fb);CHECK(!glGetError());
 if(packed){
  // Two adjacent 10-bit values average to one; 8-bit conversion would lose it.
  for(unsigned i=0;i<16;++i)words[i]=(3u<<30)|((i&1)?2u:0u);
  for(unsigned face=0;face<6;++face)glTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X+face,0,0,0,4,4,GL_RGBA,GL_UNSIGNED_INT_2_10_10_10_REV,words);
  glGenerateMipmap(GL_TEXTURE_CUBE_MAP);CHECK(!glGetError());
  glUniform1f(glGetUniformLocation(program,"gain"),1023);glUniform1f(lod,1);
  for(unsigned face=0;face<6;++face){glUniform3fv(direction,1,directions[face]);glDrawArrays(GL_TRIANGLES,0,3);glReadPixels(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_cube_observed);CHECK(!glGetError());CHECK(cordial_cube_observed[0]>=254&&cordial_cube_observed[1]==0&&cordial_cube_observed[2]==0&&cordial_cube_observed[3]==255);}
 }
 glUseProgram(0);glDisableVertexAttribArray(0);glDeleteBuffers(1,&vbo);glDeleteProgram(program);glDeleteShader(vs);glDeleteShader(fs);
 glDeleteFramebuffers(1,&fb);glDeleteTextures(1,&texture);glDeleteTextures(1,&output);CHECK(!glGetError());return 0;
}

int cordial_cube_storage_test(void){int result=cube_storage_format(0);return result?result:cube_storage_format(1);}

int cordial_volume_test(void){
 GLuint texture,output,fb,vbo;glGenTextures(1,&texture);glGenTextures(1,&output);glGenFramebuffers(1,&fb);
 glBindTexture(GL_TEXTURE_2D,output);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
 glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,output,0);
 glBindTexture(GL_TEXTURE_3D,texture);glTexStorage3D(GL_TEXTURE_3D,3,GL_RGBA8,4,3,2);CHECK(!glGetError());
 unsigned char data[4*3*2*4];
 for(unsigned z=0;z<2;++z)for(unsigned y=0;y<3;++y)for(unsigned x=0;x<4;++x){unsigned i=((z*3+y)*4+x)*4;data[i]=x*60;data[i+1]=y*80;data[i+2]=z*200;data[i+3]=255;}
 glTexSubImage3D(GL_TEXTURE_3D,0,0,0,0,4,3,2,GL_RGBA,GL_UNSIGNED_BYTE,data);CHECK(!glGetError());
 const unsigned char mip[8]={42,84,126,255,42,84,126,255};
 glTexSubImage3D(GL_TEXTURE_3D,1,0,0,0,2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,mip);
 glTexSubImage3D(GL_TEXTURE_3D,2,0,0,0,1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,mip);CHECK(!glGetError());
 glTexSubImage3D(GL_TEXTURE_3D,0,0,0,2,1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,mip);CHECK(glGetError()==GL_INVALID_VALUE);
 glTexStorage3D(GL_TEXTURE_3D,1,GL_RGBA8,1,1,1);CHECK(glGetError()==GL_INVALID_OPERATION);
 glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_NEAREST);glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
 glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_WRAP_R,GL_CLAMP_TO_EDGE);
 const char* vertex="#version 300 es\nlayout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* fragment="#version 300 es\nprecision highp float;uniform highp sampler3D image;uniform vec3 coordinate;uniform float lod;out vec4 result;void main(){result=textureLod(image,coordinate,lod);}";
 GLuint vs=glCreateShader(GL_VERTEX_SHADER),fs=glCreateShader(GL_FRAGMENT_SHADER);GLint ok;
 glShaderSource(vs,1,&vertex,NULL);glCompileShader(vs);glGetShaderiv(vs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 glShaderSource(fs,1,&fragment,NULL);glCompileShader(fs);glGetShaderiv(fs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 GLuint program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glLinkProgram(program);glGetProgramiv(program,GL_LINK_STATUS,&ok);CHECK(ok);glUseProgram(program);
 GLint coord=glGetUniformLocation(program,"coordinate"),lod=glGetUniformLocation(program,"lod");CHECK(coord>=0&&lod>=0);glUniform1i(glGetUniformLocation(program,"image"),0);
 const GLfloat vertices[]={-1,-1,3,-1,-1,3};glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,0);glEnableVertexAttribArray(0);glViewport(0,0,16,16);
 for(unsigned z=0;z<2;++z)for(unsigned y=0;y<3;++y)for(unsigned x=0;x<4;++x){
  glUniform3f(coord,(x+.5f)/4,(y+.5f)/3,(z+.5f)/2);glUniform1f(lod,0);glDrawArrays(GL_TRIANGLES,0,3);
  glReadPixels(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_cube_observed);CHECK(!glGetError());
  CHECK(cordial_cube_observed[0]==x*60&&cordial_cube_observed[1]==y*80&&cordial_cube_observed[2]==z*200&&cordial_cube_observed[3]==255);
 }
 for(unsigned level=1;level<3;++level){glUniform1f(lod,(float)level);glDrawArrays(GL_TRIANGLES,0,3);glReadPixels(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_cube_observed);CHECK(!glGetError());for(unsigned c=0;c<4;++c)CHECK(cordial_cube_observed[c]==mip[c]);}
 glUniform1f(lod,0);glUniform3f(coord,.875f,2.5f/3,.75f);glDrawArrays(GL_TRIANGLES,0,3);
 const unsigned char update[4]={13,27,39,255};glTexSubImage3D(GL_TEXTURE_3D,0,3,2,1,1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,update);CHECK(!glGetError());
 glReadPixels(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_cube_observed);CHECK(!glGetError()&&cordial_cube_observed[0]==180&&cordial_cube_observed[2]==200);
 glDrawArrays(GL_TRIANGLES,0,3);glReadPixels(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_cube_observed);CHECK(!glGetError());for(unsigned c=0;c<4;++c)CHECK(cordial_cube_observed[c]==update[c]);
 glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glUniform3f(coord,.125f,1.0f/6,.5f);glDrawArrays(GL_TRIANGLES,0,3);glReadPixels(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_cube_observed);CHECK(!glGetError()&&cordial_cube_observed[2]>=99&&cordial_cube_observed[2]<=101);
 glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_WRAP_R,GL_REPEAT);glUniform3f(coord,.125f,1.0f/6,1.25f);glDrawArrays(GL_TRIANGLES,0,3);glReadPixels(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_cube_observed);CHECK(!glGetError()&&cordial_cube_observed[2]==0);
 // Padded source rows and independent depth slices for normalized byte formats.
 const GLenum internals[3]={GL_R8,GL_RG8,GL_RGB8},formats[3]={GL_RED,GL_RG,GL_RGB};
 for(unsigned trial=0;trial<3;++trial){
  glDeleteTextures(1,&texture);glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_3D,texture);
  glTexStorage3D(GL_TEXTURE_3D,1,internals[trial],3,2,2);CHECK(!glGetError());
  unsigned char padded[48];for(unsigned i=0;i<sizeof(padded);++i)padded[i]=227;
  unsigned channels=trial+1,stride=(3*channels+3)&~3u;
  for(unsigned z=0;z<2;++z)for(unsigned y=0;y<2;++y)for(unsigned x=0;x<3;++x){unsigned i=(z*2+y)*stride+x*channels;padded[i]=17+z;if(channels>1)padded[i+1]=33;if(channels>2)padded[i+2]=65;}
  glTexSubImage3D(GL_TEXTURE_3D,0,0,0,0,3,2,2,formats[trial],GL_UNSIGNED_BYTE,padded);CHECK(!glGetError());
  glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  glUniform1f(lod,0);glUniform3f(coord,.5f,.5f,.75f);glDrawArrays(GL_TRIANGLES,0,3);glReadPixels(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_cube_observed);CHECK(!glGetError());
  CHECK(cordial_cube_observed[0]==18&&cordial_cube_observed[1]==(channels>1?33:0)&&cordial_cube_observed[2]==(channels>2?65:0)&&cordial_cube_observed[3]==255);
 }
 glUseProgram(0);glDisableVertexAttribArray(0);glDeleteBuffers(1,&vbo);glDeleteProgram(program);glDeleteShader(vs);glDeleteShader(fs);glDeleteFramebuffers(1,&fb);glDeleteTextures(1,&texture);glDeleteTextures(1,&output);CHECK(!glGetError());return 0;
}
