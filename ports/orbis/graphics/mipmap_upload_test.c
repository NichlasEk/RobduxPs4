#include "ps4gl.h"
#include "gl_bridge.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
extern int ps4glCreateMipSnapshot(PS4GLContext*,const PS4GLTexture*,unsigned,const unsigned char*const*,PS4GLTextureSnapshot*);
#define CHECK(x) do{if(!(x)){fprintf(out,"FAIL mip upload line %d error=%x\n",__LINE__,glGetError());return 1;}}while(0)
int cordial_mipmap_upload_test(FILE* out){
 PS4GLContext* ctx=ps4glCurrentContext();
 GLuint tex[2],fb;glGenTextures(2,tex);glGenFramebuffers(1,&fb);
 glBindTexture(GL_TEXTURE_2D,tex[1]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
 glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex[1],0);
 glBindTexture(GL_TEXTURE_2D,tex[0]);
 unsigned char storage[1364];const unsigned char* levels[5];unsigned offset=0;
 const unsigned char colors[5][4]={{255,0,0,255},{0,255,0,255},{0,0,255,255},{255,255,0,255},{255,0,255,255}};
 for(unsigned mip=0;mip<5;++mip){levels[mip]=storage+offset;unsigned side=16>>mip;
  for(unsigned i=0;i<side*side;++i)for(unsigned c=0;c<4;++c)storage[offset++]=colors[mip][c];}
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,levels[0]);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
 PS4GLTexture* source=ps4glTextureAtUnit(ctx,0);CHECK(source);
 // Isolated upload candidate: the public GL path still has no mip generation.
 unsigned slot=0;while(slot<PS4GL_TEXTURE_CACHE_SLOTS && ctx->texture_cache[slot].sampler)++slot;CHECK(slot<PS4GL_TEXTURE_CACHE_SLOTS);
 PS4GLTextureSnapshot* snapshot=&ctx->texture_cache[slot];
 CHECK(ps4glCreateMipSnapshot(ctx,source,5,levels,snapshot));ctx->texture_cache_bytes+=snapshot->allocation_bytes;
 FILE* flag=fopen("/app0/mipmap-clamp-base","r");
 if(flag){
  fclose(flag);vkDestroySampler(ctx->program_device,snapshot->sampler,NULL);snapshot->sampler=VK_NULL_HANDLE;
  VkSamplerCreateInfo si={.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,.minFilter=VK_FILTER_NEAREST,.magFilter=VK_FILTER_NEAREST,
   .mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST,.maxLod=0,.addressModeU=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
   .addressModeV=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE};
  CHECK(vkCreateSampler(ctx->program_device,&si,NULL,&snapshot->sampler)==VK_SUCCESS);
 }
 const char* vertex="#version 100\nattribute vec2 position;varying vec2 uv;void main(){uv=(position+1.0)*0.5;gl_Position=vec4(position,0,1);}";
 const char* fragment="#version 100\nprecision mediump float;varying vec2 uv;uniform sampler2D image;uniform float scale;void main(){gl_FragColor=texture2D(image,uv*scale);}";
 GLuint vs=glCreateShader(GL_VERTEX_SHADER),fs=glCreateShader(GL_FRAGMENT_SHADER);GLint ok;
 glShaderSource(vs,1,&vertex,NULL);glCompileShader(vs);glGetShaderiv(vs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 glShaderSource(fs,1,&fragment,NULL);glCompileShader(fs);glGetShaderiv(fs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 GLuint program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glBindAttribLocation(program,0,"position");glLinkProgram(program);glGetProgramiv(program,GL_LINK_STATUS,&ok);if(!ok){char message[2048];glGetProgramInfoLog(program,sizeof(message),NULL,message);fprintf(out,"MIP link: %s\n",message);}CHECK(ok);glUseProgram(program);
 GLint scale=glGetUniformLocation(program,"scale");CHECK(scale>=0);glUniform1i(glGetUniformLocation(program,"image"),0);
 GLfloat vertices[]={-1,-1,3,-1,-1,3};GLuint vbo;glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,0);glEnableVertexAttribArray(0);glViewport(0,0,16,16);
 typedef void(*Read)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);
 Read read=(Read)cordial_gl_proc("glReadPixels");CHECK(read);
 for(unsigned mip=0;mip<5;++mip){
  glUniform1f(scale,(float)(1u<<mip));glDrawArrays(GL_TRIANGLES,0,3);
  unsigned char pixel[4];read(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
  fprintf(out,"MIP %u pixel=%u,%u,%u,%u\n",mip,pixel[0],pixel[1],pixel[2],pixel[3]);
  for(unsigned c=0;c<4;++c)CHECK(pixel[c]==colors[mip][c]);CHECK(!glGetError());
 }
 // Install known lower levels as owned native data, then exercise normal upload.
 source->mip_bytes=sizeof(storage)-16u*16u*4u;source->mip_pixels=malloc(source->mip_bytes);CHECK(source->mip_pixels);
 memcpy(source->mip_pixels,storage+16u*16u*4u,source->mip_bytes);ctx->texture_bytes+=source->mip_bytes;
 source->mip_count=5;source->mip_width=16;source->mip_height=16;source->mip_internal_format=source->internal_format;
 source->revision=++ctx->next_texture_revision;
 FILE* nearest_flag=fopen("/app0/mipmap-nearest-level","r");int force_nearest=nearest_flag!=NULL;if(nearest_flag)fclose(nearest_flag);
 const GLenum filters[]={GL_NEAREST_MIPMAP_LINEAR,GL_LINEAR_MIPMAP_LINEAR,GL_NEAREST_MIPMAP_NEAREST,GL_LINEAR_MIPMAP_NEAREST};
 for(unsigned f=0;f<4;++f){
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,force_nearest && f<2?GL_NEAREST_MIPMAP_NEAREST:filters[f]);
  for(unsigned level=0;level<2;++level){
   glUniform1f(scale,level?3.0f:1.5f);glDrawArrays(GL_TRIANGLES,0,3);
   unsigned char pixel[4];read(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
   const unsigned char blend[2][4]={{106,149,0,255},{0,106,149,255}};
   const unsigned char* expected=f<2?blend[level]:colors[level+1];
   fprintf(out,"FILTER %x level=%u pixel=%u,%u,%u,%u\n",filters[f],level,pixel[0],pixel[1],pixel[2],pixel[3]);
   for(unsigned c=0;c<4;++c){int diff=(int)pixel[c]-expected[c];CHECK(diff>=-4 && diff<=4);}CHECK(!glGetError());
  }
 }
 glUseProgram(0);glDisableVertexAttribArray(0);glDeleteBuffers(1,&vbo);glDeleteProgram(program);glDeleteShader(vs);glDeleteShader(fs);
 glDeleteFramebuffers(1,&fb);glDeleteTextures(2,tex);CHECK(!glGetError());
 fprintf(out,"PASS native five-level tiled mip sampling; generation not exported\n");return 0;
}
