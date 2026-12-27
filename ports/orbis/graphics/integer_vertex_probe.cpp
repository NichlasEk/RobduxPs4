#include "gl_bridge.h"
extern "C" {
#include "ps4gl.h"
#include "ps4gl-display.h"
#include "ps4gl-buffer-memory.h"
#include "ps4gl-snapshot-pool.h"
#include "ps4gl-glsl.h"
#include "ps4gl-thin-upload.h"
#include "ps4gl-texture-lookup.h"
}
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>
#include <vector>
#include <algorithm>
#include <time.h>
#include <initializer_list>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
// This standalone fixture links libc directly. Only client_probe wraps
// allocations with native_heap_guard and has serialization to toggle.
extern "C" void cordial_allocator_serialization(int) {}
// The fixture has no client resource timeline or Android errno provider.
extern "C" void cordial_resource_event(unsigned,uint64_t,uint64_t,int,const void*,size_t) {}
extern "C" int* cordial_guest_errno() {return nullptr;}
#define CHECK(x) do{if(!(x)){std::fprintf(out,"FAIL integer vertex line=%d error=%x\n",__LINE__,glGetError());return 1;}}while(0)
static GLuint compile_program(FILE* out,const char* vertex,const char* fragment){
 GLuint shaders[2]={glCreateShader(GL_VERTEX_SHADER),glCreateShader(GL_FRAGMENT_SHADER)};
 const char* sources[]={vertex,fragment};char log[4096];
 for(int i=0;i<2;++i){
  glShaderSource(shaders[i],1,&sources[i],nullptr);glCompileShader(shaders[i]);GLint compiled=0;glGetShaderiv(shaders[i],GL_COMPILE_STATUS,&compiled);
  if(!compiled){glGetShaderInfoLog(shaders[i],sizeof(log),nullptr,log);std::fprintf(out,"FAIL ES300 compile stage=%d: %s\n",i,log);return 0;}
 }
 GLuint program=glCreateProgram();glAttachShader(program,shaders[0]);glAttachShader(program,shaders[1]);
 // Shader locations must win over these intentionally different API bindings.
 glBindAttribLocation(program,2,"position");glBindAttribLocation(program,4,"value");glLinkProgram(program);
 GLint linked=0;glGetProgramiv(program,GL_LINK_STATUS,&linked);
 if(!linked){glGetProgramInfoLog(program,sizeof(log),nullptr,log);std::fprintf(out,"FAIL ES300 link: %s\n",log);return 0;}
 // Exercise the client-facing dispatch, not only the backend entrypoints.
 auto query=reinterpret_cast<void(*)(GLuint,GLenum,GLint*)>(cordial_gl_proc("glGetProgramiv"));
 auto active=reinterpret_cast<void(*)(GLuint,GLuint,GLsizei,GLsizei*,GLint*,GLenum*,GLchar*)>(cordial_gl_proc("glGetActiveUniform"));
 GLint count=0,public_count=0;glGetProgramiv(program,GL_ACTIVE_UNIFORMS,&count);query(program,GL_ACTIVE_UNIFORMS,&public_count);
 if(count!=public_count){std::fprintf(out,"FAIL dispatched uniform count\n");return 0;}
 for(GLint i=0;i<count;++i){
  char a[128]={},b[128]={};GLsizei al=0,bl=0;GLint as=0,bs=0;GLenum at=0,bt=0;
  glGetActiveUniform(program,i,sizeof(a),&al,&as,&at,a);active(program,i,sizeof(b),&bl,&bs,&bt,b);
  if(al!=bl||as!=bs||at!=bt||std::strcmp(a,b)){std::fprintf(out,"FAIL dispatched uniform index=%d type=%x expected=%x\n",i,bt,at);return 0;}
 }
 glDeleteShader(shaders[0]);glDeleteShader(shaders[1]);return program;
}
// Keep more than the old 32-target limit alive, then read them in reverse.
static int target_inventory_test(FILE* out){
 GLint previous=0;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&previous);
 GLuint textures[40],fbos[40];glGenTextures(40,textures);glGenFramebuffers(40,fbos);
 glActiveTexture(GL_TEXTURE0);glDisable(GL_SCISSOR_TEST);glColorMask(1,1,1,1);
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 for(unsigned i=0;i<40;++i){
  glBindTexture(GL_TEXTURE_2D,textures[i]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,4,4,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
  glBindFramebuffer(GL_FRAMEBUFFER,fbos[i]);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,textures[i],0);
  CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
  glClearColor(float(i)/255.0f,0,1,1);glClear(GL_COLOR_BUFFER_BIT);CHECK(glGetError()==GL_NO_ERROR);
 }
 auto* ctx=ps4glCurrentContext();unsigned pins=0;
 for(auto word:ctx->recording.target_pins)pins+=(unsigned)__builtin_popcount(word);
 CHECK(pins>=40);
 for(int i=39;i>=0;--i){
  glBindFramebuffer(GL_FRAMEBUFFER,fbos[i]);unsigned char pixel[4]={};read(0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
  std::fprintf(out,"TARGET index=%d rgba=%u,%u,%u,%u\n",i,pixel[0],pixel[1],pixel[2],pixel[3]);
  CHECK(glGetError()==GL_NO_ERROR&&pixel[0]==i&&pixel[1]==0&&pixel[2]==255&&pixel[3]==255);
 }
 glBindFramebuffer(GL_FRAMEBUFFER,previous);glDeleteFramebuffers(40,fbos);glDeleteTextures(40,textures);CHECK(glGetError()==GL_NO_ERROR);
 CHECK(!cordial_gl_present());
 for(auto refs:ctx->target_refs)CHECK(!refs);
 std::fprintf(out,"PASS forty live render targets retain independent pixels\n");return 0;
}
static int target_recording_test(FILE* out){
 GLuint tex,fbo,depth;glGenTextures(1,&tex);glGenFramebuffers(1,&fbo);glGenRenderbuffers(1,&depth);
 glBindTexture(GL_TEXTURE_2D,tex);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,4,4,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glBindRenderbuffer(GL_RENDERBUFFER,depth);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH24_STENCIL8,4,4);
 glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,depth);
 CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);
 auto* ctx=ps4glCurrentContext();auto count=[](const PS4GLRecordingResources* r){unsigned n=0;
  for(auto w:r->target_pins)n+=__builtin_popcount(w);for(auto w:r->depth_pins)n+=__builtin_popcount(w);
  for(auto w:r->attachment_pins)n+=__builtin_popcount(w);return n;};
 unsigned pins=count(&ctx->recording);CHECK(pins>=3);
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 unsigned char pixel[4]={};read(0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
 CHECK(glGetError()==GL_NO_ERROR&&pixel[0]==0&&pixel[1]==255&&pixel[2]==0&&pixel[3]==255);
 CHECK(!count(&ctx->recording)&&count(cordial_gl_frame_resources())==pins);
 CHECK(!cordial_gl_present());CHECK(!count(&ctx->recording));
 for(auto refs:ctx->target_refs)CHECK(!refs);for(auto refs:ctx->depth_refs)CHECK(!refs);for(auto refs:ctx->attachment_refs)CHECK(!refs);
 glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&tex);glDeleteRenderbuffers(1,&depth);
 CHECK(glGetError()==GL_NO_ERROR);std::fprintf(out,"PASS target/depth/attachment pins transfer on submit and release after presentation\n");return 0;
}
static GLuint overlap_program,overlap_buffer,overlap_texture;
static GLint overlap_color;
static void overlap_draw(unsigned width,unsigned height,unsigned index){
 const float positions[]={-1,-1,3,-1,-1,3};
 glViewport(0,0,width,height);glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_CULL_FACE);glDisable(GL_BLEND);
 glUseProgram(overlap_program);glUniform4f(overlap_color,index?0:1,0,index?1:0,1);
 const unsigned char white[]={255,255,255,255};glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,overlap_texture);
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,white);
 glBindBuffer(GL_ARRAY_BUFFER,overlap_buffer);glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_DYNAMIC_DRAW);
 glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);glDrawArrays(GL_TRIANGLES,0,3);
}
static int overlap_recording_test(FILE* out,bool scheduled=false){
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;uniform vec4 color;uniform sampler2D tex;layout(location=0) out vec4 result;void main(){result=color*texture(tex,vec2(0.5));}";
 overlap_program=compile_program(out,vs,fs);CHECK(overlap_program);overlap_color=glGetUniformLocation(overlap_program,"color");CHECK(overlap_color>=0);
 glGenTextures(1,&overlap_texture);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,overlap_texture);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
 auto* c=ps4glCurrentContext();auto owned=c->texture_owned_transitions;c->texture_owned_transitions=1;auto barriers=c->texture_owned_barriers;
 glGenBuffers(1,&overlap_buffer);
 if(!scheduled){CHECK(!cordial_gl_overlap_probe(out,overlap_draw));}
 else{
  CHECK(!cordial_gl_pipeline(1));unsigned presents=cordial_gl_present_count();uint64_t a,b;
  overlap_draw(c->width,c->height,0);CHECK(c->insert_sync(c,&a));CHECK(!cordial_gl_present());
  CHECK(cordial_gl_present_count()==presents);
  overlap_draw(c->width,c->height,1);CHECK(c->insert_sync(c,&b)&&b>a);
  int waited=c->wait_sync(c,a,5000000000ULL);CHECK(waited==0||waited==2);CHECK(!cordial_gl_present());CHECK(cordial_gl_present_count()==presents+1);
  int width,height;CHECK(!cordial_gl_geometry(&width,&height));size_t bytes=(size_t)width*height*4;
  auto* pixels=(unsigned char*)ps4glBufferAlloc(bytes);CHECK(pixels);
  CHECK(cordial_gl_read_frame(pixels,bytes));auto* center=pixels+((size_t)(height/2)*width+width/2)*4;
  CHECK(center[0]==0&&center[1]==0&&center[2]==255&&center[3]==255);
  overlap_draw(width,height,0);auto command=c->command;CHECK(command&&c->wait_sync(c,a,0)==0&&c->command==command);
  CHECK(!cordial_gl_present());CHECK(cordial_gl_present_count()==presents+2);
  CHECK(cordial_gl_read_frame(pixels,bytes));CHECK(center[0]==255&&center[1]==0&&center[2]==0&&center[3]==255);
  ps4glBufferFree(pixels);CHECK(!cordial_gl_pipeline(0));CHECK(cordial_gl_present_count()==presents+3);
  CHECK(!c->detached_recordings);std::fprintf(out,"PASS scheduled two-slot bridge: ordered flips, global sync, old fence after reuse, queued-image readback and disable drain\n");
 }
 CHECK(c->texture_owned_barriers>=barriers+2);c->texture_owned_transitions=owned;glDeleteTextures(1,&overlap_texture);
 glDisableVertexAttribArray(0);glBindBuffer(GL_ARRAY_BUFFER,0);glDeleteBuffers(1,&overlap_buffer);glUseProgram(0);glDeleteProgram(overlap_program);
 CHECK(glGetError()==GL_NO_ERROR);return 0;
}
static int query_recording_test(FILE* out){
 CHECK(!cordial_gl_present());GLuint name=0;glGenQueries(1,&name);CHECK(name);
 auto* ctx=ps4glCurrentContext();unsigned slot=0;
 while(slot<PS4GL_MAX_QUERIES&&ctx->queries[slot].name!=name)++slot;CHECK(slot<PS4GL_MAX_QUERIES);
 const uint32_t bit=UINT32_C(1)<<(slot%32);
 glBeginQuery(GL_SAMPLES_PASSED,name);glEndQuery(GL_SAMPLES_PASSED);
 CHECK(glGetError()==GL_NO_ERROR&&ctx->queries[slot].recorded&&ctx->queries[slot].pending);
 CHECK(ctx->recording.query_pins[slot/32]&bit);
 auto finish=reinterpret_cast<void(*)()>(cordial_gl_proc("glFinish"));CHECK(finish);finish();
 CHECK(glGetError()==GL_NO_ERROR&&!ctx->recording.query_pins[slot/32]);
 CHECK(cordial_gl_frame_resources()->query_pins[slot/32]&bit);
 uint64_t native[2]={0,0};VkResult status=vkGetQueryPoolResults(ctx->program_device,ctx->queries[slot].pool,0,1,sizeof(native),native,sizeof(native),VK_QUERY_RESULT_64_BIT|VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
 GLuint available=0,result=999;glGetQueryObjectuiv(name,GL_QUERY_RESULT_AVAILABLE,&available);CHECK(glGetError()==GL_NO_ERROR);
 CHECK(available==(status==VK_SUCCESS&&native[1]!=0));
 glGetQueryObjectuiv(name,GL_QUERY_RESULT,&result);
 if(available)CHECK(glGetError()==GL_NO_ERROR&&result==0);
 else CHECK(status==VK_NOT_READY&&glGetError()==GL_INVALID_OPERATION&&result==999);
 std::fprintf(out,"QUERY native_status=%d available=%u result=%u (unavailable preserves output)\n",(int)status,available,result);
 glDeleteQueries(1,&name);CHECK(ctx->queries[slot].name==name&&ctx->queries[slot].pool&&ctx->queries[slot].deleted);
 CHECK(!cordial_gl_present());CHECK(!ctx->queries[slot].name&&!ctx->queries[slot].pool);
 std::fprintf(out,"PASS query recording: native availability, submit transfer and deferred deletion after presentation\n");return 0;
}
static int sixteen_sampler_test(FILE* out,bool cube,bool large_array=false,bool integer_mix=false,bool short_range=false){
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);gl_PointSize=7.0;}";
 std::string fs="#version 300 es\nprecision highp float;layout(std140) uniform Gain{vec4 factor;} gain;layout(location=0) out vec4 result;\n";
 if(integer_mix)for(unsigned i=1;i<14;++i)fs+="layout(std140) uniform Gain"+std::to_string(i)+"{vec4 factor;"+std::string(short_range&&i==13?"vec4 tail[511];":"")+"} gain"+std::to_string(i)+";\n";
 for(unsigned i=0;i<16;++i)fs+="uniform "+std::string(cube&&i==15?"samplerCube":"sampler2D")+" tex"+std::to_string(i)+";\n";
 if(large_array)fs+="uniform vec4 bones[512];uniform float multiplier;\n";
 if(integer_mix)fs+="precision highp int;uniform int negative;\n";
 fs+="void main(){vec4 sum=vec4(0);";
 for(unsigned i=0;i<16;++i)fs+="sum+=texture(tex"+std::to_string(i)+(cube&&i==15?",vec3(1,0,0));":",vec2(0.5));");
 if(integer_mix){
  fs+="vec4 average=gain.factor;";
  for(unsigned i=1;i<14;++i)fs+="average+=gain"+std::to_string(i)+".factor;";
  fs+="result=(sum/16.0)*(average/14.0);";
 }else fs+="result=(sum/16.0)*gain.factor;";
 if(large_array)fs+="result+=(bones[0]+bones[255]+bones[511])*multiplier;";
 if(integer_mix)fs+="uvec2 mixed=uvec2(1u,2u)*ivec2(negative,3);uint scalar=uint(negative)*2;if(mixed!=uvec2(4294967293u,6u)||scalar!=4294967290u)result=vec4(1,0,1,1);";
 if(short_range)fs+="if(gain13.tail[0]!=vec4(0)||gain13.tail[510]!=vec4(0))result=vec4(1,0,1,1);";
 fs+="}";
 if(integer_mix){
  uint32_t* words=nullptr;size_t bytes=0;char log[4096];
  ps4glLegacyIntegerCompatibility(0);
  CHECK(!ps4glCompileLegacyGLSL(1,fs.c_str(),&words,&bytes,log,sizeof(log))&&!words&&!bytes);
  CHECK(std::strstr(log,"Original GLSL validation"));
  ps4glLegacyIntegerCompatibility(1);
 }
 GLuint program=compile_program(out,vs,fs.c_str());
 if(integer_mix)ps4glLegacyIntegerCompatibility(0);CHECK(program);glUseProgram(program);
 if(integer_mix){GLint location=glGetUniformLocation(program,"negative");CHECK(location>=0);glUniform1i(location,-3);}
 if(large_array){
  GLfloat values[512*4]={};values[1]=0.125f;values[255*4+1]=0.125f;values[511*4+1]=0.25f;
  GLint first=glGetUniformLocation(program,"bones[0]"),last=glGetUniformLocation(program,"bones[511]"),scale=glGetUniformLocation(program,"multiplier");
  CHECK(first>=0&&last>=0&&scale>=0&&glGetUniformLocation(program,"bones[512]")==-1);
  glUniform4fv(first,512,values);glUniform1f(scale,0.5f);CHECK(glGetError()==GL_NO_ERROR);
 }

 GLint limit=0;glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS,&limit);CHECK(limit==16);
 CHECK(ps4glCurrentContext()->programs[program-1].sampler_mask==0xffffu);
 if(cube)CHECK(ps4glCurrentContext()->programs[program-1].cube_sampler_mask==(1u<<15));
 GLint previous=0;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&previous);
 glActiveTexture(GL_TEXTURE0);
 GLuint target,fbo;glGenTextures(1,&target);glBindTexture(GL_TEXTURE_2D,target);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 GLuint vao,buffers[2],textures[16];glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(2,buffers);glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);
 const float positions[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 const float factor[]={0.5f,1,0.5f,1};glBindBuffer(GL_UNIFORM_BUFFER,buffers[1]);glBufferData(GL_UNIFORM_BUFFER,sizeof(factor),factor,GL_STATIC_DRAW);
 GLuint block=glGetUniformBlockIndex(program,"Gain");CHECK(block!=GL_INVALID_INDEX);glUniformBlockBinding(program,block,0);glBindBufferBase(GL_UNIFORM_BUFFER,0,buffers[1]);
 if(integer_mix){
  CHECK(ps4glCurrentContext()->programs[program-1].block_count==14);
  float ranges[14*64]={};for(unsigned i=0;i<14;++i){ranges[i*64]=float(i+1)/15.0f;ranges[i*64+1]=1;ranges[i*64+2]=0.5f;ranges[i*64+3]=1;}
  if(short_range)for(unsigned i=4;i<64;++i)ranges[13*64+i]=123.0f; // Canary outside the bound range.
  glBufferData(GL_UNIFORM_BUFFER,sizeof(ranges),ranges,GL_STATIC_DRAW);glBindBufferRange(GL_UNIFORM_BUFFER,0,buffers[1],0,16);
  for(unsigned i=1;i<14;++i){std::string name="Gain"+std::to_string(i);GLuint b=glGetUniformBlockIndex(program,name.c_str());CHECK(b!=GL_INVALID_INDEX);glUniformBlockBinding(program,b,i);glBindBufferRange(GL_UNIFORM_BUFFER,i,buffers[1],i*256,16);CHECK(glGetError()==GL_NO_ERROR);}
 }
 glGenTextures(16,textures);
 for(unsigned i=0;i<16;++i){
  glActiveTexture(GL_TEXTURE0+i);GLenum type=cube&&i==15?GL_TEXTURE_CUBE_MAP:GL_TEXTURE_2D;glBindTexture(type,textures[i]);
  unsigned char pixels[64];for(unsigned n=0;n<16;++n){pixels[n*4]=i==15?0:255;pixels[n*4+1]=0;pixels[n*4+2]=i==15?255:0;pixels[n*4+3]=255;}
  if(type==GL_TEXTURE_CUBE_MAP){for(unsigned face=0;face<6;++face)glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X+face,0,GL_RGBA,4,4,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);}
  else glTexImage2D(type,0,GL_RGBA,4,4,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
  glTexParameteri(type,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(type,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  std::string name="tex"+std::to_string(i);GLint location=glGetUniformLocation(program,name.c_str());CHECK(location>=0);glUniform1i(location,i);
 }
 glViewport(0,0,16,16);glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);
 unsigned char pixel[4]={};auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
 std::fprintf(out,"SAMPLERS16 cube=%d array512=%d rgba=%u,%u,%u,%u expected=120,%u,8,255\n",cube,large_array,pixel[0],pixel[1],pixel[2],pixel[3],large_array?64:0);
 CHECK(pixel[0]>=118&&pixel[0]<=122&&(large_array?(pixel[1]>=62&&pixel[1]<=66):pixel[1]<=2)&&pixel[2]>=6&&pixel[2]<=10&&pixel[3]==255);CHECK(glGetError()==GL_NO_ERROR);
 glActiveTexture(GL_TEXTURE0+16);CHECK(glGetError()==GL_INVALID_ENUM);glActiveTexture(GL_TEXTURE0);
 glBindFramebuffer(GL_FRAMEBUFFER,previous);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&target);glDeleteTextures(16,textures);glDeleteBuffers(2,buffers);glDeleteVertexArrays(1,&vao);glUseProgram(0);glDeleteProgram(program);CHECK(glGetError()==GL_NO_ERROR);
 if(short_range)std::fprintf(out,"PASS short UBO range reads supplied prefix and zero tail without neighbouring canary\n");
 if(integer_mix)std::fprintf(out,"PASS opt-in signed/unsigned scalar/vector conversion and wrap GPU pixels with 14 named UBOs; strict mode rejects\n");
 std::fprintf(out,"PASS sixteen samplers with disjoint named UBO and high-slot %s GPU pixels\n",cube?"cube":"2D");return 0;
}
static int texture_gradient_test(FILE* out){
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;uniform sampler2D tex;uniform vec2 dx;uniform vec2 dy;layout(location=0) out vec4 result;void main(){result=textureGrad(tex,vec2(0.5),dx,dy);}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);
 glUniform1i(glGetUniformLocation(program,"tex"),0);GLint dx=glGetUniformLocation(program,"dx"),dy=glGetUniformLocation(program,"dy");CHECK(dx>=0&&dy>=0);
 // Grow around a live linked executable. Subsequent gradient GPU readbacks
 // verify pipeline handles, sampler/default uniforms and name survive moving.
 auto* ctx=ps4glCurrentContext();auto retained_pipeline=ctx->programs[program-1].pipeline;
 unsigned old_capacity=ctx->program_capacity;GLuint growth[512];
 for(unsigned i=0;i<512;++i){growth[i]=glCreateProgram();CHECK(growth[i]);}
 CHECK(ctx->program_capacity>old_capacity&&ctx->programs[program-1].pipeline==retained_pipeline);
 for(GLuint name:growth)glDeleteProgram(name);
 CHECK(glGetUniformLocation(program,"dx")==dx&&glGetError()==GL_NO_ERROR);

 GLint previous=0;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&previous);
 GLuint target,fbo;glGenTextures(1,&target);glBindTexture(GL_TEXTURE_2D,target);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 GLuint vao,vbo,texture;glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);
 const float positions[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 glActiveTexture(GL_TEXTURE0);glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);glTexStorage2D(GL_TEXTURE_2D,4,GL_RGBA8,8,4);
 const unsigned char colors[4][4]={{255,0,0,255},{0,255,0,255},{0,0,255,255},{255,255,0,255}};
 for(unsigned level=0;level<4;++level){unsigned w=8>>level,h=4>>level;if(!h)h=1;unsigned char pixels[128];for(unsigned i=0;i<w*h;++i)std::memcpy(pixels+4*i,colors[level],4);glTexSubImage2D(GL_TEXTURE_2D,level,0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels);}
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 // Constant coordinates make implicit derivatives zero. Each explicit gradient
 // must instead choose its own coloured mip, including swapped/signed axes.
 for(unsigned swap=0;swap<2;++swap)for(unsigned level=0;level<4;++level){
  float x=(1u<<level)/8.f,y=(1u<<level)/4.f;
  glUniform2f(dx,swap?0:x,swap?-y:0);glUniform2f(dy,swap?x:0,swap?0:y);
  glViewport(0,0,16,16);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);
  unsigned char pixel[4]={};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
  std::fprintf(out,"TEXTURE GRADIENT swap=%u level=%u rgba=%u,%u,%u,%u\n",swap,level,pixel[0],pixel[1],pixel[2],pixel[3]);
  CHECK(glGetError()==GL_NO_ERROR&&!std::memcmp(pixel,colors[level],4));CHECK(!cordial_gl_present());
 }
 glBindFramebuffer(GL_FRAMEBUFFER,previous);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&target);
 glDeleteProgram(program);glDeleteTextures(1,&texture);glDeleteVertexArrays(1,&vao);glDeleteBuffers(1,&vbo);
 std::fprintf(out,"PASS explicit texture gradients GPU mip selection/non-square/signed axes\n");return 0;
}
static int texture_bias_test(FILE* out){
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;out vec2 uv;void main(){gl_Position=vec4(position,0,1);uv=position+vec2(1.0);}";
 const char* fs="#version 300 es\nprecision highp float;uniform sampler2D tex;uniform float bias;in vec2 uv;layout(location=0) out vec4 result;void main(){result=texture(tex,uv,bias);}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);
 glUniform1i(glGetUniformLocation(program,"tex"),0);GLint bias=glGetUniformLocation(program,"bias");CHECK(bias>=0);
 GLint previous=0;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&previous);
 GLuint target,fbo;glGenTextures(1,&target);glBindTexture(GL_TEXTURE_2D,target);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 GLuint vao,vbo,texture;glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);
 const float positions[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 glActiveTexture(GL_TEXTURE0);glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);glTexStorage2D(GL_TEXTURE_2D,4,GL_RGBA8,8,4);
 const unsigned char colors[4][4]={{255,0,0,255},{0,255,0,255},{0,0,255,255},{255,255,0,255}};
 for(unsigned level=0;level<4;++level){unsigned w=8>>level,h=4>>level;if(!h)h=1;unsigned char pixels[128];for(unsigned i=0;i<w*h;++i)std::memcpy(pixels+4*i,colors[level],4);glTexSubImage2D(GL_TEXTURE_2D,level,0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels);}
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 // At a16-pixel viewport uv spans two repeats of an8x4 texture: the
 // unbiased footprint selects level0. Positive bias must select higher mips.
 for(int level=-1;level<4;++level){
  glUniform1f(bias,(float)level);
  glViewport(0,0,16,16);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);
  unsigned char pixel[4]={};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
  std::fprintf(out,"TEXTURE BIAS level=%d rgba=%u,%u,%u,%u\n",level,pixel[0],pixel[1],pixel[2],pixel[3]);
  CHECK(glGetError()==GL_NO_ERROR&&!std::memcmp(pixel,colors[level<0?0:level],4));CHECK(!cordial_gl_present());
 }
 glBindFramebuffer(GL_FRAMEBUFFER,previous);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&target);
 glDeleteProgram(program);glDeleteTextures(1,&texture);glDeleteVertexArrays(1,&vao);glDeleteBuffers(1,&vbo);
 std::fprintf(out,"PASS texture bias GPU implicit footprint/positive bias/negative clamp\n");return 0;
}
static int fragment_output_width_test(FILE* out){
 GLint previous=0;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&previous);
 GLuint texture,fbo,vao,vbo;glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);
 const float positions[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 const char* vertex="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* types[]={"float","vec2","vec3","vec4"};const char* values[]={"0.25","vec2(0.25,0.5)","vec3(0.25,0.5,0.75)","vec4(0.25,0.5,0.75,1)"};
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 for(unsigned width=1;width<=4;++width){
  char fragment[512];std::snprintf(fragment,sizeof(fragment),"#version 300 es\nprecision highp float;layout(location=0) out %s color;void main(){color=%s;}",types[width-1],values[width-1]);
  GLuint program=compile_program(out,vertex,fragment);CHECK(program);glUseProgram(program);glViewport(0,0,16,16);glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);
  unsigned char pixel[4]={};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==GL_NO_ERROR);
  const unsigned expected[]={64,128,191,255};
  std::fprintf(out,"OUTPUT width=%u rgba=%u,%u,%u,%u\n",width,pixel[0],pixel[1],pixel[2],pixel[3]);
  for(unsigned i=0;i<width;++i)CHECK(pixel[i]>=expected[i]-1&&pixel[i]<=expected[i]+1);
  CHECK(!cordial_gl_present());glDeleteProgram(program);
 }
 glBindFramebuffer(GL_FRAMEBUFFER,previous);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&texture);glDeleteVertexArrays(1,&vao);glDeleteBuffers(1,&vbo);
 std::fprintf(out,"PASS scalar/vector fragment outputs GPU component readback\n");return 0;
}
static int bulk_texture_backing_test(FILE* out){
 GLint previous=0;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&previous);
 size_t baseline=ps4glBufferDirectBytes();GLuint tex,fbo;
 glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
 glTexStorage2D(GL_TEXTURE_2D,3,GL_RGBA8,1024,1024);
 CHECK(glGetError()==GL_NO_ERROR&&ps4glBufferDirectBytes()>baseline+5*1024*1024);
 glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 unsigned char pixel[4]={};read(1023,1023,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==GL_NO_ERROR&&pixel[0]==0&&pixel[1]==255&&pixel[2]==0&&pixel[3]==255);
 glGenerateMipmap(GL_TEXTURE_2D);CHECK(glGetError()==GL_NO_ERROR);
 glBindFramebuffer(GL_FRAMEBUFFER,previous);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&tex);
 CHECK(!cordial_gl_present());
 std::fprintf(out,"BULK TEXTURE backing before=%zu after=%zu\n",baseline,ps4glBufferDirectBytes());
 CHECK(ps4glBufferDirectBytes()==baseline);
 std::fprintf(out,"PASS bulk texture base/mips GPU corner readback/regeneration/release\n");return 0;
}
static int facing_depth_test(FILE* out){
 GLint previous_framebuffer=0;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&previous_framebuffer);
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;out vec4 color;void main(){gl_FragDepth=0.25;color=gl_FrontFacing?vec4(0,1,0,1):vec4(1,0,0,1);}";
 const char* blue="#version 300 es\nprecision highp float;out vec4 color;void main(){color=vec4(0,0,1,1);}";
 GLuint programs[2]={compile_program(out,vs,fs),compile_program(out,vs,blue)};CHECK(programs[0]&&programs[1]);
 GLuint vao,vbo,fbo,tex,depth;glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);
 const float positions[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);
 glGenRenderbuffers(1,&depth);glBindRenderbuffer(GL_RENDERBUFFER,depth);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT16,16,16);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 glViewport(0,0,16,16);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glDepthMask(GL_TRUE);glClearDepth(1);
 bool facing_ok=true;for(int cw=0;cw<2;++cw){
  glFrontFace(cw?GL_CW:GL_CCW);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);glUseProgram(programs[0]);glDrawArrays(GL_TRIANGLES,0,3);
  unsigned char pixel[4]={};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
  std::fprintf(out,"FACING PIXEL cw=%d rgba=%u,%u,%u,%u\n",cw,pixel[0],pixel[1],pixel[2],pixel[3]);
  facing_ok&=pixel[0]==(cw?255:0)&&pixel[1]==(cw?0:255)&&pixel[2]==0&&pixel[3]==255;
  unsigned old_red=pixel[0],old_green=pixel[1];
  glUseProgram(programs[1]);glDrawArrays(GL_TRIANGLES,0,3);read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
  CHECK(pixel[0]==old_red&&pixel[1]==old_green&&pixel[2]==0); /* 0.5 loses against written 0.25 */
  glDepthFunc(GL_ALWAYS);glDrawArrays(GL_TRIANGLES,0,3);read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(pixel[2]==255);glDepthFunc(GL_LESS);
 }
 CHECK(facing_ok);glDisable(GL_DEPTH_TEST);glFrontFace(GL_CCW);glBindFramebuffer(GL_FRAMEBUFFER,previous_framebuffer);glDeleteFramebuffers(1,&fbo);glDeleteRenderbuffers(1,&depth);glDeleteTextures(1,&tex);glDeleteVertexArrays(1,&vao);glDeleteBuffers(1,&vbo);for(GLuint p:programs)glDeleteProgram(p);
 CHECK(glGetError()==GL_NO_ERROR);CHECK(!cordial_gl_present());std::fprintf(out,"PASS front-facing winding and fragment depth pixel readback\n");return 0;
}
static int flat_varying_test(FILE* out){
 const unsigned packed_policy=ps4glCurrentContext()->pack_cache_enabled;
 GLint previous_framebuffer=0;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&previous_framebuffer);
 const char* vs="#version 300 es\nprecision highp float;precision highp int;layout(location=0) in vec2 position;layout(location=1) in uint value;flat out uint tag;void main(){gl_Position=vec4(position,0,1);tag=value;}";
 const char* fs="#version 300 es\nprecision highp float;precision highp int;flat in uint tag;out vec4 color;void main(){color=vec4(float(tag & 255u)/255.0,0,0,1);}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);
 GLuint target,framebuffer;glGenTextures(1,&target);glBindTexture(GL_TEXTURE_2D,target);
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glGenFramebuffers(1,&framebuffer);glBindFramebuffer(GL_FRAMEBUFFER,framebuffer);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 GLuint vao,buffers[2];glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(2,buffers);
 const float positions[]={-1,-1,3,-1,-1,3};const unsigned values[]={17,79,203};
 glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 glBindBuffer(GL_ARRAY_BUFFER,buffers[1]);glBufferData(GL_ARRAY_BUFFER,sizeof(values),values,GL_STATIC_DRAW);glVertexAttribIPointer(1,1,GL_UNSIGNED_INT,0,nullptr);glEnableVertexAttribArray(1);
 glViewport(0,0,16,16);glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 unsigned char pixel[4]={};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
 std::fprintf(out,"FLAT PIXEL rgba=%u,%u,%u,%u expected=203,0,0,255\n",pixel[0],pixel[1],pixel[2],pixel[3]);
 CHECK(glGetError()==GL_NO_ERROR&&pixel[0]==203&&pixel[1]==0&&pixel[2]==0&&pixel[3]==255);
 CHECK(!cordial_gl_present());
 // Sparse high indices force >64KiB draw packing while only three vertices draw.
 const unsigned base=8190;const uint32_t indices[]={base,base+1,base+2};
 glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);glBufferData(GL_ARRAY_BUFFER,(base+3)*sizeof(float)*2,nullptr,GL_STATIC_DRAW);glBufferSubData(GL_ARRAY_BUFFER,base*sizeof(float)*2,sizeof(positions),positions);
 glBindBuffer(GL_ARRAY_BUFFER,buffers[1]);glBufferData(GL_ARRAY_BUFFER,(base+3)*sizeof(unsigned),nullptr,GL_STATIC_DRAW);glBufferSubData(GL_ARRAY_BUFFER,base*sizeof(unsigned),sizeof(values),values);
 GLuint ibo;glGenBuffers(1,&ibo);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ibo);glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(indices),indices,GL_STATIC_DRAW);
 auto* range_ctx=ps4glCurrentContext();
 // A cache hit must preserve the untouched prefix just like the first draw.
 // Alternate the poison to catch accidental copies of a previous upload.
 static decltype(range_ctx->map_vertices) map;
 static unsigned char *upload;
 static unsigned char poison;
 map=range_ctx->map_vertices;CHECK(map);
 range_ctx->map_vertices=[](PS4GLContext* c,size_t bytes,size_t vertices,GLenum type)->void* {
  upload=(unsigned char*)map(c,bytes,vertices,type);
  if(upload)std::memset(upload,poison,vertices);
  return upload;
 };
 const auto initial_hits=range_ctx->pack_cache_hits;
 for(unsigned round=0;round<2;++round){
  poison=round?0x5a:0xa5;upload=nullptr;
  glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_INT,nullptr);CHECK(upload && !glGetError());
  for(unsigned i=0;i<base*range_ctx->programs[program-1].vertex_stride;++i)CHECK(upload[i]==poison);
 }
 CHECK(range_ctx->pack_cache_hits==initial_hits+1);
 range_ctx->map_vertices=map;
 read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(!glGetError() && pixel[0]==203);
 std::fprintf(out,"PASS cached indexed miss/hit preserve unused upload prefix and visible pixels\n");
 const auto old_range=range_ctx->index_range_cache;
 range_ctx->index_range_cache=1;
 const uint32_t ranges[]={base,base+1,base+2,base+2,base,base+1};
 glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(ranges),ranges,GL_STATIC_DRAW);
 glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_INT,nullptr);CHECK(glGetError()==GL_NO_ERROR);
 glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_INT,reinterpret_cast<void*>(sizeof(indices)));
 read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(pixel[0]==79&&glGetError()==GL_NO_ERROR);
 const auto range_hits=range_ctx->index_range_hits;
 glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_INT,nullptr);CHECK(range_ctx->index_range_hits==range_hits+1);
 const uint32_t invalid_index=UINT32_MAX;
 glBufferSubData(GL_ELEMENT_ARRAY_BUFFER,8,4,&invalid_index);
 glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_INT,nullptr);CHECK(glGetError()==GL_INVALID_OPERATION);
 glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(indices),indices,GL_STATIC_DRAW);
 glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_INT,nullptr);CHECK(glGetError()==GL_NO_ERROR);
 auto* mapped_index=glMapBufferRange(GL_ELEMENT_ARRAY_BUFFER,8,4,GL_MAP_WRITE_BIT|GL_MAP_FLUSH_EXPLICIT_BIT);
 CHECK(mapped_index);memcpy(mapped_index,&invalid_index,4);
 glFlushMappedBufferRange(GL_ELEMENT_ARRAY_BUFFER,0,4);CHECK(glUnmapBuffer(GL_ELEMENT_ARRAY_BUFFER));
 glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_INT,nullptr);CHECK(glGetError()==GL_INVALID_OPERATION);
 glBufferSubData(GL_ELEMENT_ARRAY_BUFFER,8,4,indices+2);
 range_ctx->index_range_cache=old_range;
 CHECK(!cordial_gl_present());ps4glClearPackedCache(range_ctx);
 size_t backing_before=ps4glBufferDirectBytes();
 glClear(GL_COLOR_BUFFER_BIT);glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_INT,nullptr);
 read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==GL_NO_ERROR&&pixel[0]==203&&pixel[1]==0&&pixel[2]==0&&pixel[3]==255);
 CHECK(!cordial_gl_present());
 ps4glClearPackedCache(ps4glCurrentContext());
 CHECK(ps4glBufferDirectBytes()==backing_before); // completed GPU records and explicitly cleared CPU cache
 std::fprintf(out,"PASS bulk indexed draw staging/readback/release\n");
 auto* ctx=ps4glCurrentContext();unsigned old_capacity=ctx->recording.snapshot_capacity>128?ctx->recording.snapshot_capacity:128;
 CHECK(old_capacity<PS4GL_MAX_SNAPSHOTS/2);
 for(unsigned i=0;ctx->recording.snapshot_count<=old_capacity && i<=old_capacity+1;++i){glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_INT,nullptr);CHECK(glGetError()==GL_NO_ERROR);}
 CHECK(ctx->recording.snapshot_count>old_capacity&&ctx->recording.snapshot_capacity>old_capacity);
 read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==GL_NO_ERROR&&pixel[0]==203&&pixel[3]==255);CHECK(!cordial_gl_present());
 // Reuse across completed frames, then mutate after queuing a cached draw.
 const auto old_recycle=ctx->gpu_packed_recycle;ctx->gpu_packed_recycle=1;
 const auto old_suffix=ctx->gpu_packed_suffix;ctx->gpu_packed_suffix=1;
 const auto skipped_before=ctx->gpu_packed_skipped_bytes;
 const auto old_cpu_recycle=ctx->cpu_packed_recycle;ctx->cpu_packed_recycle=1;
 ctx->pack_cache_enabled=1;ctx->gpu_packed_cache_enabled=1;const auto hits_before=ctx->pack_cache_hits;
 const auto gpu_hits_before=ctx->gpu_packed_hits,gpu_uploads_before=ctx->gpu_packed_uploads;
 auto pin_count=[](const PS4GLRecordingResources* resources){unsigned count=0;for(auto word:resources->gpu_packed_pins)count+=(unsigned)__builtin_popcount(word);return count;};
 for(unsigned round=0;round<2;++round){
  glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_INT,nullptr);
  unsigned pins=pin_count(&ctx->recording);CHECK(pins>0);
  glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_INT,nullptr);CHECK(pin_count(&ctx->recording)==pins);
  read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(pixel[0]==203&&pixel[3]==255);
  CHECK(!pin_count(&ctx->recording)&&pin_count(cordial_gl_frame_resources())==pins);
  CHECK(!cordial_gl_present());CHECK(!pin_count(&ctx->recording));
 }
 CHECK(ctx->pack_cache_hits>hits_before);
 CHECK(ctx->gpu_packed_hits>gpu_hits_before&&ctx->gpu_packed_uploads==gpu_uploads_before+1);
 CHECK(ctx->gpu_packed_skipped_bytes>skipped_before);ctx->gpu_packed_suffix=old_suffix;
 glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_INT,nullptr);
 const auto reused_before=ctx->gpu_packed_reuses;
 const auto cpu_reused_before=ctx->cpu_packed_reuses;
 const unsigned changed=41;glBindBuffer(GL_ARRAY_BUFFER,buffers[1]);glBufferSubData(GL_ARRAY_BUFFER,(base+2)*sizeof(unsigned),sizeof(changed),&changed);
 CHECK(ctx->gpu_packed_reuses==reused_before);
 CHECK(ctx->pack_cache_pool_bytes>0);
 // Refill CPU storage before waiting for the already-queued GPU draw. Its
 // old colour must survive even though the CPU copy now contains the update.
 auto* refill_program=&ctx->programs[program-1];
 std::vector<unsigned char> cpu_refill((base+3)*refill_program->vertex_stride);
 CHECK(ps4glPackVertices(ctx,refill_program,base+3,cpu_refill.data()));
 CHECK(ctx->cpu_packed_reuses==cpu_reused_before+1);
 read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(pixel[0]==203);
 glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_INT,nullptr);
 CHECK(ctx->gpu_packed_reuses==reused_before+1);
 CHECK(ctx->cpu_packed_reuses==cpu_reused_before+1);
 read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(pixel[0]==41);CHECK(!cordial_gl_present());
 glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_INT,nullptr);
 ps4glClearPackedCache(ctx);CHECK(ctx->pack_cache_bytes==0&&ctx->gpu_packed_bytes>0);
 read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(pixel[0]==41);CHECK(!cordial_gl_present());
 // A cached non-indexed draw needs no transient vertex/index allocation.
 const auto arrays_uploads=ctx->gpu_packed_uploads,arrays_hits=ctx->gpu_packed_hits;
 for(unsigned round=0;round<2;++round){
  glDrawArrays(GL_TRIANGLES,0,base+3);
  read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(pixel[0]==41&&glGetError()==GL_NO_ERROR);
  CHECK(!cordial_gl_present());
 }
 CHECK(ctx->gpu_packed_uploads==arrays_uploads+1&&ctx->gpu_packed_hits==arrays_hits+1);
 ctx->gpu_packed_cache_enabled=0;ctx->retire_packed_vertices(ctx,1);CHECK(ctx->gpu_packed_bytes==0);
 ctx->pack_cache_enabled=packed_policy;ps4glClearPackedCache(ctx);CHECK(ctx->pack_cache_bytes==0);
 std::fprintf(out,"PASS packed cache cross-frame GPU reuse and mutation preserve queued pixels\n");
 // Invalid storage is not reusable while any recorded command owns it.
 ctx->gpu_packed_cache_enabled=1;glClear(GL_COLOR_BUFFER_BIT);
 std::vector<unsigned char> recycle_payload(4096,0x5a);
 auto recycled=ctx->gpu_packed_reuses;
 CHECK(ctx->bind_packed_vertices(ctx,UINT64_MAX-20,recycle_payload.data(),4096,0));
 ctx->discard_packed_vertices(ctx,UINT64_MAX-20);
 CHECK(ctx->bind_packed_vertices(ctx,UINT64_MAX-21,recycle_payload.data(),4096,0));
 CHECK(ctx->gpu_packed_reuses==recycled);
 CHECK(!cordial_gl_present());glClear(GL_COLOR_BUFFER_BIT);
 CHECK(ctx->bind_packed_vertices(ctx,UINT64_MAX-22,recycle_payload.data(),4096,0));
 CHECK(ctx->gpu_packed_reuses==recycled+1);
 ctx->discard_packed_vertices(ctx,UINT64_MAX-22);
 CHECK(!cordial_gl_present());glClear(GL_COLOR_BUFFER_BIT);
 CHECK(ctx->bind_packed_vertices(ctx,UINT64_MAX-23,recycle_payload.data(),2048,0));
 CHECK(ctx->gpu_packed_reuses==recycled+1); // different-size storage must not match
 CHECK(!cordial_gl_present());
 auto before_disable=ctx->gpu_packed_bytes;ctx->gpu_packed_recycle=0;
 ctx->retire_packed_vertices(ctx,0);CHECK(ctx->gpu_packed_bytes<before_disable);
 ctx->retire_packed_vertices(ctx,1);CHECK(!ctx->gpu_packed_bytes);
 ctx->gpu_packed_recycle=1;
 std::fprintf(out,"PASS packed GPU recycle rejects queued/different-size entries and cleans disabled pool\n");
 // Exhaust the independent GPU budget with live bindings. Optional exhaustion
 // must preserve GL error and queued storage; completed entries may be evicted.
 ctx->gpu_packed_cache_enabled=1;glClear(GL_COLOR_BUFFER_BIT);
 std::vector<unsigned char> payload(8u*1024u*1024u,0);
 unsigned admitted=0;
 for(unsigned i=0;i<9;++i){
  if(!ctx->bind_packed_vertices(ctx,UINT64_MAX-i,payload.data(),payload.size(),0))break;
  ++admitted;CHECK(ctx->gpu_packed_bytes<=64u*1024u*1024u);
 }
 CHECK(admitted>0&&admitted<=8&&ctx->gpu_packed_fallbacks>0&&glGetError()==GL_NO_ERROR);
 const size_t retained=ctx->gpu_packed_bytes;
 ctx->retire_packed_vertices(ctx,1);CHECK(ctx->gpu_packed_bytes==retained);
 CHECK(!cordial_gl_present());glClear(GL_COLOR_BUFFER_BIT);
 CHECK(ctx->bind_packed_vertices(ctx,UINT64_MAX-9,payload.data(),payload.size(),0));
 CHECK(ctx->gpu_packed_bytes<=64u*1024u*1024u&&glGetError()==GL_NO_ERROR);
 CHECK(!cordial_gl_present());ctx->gpu_packed_cache_enabled=0;
 ctx->retire_packed_vertices(ctx,1);CHECK(ctx->gpu_packed_bytes==0);
 std::fprintf(out,"PASS packed GPU budget fallback and completed-entry eviction admitted=%u\n",admitted);
 ctx->gpu_packed_recycle=old_recycle;
 ctx->cpu_packed_recycle=old_cpu_recycle;ps4glClearPackedPool(ctx);
 CHECK(!ctx->pack_cache_pool_bytes);

 glDeleteBuffers(1,&ibo);
 std::fprintf(out,"PASS snapshot growth old_capacity=%u preserved queued draws/pixels\n",old_capacity);
 glDeleteVertexArrays(1,&vao);glDeleteBuffers(2,buffers);glDeleteProgram(program);glBindFramebuffer(GL_FRAMEBUFFER,previous_framebuffer);glDeleteFramebuffers(1,&framebuffer);glDeleteTextures(1,&target);
 std::fprintf(out,"PASS flat uint varying last provoking vertex and pixel readback\n");return 0;
}
static int vao_test(FILE* out,unsigned position=0,unsigned value=1){
 auto* ctx=ps4glCurrentContext();
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 for(const char* name:{"glGenVertexArrays","glBindVertexArray","glDeleteVertexArrays","glIsVertexArray"})CHECK(cordial_gl_proc(name));
 char vertex[1024];const char* format="#version 300 es\nprecision highp float;precision highp int;layout(location=%u) in vec2 position;layout(location=%u) in ivec4 value;out vec4 color;void main(){gl_Position=vec4(position,0,1);color=all(equal(value,ivec4(42,0,0,1)))?vec4(0,1,0,1):all(equal(value,ivec4(43,7,0,1)))?vec4(1,0,0,1):vec4(1,1,1,1);}";
 const char* fs="#version 300 es\nprecision highp float;in vec4 color;out vec4 result;void main(){result=color;}";
 std::snprintf(vertex,sizeof(vertex),format,position,value);GLuint program=compile_program(out,vertex,fs);CHECK(program);glUseProgram(program);
 GLuint vao[2],buffers[5];glGenVertexArrays(2,vao);CHECK(!glIsVertexArray(vao[0])&&!glIsVertexArray(0));
 glGenBuffers(5,buffers);const float positions[]={-1,-1,1,-1,0,1};
 glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);
 const uint16_t triangle[]={0,1,2},empty[]={0,0,0};
 for(int i=0;i<2;++i){
  glBindVertexArray(vao[i]);CHECK(glIsVertexArray(vao[i]));
  glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);glVertexAttribPointer(position,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(position);
  glBindBuffer(GL_ARRAY_BUFFER,buffers[1+i]);const int values[]={42+i,42+i,42+i};glBufferData(GL_ARRAY_BUFFER,sizeof(values),values,GL_STATIC_DRAW);
  if(i){const int16_t packed[]={-1,43,7,-1,-1,43,7,-1,-1,43,7,-1};glBufferData(GL_ARRAY_BUFFER,sizeof(packed),packed,GL_STATIC_DRAW);glVertexAttribIPointer(value,2,GL_SHORT,8,(void*)2);}
  else glVertexAttribIPointer(value,1,GL_INT,0,nullptr);
  glEnableVertexAttribArray(value);glVertexAttribDivisor(value,i?0:1);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,buffers[3+i]);glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(triangle),i?empty:triangle,GL_STATIC_DRAW);
 }
 auto sample=[&](int red,int green,int blue){
  glViewport(0,0,16,16);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawElementsInstanced(GL_TRIANGLES,3,GL_UNSIGNED_SHORT,nullptr,2);
  unsigned char pixel[4]={};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
  std::fprintf(out,"VAO PIXEL object=%u rgba=%u,%u,%u,%u expected=%d,%d,%d\n",ctx->vertex_array,pixel[0],pixel[1],pixel[2],pixel[3],red,green,blue);
  return glGetError()==GL_NO_ERROR&&pixel[0]==red&&pixel[1]==green&&pixel[2]==blue&&pixel[3]==255&&!cordial_gl_present();
 };
 CHECK(sample(0,0,255));
 glBindVertexArray(vao[0]);GLint binding=0;glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&binding);CHECK(binding==(GLint)buffers[2]);
 glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&binding);CHECK(binding==(GLint)buffers[3]);CHECK(ctx->attribs[value].divisor==1);CHECK(sample(0,255,0));
 glBindVertexArray(vao[1]);CHECK(ctx->attribs[value].divisor==0);glBufferSubData(GL_ELEMENT_ARRAY_BUFFER,0,sizeof(triangle),triangle);CHECK(sample(255,0,0));
 // Deleting names while A is inactive must not replace A's referenced objects.
 glDeleteBuffers(1,&buffers[1]);glDeleteBuffers(1,&buffers[3]);CHECK(!glIsBuffer(buffers[1])&&!glIsBuffer(buffers[3]));
 glBindBuffer(GL_ARRAY_BUFFER,buffers[1]);const int wrong[]={43,43,43};glBufferData(GL_ARRAY_BUFFER,sizeof(wrong),wrong,GL_STATIC_DRAW);
 glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,buffers[3]);glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(empty),empty,GL_STATIC_DRAW);
 glBindVertexArray(vao[0]);auto* retained_vertex=ctx->attribs[value].object;auto* retained_index=ctx->element_object;CHECK(retained_vertex->deleted&&retained_index->deleted);CHECK(sample(0,255,0));
 glBufferSubData(GL_ELEMENT_ARRAY_BUFFER,0,sizeof(empty),empty);CHECK(sample(0,0,255));
 glBufferSubData(GL_ELEMENT_ARRAY_BUFFER,0,sizeof(triangle),triangle);CHECK(sample(0,255,0));
 glDisableVertexAttribArray(value);glVertexAttribI4i(value,42,0,0,1);
 glBindVertexArray(vao[1]);glVertexAttribI4i(value,43,7,0,1);
 glBindVertexArray(vao[0]);CHECK(!ctx->attribs[value].enabled);CHECK(sample(255,0,0));
 glBindVertexArray(0xfffffffeu);CHECK(glGetError()==GL_INVALID_OPERATION);glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&binding);CHECK(binding==(GLint)vao[0]);
 glGenVertexArrays(-1,vao);CHECK(glGetError()==GL_INVALID_VALUE);
 glDeleteVertexArrays(1,&vao[0]);CHECK(!glIsVertexArray(vao[0]));glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&binding);CHECK(binding==0);
 CHECK(!retained_vertex->name&&!retained_index->name);
 glBindVertexArray(vao[1]);glDeleteBuffers(1,&buffers[2]);CHECK(ctx->attribs[value].buffer==0&&ctx->attribs[value].object==nullptr);
 glDeleteVertexArrays(1,&vao[1]);glDeleteBuffers(5,buffers);glDeleteProgram(program);CHECK(glGetError()==GL_NO_ERROR);
 std::fprintf(out,"PASS VAO switching/global constants/deferred buffer deletion/name reuse/GPU pixels\n");return 0;
}
static int shader_growth_test(FILE* out){
 PS4GLContext* owner=ps4glCurrentContext();
 auto* test=static_cast<PS4GLContext*>(calloc(1,sizeof(PS4GLContext)));CHECK(test);
 CHECK(ps4glInit(test,16,16));ps4glMakeCurrent(test);test->compile_source=owner->compile_source;
 constexpr unsigned required=4096;
 GLuint names[required];
 names[0]=glCreateShader(GL_VERTEX_SHADER);CHECK(names[0]);
 const char* source="#version 300 es\nvoid main(){gl_Position=vec4(0,0,0,1);}";
 glShaderSource(names[0],1,&source,nullptr);glCompileShader(names[0]);
 GLint value=0;glGetShaderiv(names[0],GL_COMPILE_STATUS,&value);CHECK(value==1);
 GLuint program=glCreateProgram();CHECK(program);glAttachShader(program,names[0]);glDeleteShader(names[0]);
 // Preserve a compiled attached shader while program metadata crosses the old
 // 128-slot ceiling. No fake native pipelines are installed for this fixture.
 GLuint extra_programs[511];
 for(unsigned i=0;i<511;++i){extra_programs[i]=glCreateProgram();CHECK(extra_programs[i]);}
 CHECK(test->program_capacity>=512&&glIsProgram(program));
 for(GLuint p:extra_programs)glDeleteProgram(p);

 for(unsigned i=1;i<required;++i){names[i]=glCreateShader(GL_FRAGMENT_SHADER);CHECK(names[i]&&names[i]>names[i-1]);}
 CHECK(test->shader_capacity==required);CHECK(glGetError()==GL_NO_ERROR);
 CHECK(glCreateShader(GL_VERTEX_SHADER)==0);CHECK(glGetError()==GL_OUT_OF_MEMORY);
 CHECK(glIsShader(names[0]));glGetShaderiv(names[0],GL_DELETE_STATUS,&value);CHECK(value==1);
 glGetShaderiv(names[0],GL_COMPILE_STATUS,&value);CHECK(value==1);
 char retained[128];glGetShaderSource(names[0],sizeof(retained),nullptr,retained);CHECK(!strcmp(retained,source));
 glDetachShader(program,names[0]);CHECK(!glIsShader(names[0]));
 GLuint replacement=glCreateShader(GL_VERTEX_SHADER);CHECK(replacement>names[required-1]);
 CHECK(!glIsShader(names[0]));CHECK(glIsShader(names[required-1]));
 glDeleteShader(replacement);glDeleteProgram(program);CHECK(glGetError()==GL_NO_ERROR);
 ps4glDestroyShaderObjects(test);CHECK(!test->shaders&&!test->shader_capacity);
 CHECK(!glIsShader(names[required-1]));CHECK(glCreateShader(GL_VERTEX_SHADER)>replacement);
 ps4glDestroyShaderObjects(test);ps4glDestroyShaderObjects(test);
 free(test->programs);test->programs=nullptr;test->program_capacity=0;
 ps4glMakeCurrent(owner);free(test);
 std::fprintf(out,"PASS program table growth/512 slots/shader table growth/4096 slots/retained compilation/deferred deletion/exhaustion/reuse/teardown\n");return 0;
}
static int ubo_test(FILE* out,unsigned elements=2){
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 const unsigned block_bytes=64+16*elements,range_offset=(block_bytes+255)&~255u;
 const unsigned tail=16+4*(elements-1);
 char vs[512],fs[768];
 std::snprintf(vs,sizeof(vs),"#version 300 es\nprecision highp float;layout(location=0) in vec2 position;layout(std140) uniform Params{mat4 transform;vec4 tint[%u];} params;void main(){gl_Position=params.transform*vec4(position,0,1);}",elements);
 std::snprintf(fs,sizeof(fs),"#version 300 es\nprecision highp float;layout(std140) uniform Params{mat4 transform;vec4 tint[%u];} params;layout(std140) uniform Shade{vec4 factor;} shade;uniform vec4 bias;out vec4 result;void main(){result=params.tint[%u]*shade.factor+bias+vec4(gl_FragCoord.x*0.00001,0,0,0);}",elements,elements-1);
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);
 GLuint params=glGetUniformBlockIndex(program,"Params"),shade=glGetUniformBlockIndex(program,"Shade");CHECK(params!=GL_INVALID_INDEX&&shade!=GL_INVALID_INDEX&&params!=shade);
 CHECK(glGetUniformBlockIndex(program,"missing")==GL_INVALID_INDEX);CHECK(glGetUniformLocation(program,"Params.tint")==-1);
 GLint value=0;glGetProgramiv(program,GL_ACTIVE_UNIFORM_BLOCKS,&value);CHECK(value==2);
 glGetActiveUniformBlockiv(program,params,GL_UNIFORM_BLOCK_DATA_SIZE,&value);CHECK(value==(GLint)block_bytes);
 glGetActiveUniformBlockiv(program,params,GL_UNIFORM_BLOCK_REFERENCED_BY_VERTEX_SHADER,&value);CHECK(value==1);
 glGetActiveUniformBlockiv(program,params,GL_UNIFORM_BLOCK_REFERENCED_BY_FRAGMENT_SHADER,&value);CHECK(value==1);
 glGetActiveUniformBlockiv(program,params,GL_UNIFORM_BLOCK_BINDING,&value);CHECK(value==0);
 char name[4]={};GLsizei length=0;glGetActiveUniformBlockName(program,params,sizeof(name),&length,name);CHECK(length==3&&!strcmp(name,"Par"));
 const char* member_names[]={"Params.transform","Params.tint[0]","Shade.factor","bias","ps4gl_fragcoord_y"};GLuint member_indices[5];glGetUniformIndices(program,5,member_names,member_indices);
 CHECK(member_indices[4]==GL_INVALID_INDEX);glGetProgramiv(program,GL_ACTIVE_UNIFORMS,&value);CHECK(value==4);
 CHECK(ps4glCurrentContext()->programs[program-1].uniform_count==5);
 GLint metadata_types[4];glGetActiveUniformsiv(program,4,member_indices,GL_UNIFORM_TYPE,metadata_types);CHECK(metadata_types[0]==GL_FLOAT_MAT4&&metadata_types[1]==GL_FLOAT_VEC4&&metadata_types[2]==GL_FLOAT_VEC4&&metadata_types[3]==GL_FLOAT_VEC4);
 glGetActiveUniformBlockiv(program,shade,GL_UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES,&value);CHECK(value==(GLint)member_indices[2]);
 GLint matrix_stride[4];glGetActiveUniformsiv(program,4,member_indices,GL_UNIFORM_MATRIX_STRIDE,matrix_stride);CHECK(matrix_stride[0]==16&&matrix_stride[1]==0&&matrix_stride[2]==0&&matrix_stride[3]==-1);
 glGetActiveUniformsiv(program,1,&member_indices[3],GL_UNIFORM_OFFSET,&value);CHECK(value==-1);
 glGetActiveUniformsiv(program,1,&member_indices[3],GL_UNIFORM_ARRAY_STRIDE,&value);CHECK(value==-1);
 glGetActiveUniformsiv(program,1,&member_indices[3],GL_UNIFORM_BLOCK_INDEX,&value);CHECK(value==-1);
 GLint members[2];glGetActiveUniformBlockiv(program,params,GL_UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES,members);CHECK(members[0]==(GLint)member_indices[0]&&members[1]==(GLint)member_indices[1]);
 glUniformBlockBinding(program,params,3);glUniformBlockBinding(program,shade,5);
 glUniform4f(glGetUniformLocation(program,"bias"),0,0,0,0);
 GLuint vao,buffers[3];glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(3,buffers);
 const float positions[]={-1,-1,1,-1,0,1};glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 float data[4096]={};for(unsigned base:{0u,range_offset/4}){for(int i=0;i<4;++i)data[base+i*5]=1;data[base+tail+3]=1;}data[tail+1]=1;data[range_offset/4+tail]=1;
 glBindBuffer(GL_UNIFORM_BUFFER,buffers[1]);glBufferData(GL_UNIFORM_BUFFER,sizeof(data),data,GL_DYNAMIC_DRAW);
 glBindBufferRange(GL_UNIFORM_BUFFER,3,buffers[1],range_offset,block_bytes);
 glBindBuffer(GL_UNIFORM_BUFFER,buffers[2]);const float white[]={1,1,1,1};glBufferData(GL_UNIFORM_BUFFER,16,white,GL_STATIC_DRAW);glBindBufferBase(GL_UNIFORM_BUFFER,5,buffers[2]);
 glGetIntegeri_v(GL_UNIFORM_BUFFER_START,3,&value);CHECK(value==(GLint)range_offset);glGetIntegeri_v(GL_UNIFORM_BUFFER_SIZE,3,&value);CHECK(value==(GLint)block_bytes);
 glBindBufferRange(GL_UNIFORM_BUFFER,3,buffers[1],1,block_bytes);CHECK(glGetError()==GL_INVALID_VALUE);glGetIntegeri_v(GL_UNIFORM_BUFFER_START,3,&value);CHECK(value==(GLint)range_offset);
 auto draw=[&](){glViewport(0,0,16,16);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);};
 auto sample=[&](int red,int green){unsigned char pixel[4]={};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);std::fprintf(out,"UBO PIXEL rgba=%u,%u,%u,%u expected=%d,%d,0,255\n",pixel[0],pixel[1],pixel[2],pixel[3],red,green);return glGetError()==GL_NO_ERROR&&pixel[0]==red&&pixel[1]==green&&pixel[2]==0&&pixel[3]==255&&!cordial_gl_present();};
 draw();CHECK(glGetError()==GL_NO_ERROR);
 // Mutate the source before readback: the recorded draw must retain red.
 glBindBuffer(GL_UNIFORM_BUFFER,buffers[1]);glBufferSubData(GL_UNIFORM_BUFFER,range_offset,block_bytes,data);CHECK(sample(255,0));
 draw();CHECK(sample(0,255));
 auto short_matrix=[&](){draw();unsigned char pixel[4]={};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);return glGetError()==GL_NO_ERROR&&pixel[0]==0&&pixel[1]==0&&pixel[2]==255&&pixel[3]==255&&!cordial_gl_present();};
 glBindBufferRange(GL_UNIFORM_BUFFER,3,buffers[1],0,16);CHECK(short_matrix());
 glBindBufferRange(GL_UNIFORM_BUFFER,3,buffers[1],(GLintptr(1)<<33),block_bytes);int64_t wide=0;glGetInteger64i_v(GL_UNIFORM_BUFFER_START,3,&wide);CHECK(wide==(int64_t(1)<<33));glGetIntegeri_v(GL_UNIFORM_BUFFER_START,3,&value);CHECK(value==INT32_MAX);draw();CHECK(glGetError()==GL_INVALID_OPERATION);
 glBindBufferBase(GL_UNIFORM_BUFFER,3,buffers[1]);glGetInteger64i_v(GL_UNIFORM_BUFFER_SIZE,3,&wide);CHECK(wide==0);glBufferData(GL_UNIFORM_BUFFER,16,data,GL_DYNAMIC_DRAW);CHECK(short_matrix());
 glBufferData(GL_UNIFORM_BUFFER,block_bytes,data,GL_DYNAMIC_DRAW);draw();CHECK(sample(0,255));
 glDeleteBuffers(1,&buffers[1]);glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING,3,&value);CHECK(value==0);draw();CHECK(glGetError()==GL_INVALID_OPERATION);
 glDeleteVertexArrays(1,&vao);glDeleteBuffers(3,buffers);glDeleteProgram(program);CHECK(glGetError()==GL_NO_ERROR);
 std::fprintf(out,"UBO array_elements=%u bytes=%u\n",elements,block_bytes);
 std::fprintf(out,"PASS std140 UBO matrix/array/shared stages/range/default uniform/snapshot/deletion/GPU pixels\n");return 0;
}
static int six_ubo_test(FILE* out){
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;layout(std140) uniform V0{vec4 v0;};layout(std140) uniform V1{vec4 v1;};layout(std140) uniform V2{vec4 v2;};void main(){gl_Position=vec4(position+v0.xy+v1.xy+v2.xy,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;layout(std140) uniform F0{vec4 f0;};layout(std140) uniform F1{vec4 f1;};layout(std140) uniform F2{vec4 f2;};out vec4 result;void main(){result=f0+f1+f2;}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);
 GLint blocks=0;glGetProgramiv(program,GL_ACTIVE_UNIFORM_BLOCKS,&blocks);CHECK(blocks==6);
 GLuint buffers[7],vao;glGenBuffers(7,buffers);glGenVertexArrays(1,&vao);glBindVertexArray(vao);
 float positions[]={-1,-1,3,-1,-1,3};glBindBuffer(GL_ARRAY_BUFFER,buffers[6]);glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);
 glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 for(unsigned i=0;i<6;++i){char name[8];std::snprintf(name,sizeof(name),"%c%u",i<3?'V':'F',i%3);GLuint block=glGetUniformBlockIndex(program,name);CHECK(block!=GL_INVALID_INDEX);glUniformBlockBinding(program,block,i);float data[4]={i<3?0.f:(1.f/3.f),0,0,i<3?0.f:(1.f/3.f)};glBindBuffer(GL_UNIFORM_BUFFER,buffers[i]);glBufferData(GL_UNIFORM_BUFFER,sizeof(data),data,GL_DYNAMIC_DRAW);glBindBufferBase(GL_UNIFORM_BUFFER,i,buffers[i]);}
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 auto draw=[&](unsigned red,unsigned green){unsigned char pixel[4]{};glViewport(0,0,16,16);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);return glGetError()==GL_NO_ERROR&&abs(int(pixel[0])-int(red))<=1&&abs(int(pixel[1])-int(green))<=1&&pixel[2]==0&&pixel[3]==255&&!cordial_gl_present();};
 CHECK(draw(255,0));
 for(unsigned i=0;i<6;++i){float changed[4]={i<3?8.f:0.f,i<3?0.f:(1.f/3.f),0,i<3?0.f:(1.f/3.f)};glBindBuffer(GL_UNIFORM_BUFFER,buffers[i]);glBufferSubData(GL_UNIFORM_BUFFER,0,sizeof(changed),changed);CHECK(draw(i<3?0:170,i<3?0:85));float original[4]={i<3?0.f:(1.f/3.f),0,0,i<3?0.f:(1.f/3.f)};glBufferSubData(GL_UNIFORM_BUFFER,0,sizeof(original),original);CHECK(draw(255,0));}
 glDeleteVertexArrays(1,&vao);glDeleteBuffers(7,buffers);glDeleteProgram(program);CHECK(glGetError()==GL_NO_ERROR);
 std::fprintf(out,"PASS six distinct UBOs across stages and independent GPU contributions\n");return 0;
}
static int ubo_types_test(FILE* out){
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 const char* block="layout(std140) uniform Types{highp vec3 v;float f;ivec2 si;uvec2 ui;int ia[2];uint ua[2];vec2 fa[2];ivec3 s3;int scalar;uvec3 u3;uint us;ivec4 s4;uvec4 u4;} data;";
 char vs[2048],fs[4096];
 std::snprintf(vs,sizeof(vs),"#version 300 es\nprecision highp float;precision highp int;layout(location=0) in vec2 position;%s void main(){gl_Position=vec4(position*data.f,0,1);}",block);
 std::snprintf(fs,sizeof(fs),"#version 300 es\nprecision highp float;precision highp int;%s out vec4 result;void main(){bool ok=all(equal(data.v,vec3(0.25,0.5,0.75)))&&data.f==1.0&&all(equal(data.si,ivec2(-7,16777217)))&&all(equal(data.ui,uvec2(4294967295u,2147483648u)))&&data.ia[0]==(-2147483647-1)&&data.ia[1]==16777217&&data.ua[0]==4294967295u&&data.ua[1]==16777217u&&all(equal(data.fa[0],vec2(0.25,0.5)))&&all(equal(data.fa[1],vec2(0.75,1)))&&all(equal(data.s3,ivec3(-1,-128,-32768)))&&data.scalar==-7&&all(equal(data.u3,uvec3(1u,65535u,2147483648u)))&&data.us==4294967295u&&all(equal(data.s4,ivec4((-2147483647-1),2147483647,16777217,-16777217)))&&all(equal(data.u4,uvec4(0u,4294967295u,16777217u,2147483648u)));result=ok?vec4(0,1,0,1):vec4(1,0,0,1);}",block);
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);
 GLuint block_index=glGetUniformBlockIndex(program,"Types");CHECK(block_index!=GL_INVALID_INDEX);GLint size=0;glGetActiveUniformBlockiv(program,block_index,GL_UNIFORM_BLOCK_DATA_SIZE,&size);CHECK(size==192);
 GLuint vao,buffers[2];glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(2,buffers);
 const float positions[]={-1,-1,1,-1,0,1};glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 // Independent std140 offsets: vec3's fourth word belongs to the next scalar;
 // scalar/vec2 array elements each occupy a 16-byte slot, with padding poisoned.
 uint32_t words[48];for(auto& w:words)w=0xa5a5a5a5;
 const float v[]={.25f,.5f,.75f,1.f};std::memcpy(words,v,16);
 words[4]=uint32_t(-7);words[5]=16777217;words[6]=0xffffffffu;words[7]=0x80000000u;
 words[8]=0x80000000u;words[12]=16777217;words[16]=0xffffffffu;words[20]=16777217;
 std::memcpy(words+24,v,8);std::memcpy(words+28,v+2,8);
 words[32]=uint32_t(-1);words[33]=uint32_t(-128);words[34]=uint32_t(-32768);words[35]=uint32_t(-7);
 words[36]=1;words[37]=65535;words[38]=0x80000000u;words[39]=0xffffffffu;
 words[40]=0x80000000u;words[41]=0x7fffffffu;words[42]=16777217;words[43]=uint32_t(-16777217);
 words[44]=0;words[45]=0xffffffffu;words[46]=16777217;words[47]=0x80000000u;
 const char* names[]={"Types.v","Types.f","Types.si","Types.ui","Types.ia[0]","Types.ua[0]","Types.fa[0]","Types.s3","Types.scalar","Types.u3","Types.us","Types.s4","Types.u4"};
 const GLint expected_offsets[]={0,12,16,24,32,64,96,128,140,144,156,160,176};
 const GLint expected_types[]={GL_FLOAT_VEC3,GL_FLOAT,GL_INT_VEC2,GL_UNSIGNED_INT_VEC2,GL_INT,GL_UNSIGNED_INT,GL_FLOAT_VEC2,GL_INT_VEC3,GL_INT,GL_UNSIGNED_INT_VEC3,GL_UNSIGNED_INT,GL_INT_VEC4,GL_UNSIGNED_INT_VEC4};
 const unsigned widths[]={12,4,8,8,4,4,8,12,4,12,4,16,16};
 GLuint indices[13];GLint offsets[13],strides[13],sizes[13],types[13],blocks[13];
 glGetUniformIndices(program,13,names,indices);glGetActiveUniformsiv(program,13,indices,GL_UNIFORM_OFFSET,offsets);
 glGetActiveUniformsiv(program,13,indices,GL_UNIFORM_ARRAY_STRIDE,strides);glGetActiveUniformsiv(program,13,indices,GL_UNIFORM_SIZE,sizes);
 glGetActiveUniformsiv(program,13,indices,GL_UNIFORM_TYPE,types);glGetActiveUniformsiv(program,13,indices,GL_UNIFORM_BLOCK_INDEX,blocks);
 GLint active=0;glGetProgramiv(program,GL_ACTIVE_UNIFORMS,&active);CHECK(active==13);glGetProgramiv(program,GL_ACTIVE_UNIFORM_MAX_LENGTH,&active);CHECK(active==13);
 GLint row_major[13],name_lengths[13];glGetActiveUniformsiv(program,13,indices,GL_UNIFORM_IS_ROW_MAJOR,row_major);glGetActiveUniformsiv(program,13,indices,GL_UNIFORM_NAME_LENGTH,name_lengths);
 for(int i=0;i<13;++i)CHECK(row_major[i]==0&&name_lengths[i]==(GLint)strlen(names[i])+1);
 GLint listed[13];glGetActiveUniformBlockiv(program,block_index,GL_UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES,listed);
 unsigned char reflected[192];std::memset(reflected,0xa5,sizeof(reflected));
 for(int i=0;i<13;++i){bool array=i>=4&&i<=6;
  CHECK(indices[i]<13&&listed[i]==(GLint)indices[i]&&offsets[i]==expected_offsets[i]&&types[i]==expected_types[i]&&blocks[i]==(GLint)block_index&&sizes[i]==(array?2:1)&&strides[i]==(array?16:0));
  char actual[68];GLsizei length=0;GLint count=0;GLenum type=0;glGetActiveUniform(program,indices[i],sizeof(actual),&length,&count,&type,actual);
  CHECK(!strcmp(actual,names[i])&&length==(GLsizei)strlen(names[i])&&count==sizes[i]&&type==(GLenum)types[i]);
  for(int j=0;j<sizes[i];++j)std::memcpy(reflected+offsets[i]+j*strides[i],reinterpret_cast<unsigned char*>(words)+expected_offsets[i]+j*(array?16:0),widths[i]);
 }
 CHECK(!std::memcmp(reflected,words,sizeof(words)));std::memcpy(words,reflected,sizeof(words));
 const char* aliases[]={"Types.ia","missing","ps4gl_fragcoord_y"};GLuint aliases_index[3];glGetUniformIndices(program,3,aliases,aliases_index);CHECK(aliases_index[0]==indices[4]&&aliases_index[1]==GL_INVALID_INDEX&&aliases_index[2]==GL_INVALID_INDEX);
 GLuint invalid[]={indices[0],GL_INVALID_INDEX};GLint untouched[]={71,72};glGetActiveUniformsiv(program,2,invalid,GL_UNIFORM_OFFSET,untouched);CHECK(glGetError()==GL_INVALID_VALUE&&untouched[0]==71&&untouched[1]==72);
 glGetActiveUniformsiv(program,1,indices,0,untouched);CHECK(glGetError()==GL_INVALID_ENUM&&untouched[0]==71);
 char tiny[4]={};GLsizei length=0;GLint count=0;GLenum type=0;glGetActiveUniform(program,indices[4],sizeof(tiny),&length,&count,&type,tiny);CHECK(!strcmp(tiny,"Typ")&&length==3&&count==2&&type==GL_INT);
 glGetActiveUniform(program,indices[4],0,&length,&count,&type,nullptr);CHECK(length==0&&count==2&&glGetError()==GL_NO_ERROR);
 std::fprintf(out,"PASS uniform indices/types/offsets/strides/names/atomic query errors/reflection-packed buffer\n");
 glBindBuffer(GL_UNIFORM_BUFFER,buffers[1]);glBufferData(GL_UNIFORM_BUFFER,sizeof(words),words,GL_DYNAMIC_DRAW);glBindBufferBase(GL_UNIFORM_BUFFER,0,buffers[1]);
 const int fields[]={0,1,2,3,4,5,6,7,8,12,16,20,24,25,28,29,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47};
 for(int trial=-1;trial<33;++trial){
  uint32_t mutated[48];std::memcpy(mutated,words,sizeof(words));if(trial>=0&&trial<32)mutated[fields[trial]]^=1u;
  glBufferSubData(GL_UNIFORM_BUFFER,0,sizeof(mutated),mutated);
  glViewport(0,0,16,16);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==GL_NO_ERROR);
  unsigned char pixel[4]={};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);bool bad=trial>=0&&trial<32;
  std::fprintf(out,"UBO TYPES trial=%d rgba=%u,%u,%u,%u\n",trial,pixel[0],pixel[1],pixel[2],pixel[3]);
  CHECK(glGetError()==GL_NO_ERROR&&pixel[0]==(bad?255:0)&&pixel[1]==(bad?0:255)&&pixel[2]==0&&pixel[3]==255);CHECK(!cordial_gl_present());
 }
 glDeleteVertexArrays(1,&vao);glDeleteBuffers(2,buffers);glDeleteProgram(program);CHECK(glGetError()==GL_NO_ERROR);
 std::fprintf(out,"PASS UBO scalar/vector signed/unsigned exact bits/vec3 tail/array strides/32 corruption controls/GPU pixels\n");return 0;
}
static int sampler_test(FILE* out,bool variants=false){
 auto* cache_ctx=ps4glCurrentContext();auto old_variants=cache_ctx->texture_sampler_variants;
 auto old_timing=cache_ctx->timing;cache_ctx->texture_sampler_variants=variants;cache_ctx->timing.enabled=1;
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 const char* vertex="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* fragment="#version 300 es\nprecision highp float;uniform sampler2D first;uniform sampler2D second;uniform float coord;layout(location=0) out vec4 result;void main(){result=vec4(texture(first,vec2(coord,0.5)).r,texture(second,vec2(coord,0.5)).g,0,1);}";
 GLuint program=compile_program(out,vertex,fragment);CHECK(program);glUseProgram(program);
 GLuint vao,buffer,texture,samplers[2];glGenVertexArrays(1,&vao);glBindVertexArray(vao);
 glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);const float vertices[]={-1,-1,3,-1,-1,3};
 glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 glGenTextures(1,&texture);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texture);
 const unsigned char texels[]={255,0,0,255,0,255,0,255};glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,2,1,0,GL_RGBA,GL_UNSIGNED_BYTE,texels);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
 glActiveTexture(GL_TEXTURE0+1);glBindTexture(GL_TEXTURE_2D,texture);
 glUniform1i(glGetUniformLocation(program,"first"),0);glUniform1i(glGetUniformLocation(program,"second"),1);
 GLint coord=glGetUniformLocation(program,"coord");CHECK(coord>=0);
 glGenSamplers(2,samplers);CHECK(glIsSampler(samplers[0])&&glIsSampler(samplers[1])&&!glIsSampler(0));
 GLint value=0;GLfloat fvalue=0;
 glGetSamplerParameteriv(samplers[0],GL_TEXTURE_MIN_FILTER,&value);CHECK(value==GL_NEAREST_MIPMAP_LINEAR);
 glGetSamplerParameterfv(samplers[0],GL_TEXTURE_MAG_FILTER,&fvalue);CHECK(fvalue==GL_LINEAR);
 for(unsigned i=0;i<2;++i){
  glSamplerParameteri(samplers[i],GL_TEXTURE_MIN_FILTER,GL_NEAREST);
  const GLint nearest=GL_NEAREST;glSamplerParameteriv(samplers[i],GL_TEXTURE_MAG_FILTER,&nearest);
 }
 glSamplerParameterf(samplers[1],GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
 glBindSampler(0,samplers[0]);glBindSampler(1,samplers[1]);
 glGetIntegerv(GL_SAMPLER_BINDING,&value);CHECK(value==(GLint)samplers[1]);
 glBindSampler(PS4GL_TEXTURE_UNITS,samplers[0]);CHECK(glGetError()==GL_INVALID_VALUE);
 glBindSampler(1,PS4GL_SAMPLER_OBJECTS+1);CHECK(glGetError()==GL_INVALID_OPERATION);
 glSamplerParameteri(samplers[1],GL_TEXTURE_WRAP_S,GL_LINEAR);CHECK(glGetError()==GL_INVALID_ENUM);
 glGetSamplerParameteriv(samplers[1],GL_TEXTURE_WRAP_S,&value);CHECK(value==GL_CLAMP_TO_EDGE);
 glGetSamplerParameteriv(0,GL_TEXTURE_WRAP_S,&value);CHECK(glGetError()==GL_INVALID_OPERATION&&value==GL_CLAMP_TO_EDGE);
 glSamplerParameteri(samplers[0],0x813a,0);CHECK(glGetError()==GL_INVALID_ENUM); // unsupported MIN_LOD
 // Incomplete mip sampling and framebuffer feedback remain errors with an override.
 glSamplerParameteri(samplers[0],GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_LINEAR);
 glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==GL_INVALID_OPERATION);
 glSamplerParameteri(samplers[0],GL_TEXTURE_MIN_FILTER,GL_NEAREST);
 glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,ps4glFramebufferTextureObject(ps4glCurrentContext())->name);
 glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==GL_INVALID_OPERATION);
 glBindTexture(GL_TEXTURE_2D,texture);
 // The clamp sampler differs from the texture's repeat state. Its immutable
 // snapshot must survive completion without aliasing the repeat sampler.
 glUniform1f(coord,1.25f);
 for(unsigned frame=0;frame<3;++frame){
  auto builds=cache_ctx->texture_profile_builds;
  glViewport(0,0,16,16);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);
  unsigned char pixel[4]={};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
  CHECK(glGetError()==GL_NO_ERROR&&pixel[0]==255&&pixel[1]==255&&pixel[2]==0&&pixel[3]==255);
  CHECK(!cordial_gl_present());
  if(frame)CHECK(cache_ctx->texture_profile_builds-builds==(variants?0u:1u));
 }
 const unsigned char expected[][2]={{255,255},{0,0},{0,255},{255,255},{255,0},{128,255}};
 for(unsigned mode=0;mode<6;++mode){
  glUniform1f(coord,mode==5?0.5f:1.25f);
  if(mode==1){glBindSampler(0,samplers[1]);glBindSampler(1,samplers[0]);}
  if(mode==2){glBindSampler(0,samplers[0]);glBindSampler(1,samplers[1]);glSamplerParameteri(samplers[0],GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);}
  if(mode==3)glSamplerParameteri(samplers[0],GL_TEXTURE_WRAP_S,GL_REPEAT);
  if(mode==5){glGenSamplers(1,&samplers[0]);glSamplerParameteri(samplers[0],GL_TEXTURE_MIN_FILTER,GL_NEAREST);const GLfloat linear=GL_LINEAR;glSamplerParameterfv(samplers[0],GL_TEXTURE_MAG_FILTER,&linear);glBindSampler(0,samplers[0]);}
  glViewport(0,0,16,16);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==GL_NO_ERROR);
  // Delete both bound objects BEFORE submission/readback; this draw keeps its snapshots.
  if(mode==3){glDeleteSamplers(2,samplers);CHECK(!glIsSampler(samplers[0])&&!glIsSampler(samplers[1]));glGetIntegerv(GL_SAMPLER_BINDING,&value);CHECK(value==0);glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_SAMPLER_BINDING,&value);CHECK(value==0);}
  unsigned char pixel[4]={};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==GL_NO_ERROR);
  std::fprintf(out,"SAMPLER mode=%u rgba=%u,%u,%u,%u\n",mode,pixel[0],pixel[1],pixel[2],pixel[3]);
  CHECK(std::abs(int(pixel[0])-expected[mode][0])<2&&pixel[1]==expected[mode][1]&&pixel[2]==0&&pixel[3]==255);CHECK(!cordial_gl_present());
 }
 glDeleteSamplers(1,&samplers[0]);
 // Capacity failure must not partially generate or overwrite output names.
 GLuint all[PS4GL_SAMPLER_OBJECTS];glGenSamplers(PS4GL_SAMPLER_OBJECTS,all);GLuint sentinel=0xdeadbeef;
 glGenSamplers(1,&sentinel);CHECK(glGetError()==GL_OUT_OF_MEMORY&&sentinel==0xdeadbeef);glDeleteSamplers(PS4GL_SAMPLER_OBJECTS,all);
 glDeleteTextures(1,&texture);glDeleteBuffers(1,&buffer);glBindVertexArray(0);glDeleteVertexArrays(1,&vao);glDeleteProgram(program);CHECK(glGetError()==GL_NO_ERROR);
 cache_ctx->texture_sampler_variants=old_variants;cache_ctx->timing=old_timing;
 std::fprintf(out,"PASS sampler objects two units/filter/wrap/mutation/deletion/snapshots/capacity variants=%u\n",variants);return 0;
}
static int integer_uniform_test(FILE* out){
 FILE* control=std::fopen("/app0/cordial-uniform-varying-control","r");bool varying_control=control!=nullptr;if(control)std::fclose(control);
 std::fprintf(out,"INTEGER UNIFORM varying-control=%u\n",unsigned(varying_control));
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 GLuint vao,buffer;glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);
 const float vertices[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 typedef void(*Signed)(GLint,GLsizei,const GLint*);typedef void(*Unsigned)(GLint,GLsizei,const GLuint*);
 Signed si[]={glUniform1iv,glUniform2iv,glUniform3iv,glUniform4iv};Unsigned ui[]={glUniform1uiv,glUniform2uiv,glUniform3uiv,glUniform4uiv};
 const GLint sv[]={-16777217,INT32_MIN,INT32_MAX,-7};const GLuint uv[]={16777217,0xffffffffu,0x80000000u,65535};
 for(unsigned sign=0;sign<2;++sign)for(unsigned width=1;width<=4;++width){
  char type[16],expected[256],vs[2048],fs[2048],condition[1024];
  const char* signed_literals[]={"-16777217","(-2147483647-1)","2147483647","-7"};
  const char* unsigned_literals[]={"16777217u","4294967295u","2147483648u","65535u"};
  if(width==1)std::snprintf(type,sizeof(type),"%s",sign?"int":"uint");else std::snprintf(type,sizeof(type),"%svec%u",sign?"i":"u",width);
  std::snprintf(expected,sizeof(expected),"%s(",type);
  for(unsigned c=0;c<width;++c){if(c)std::strcat(expected,",");std::strcat(expected,sign?signed_literals[c]:unsigned_literals[c]);}std::strcat(expected,")");
  if(width==1)std::snprintf(condition,sizeof(condition),"data[0]==%s&&data[1]==%s&&single==%s",expected,expected,expected);
  else std::snprintf(condition,sizeof(condition),"all(equal(data[0],%s))&&all(equal(data[1],%s))&&all(equal(single,%s))",expected,expected,expected);
  std::snprintf(vs,sizeof(vs),"#version 300 es\nprecision highp float;precision highp int;layout(location=0) in vec2 position;uniform %s data[2];uniform %s single;out vec4 color;void main(){gl_Position=vec4(position,0,1);color=(%s)?vec4(0,1,0,1):vec4(1,0,0,1);}",type,type,condition);
  std::snprintf(fs,sizeof(fs),"#version 300 es\nprecision highp float;precision highp int;uniform %s data[2];uniform %s single;in vec4 color;layout(location=0) out vec4 result;void main(){result=(%s)?color:vec4(1,0,0,1);}",type,type,condition);
  if(!varying_control){
   // Independent channels test each stage separately from the vector-select varying regression case.
   std::snprintf(vs,sizeof(vs),"#version 300 es\nprecision highp float;precision highp int;layout(location=0) in vec2 position;uniform %s data[2];uniform %s single;out vec4 color;void main(){gl_Position=vec4(position,0,1);color=vec4(0,(%s)?1.0:0.0,0,1);}",type,type,condition);
   std::snprintf(fs,sizeof(fs),"#version 300 es\nprecision highp float;precision highp int;uniform %s data[2];uniform %s single;in vec4 color;layout(location=0) out vec4 result;void main(){result=vec4((%s)?0.0:1.0,color.g,0,1);}",type,type,condition);
  }
  GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);
  GLint base=glGetUniformLocation(program,"data"),second=glGetUniformLocation(program,"data[1]"),single=glGetUniformLocation(program,"single");CHECK(base>=0&&second>=0&&single>=0);
  GLint signed_values[12];GLuint unsigned_values[12];for(unsigned i=0;i<3*width;++i){signed_values[i]=sv[i%width];unsigned_values[i]=uv[i%width];}
  for(unsigned mode=0;mode<5;++mode){
   if(mode==1){
    if(sign){si[width-1](base,2,signed_values);switch(width){case 1:glUniform1i(single,sv[0]);break;case 2:glUniform2i(single,sv[0],sv[1]);break;case 3:glUniform3i(single,sv[0],sv[1],sv[2]);break;case 4:glUniform4i(single,sv[0],sv[1],sv[2],sv[3]);break;}}
    else {ui[width-1](base,2,unsigned_values);switch(width){case 1:glUniform1ui(single,uv[0]);break;case 2:glUniform2ui(single,uv[0],uv[1]);break;case 3:glUniform3ui(single,uv[0],uv[1],uv[2]);break;case 4:glUniform4ui(single,uv[0],uv[1],uv[2],uv[3]);break;}}
    // Rejected type/width/count must preserve the previously uploaded value.
    if(sign)ui[width-1](base,1,unsigned_values);else si[width-1](base,1,signed_values);CHECK(glGetError()==GL_INVALID_OPERATION);
    glUniform4f(base,1,2,3,4);CHECK(glGetError()==GL_INVALID_OPERATION);
    if(sign)si[width%4](base,1,signed_values);else ui[width%4](base,1,unsigned_values);CHECK(glGetError()==GL_INVALID_OPERATION);
    ui[width-1](-1,1,nullptr);CHECK(glGetError()==GL_NO_ERROR);
    if(sign)si[width-1](base,-1,signed_values);else ui[width-1](base,-1,unsigned_values);CHECK(glGetError()==GL_INVALID_VALUE);
   }
   if(mode==3){ // Offset writes clip at the active array end, without touching single.
    if(sign)si[width-1](second,3,signed_values);else ui[width-1](second,3,unsigned_values);
   }
   glViewport(0,0,16,16);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==GL_NO_ERROR);
   if(mode==1){ // Update before GPU submission: preceding draw must retain old bytes.
    signed_values[0]^=1;unsigned_values[0]^=1;if(sign)si[width-1](second,1,signed_values);else ui[width-1](second,1,unsigned_values);signed_values[0]^=1;unsigned_values[0]^=1;
   }
   unsigned char pixel[4];read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==GL_NO_ERROR);bool green=mode==1||mode>=3;
   std::fprintf(out,"INTEGER UNIFORM sign=%u width=%u mode=%u rgba=%u,%u,%u,%u\n",sign,width,mode,pixel[0],pixel[1],pixel[2],pixel[3]);
   CHECK(pixel[0]==(green?0:255)&&pixel[1]==(green?255:0)&&pixel[2]==0&&pixel[3]==255);CHECK(!cordial_gl_present());
  }
  glDeleteProgram(program);
 }
 glDeleteBuffers(1,&buffer);glBindVertexArray(0);glDeleteVertexArrays(1,&vao);
 std::fprintf(out,"PASS integer uniforms signed/unsigned/scalar/vector/array/two stages/snapshot/errors\n");return 0;
}
static int integer_abs_test(FILE* out){
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 const char* vs="#version 300 es\nprecision highp float;precision highp int;layout(location=0) in vec2 position;uniform int input_value;uniform int expected;out vec4 color;void main(){gl_Position=vec4(position,0,1);color=vec4(0,abs(input_value)==expected?1.0:0.0,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;precision highp int;uniform int input_value;uniform int expected;in vec4 color;layout(location=0) out vec4 result;void main(){result=vec4(abs(input_value)==expected?0.0:1.0,color.g,0,1);}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);
 GLuint vao,buffer;glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);
 const float vertices[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 GLint input=glGetUniformLocation(program,"input_value"),expected=glGetUniformLocation(program,"expected");CHECK(input>=0&&expected>=0);
 // INT_MIN is excluded: positive abs(INT_MIN) is not representable in GLSL int.
 const GLint values[]={0,1,-1,65535,-65535,16777217,-16777217,INT32_MAX,-INT32_MAX};
 for(GLint value:values)for(unsigned bad=0;bad<2;++bad){
  GLint magnitude=value<0?-value:value;glUniform1i(input,value);glUniform1i(expected,magnitude^bad);
  glViewport(0,0,16,16);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==GL_NO_ERROR);
  unsigned char pixel[4];read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==GL_NO_ERROR);
  std::fprintf(out,"INTEGER ABS input=%d bad=%u rgba=%u,%u,%u,%u\n",value,bad,pixel[0],pixel[1],pixel[2],pixel[3]);
  CHECK(pixel[0]==(bad?255:0)&&pixel[1]==(bad?0:255)&&pixel[2]==0&&pixel[3]==255);CHECK(!cordial_gl_present());
 }
 glDeleteBuffers(1,&buffer);glBindVertexArray(0);glDeleteVertexArrays(1,&vao);glDeleteProgram(program);
 std::fprintf(out,"PASS integer abs both stages/zero/sign/extrema/one-bit controls\n");return 0;
}
static int buffer_copy_test(FILE* out){
 auto copy=reinterpret_cast<void(*)(GLenum,GLenum,GLintptr,GLintptr,GLsizeiptr)>(cordial_gl_proc("glCopyBufferSubData"));
 auto query=reinterpret_cast<void(*)(GLenum,GLenum,int64_t*)>(cordial_gl_proc("glGetBufferParameteri64v"));
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(copy&&query&&read);
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;layout(std140) uniform Color{vec4 tint;} data;layout(location=0) out vec4 result;void main(){result=data.tint;}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);glUniformBlockBinding(program,glGetUniformBlockIndex(program,"Color"),0);
 GLuint vaos[2],buffers[4];glGenVertexArrays(2,vaos);glBindVertexArray(vaos[0]);glGenBuffers(4,buffers);
 unsigned char source[128];std::memset(source,0xa5,sizeof(source));const float positions[]={-1,-1,3,-1,-1,3},green[]={0,1,0,1},red[]={1,0,0,1};const uint16_t indices[]={0,1,2};
 std::memcpy(source+3,positions,sizeof(positions));std::memcpy(source+35,indices,sizeof(indices));std::memcpy(source+65,green,16);std::memcpy(source+81,red,16);
 glBindBuffer(GL_COPY_READ_BUFFER,buffers[0]);CHECK(glIsBuffer(buffers[0]));
 const GLenum usages[]={GL_STREAM_DRAW,GL_STREAM_READ,GL_STREAM_COPY,GL_STATIC_DRAW,GL_STATIC_READ,GL_STATIC_COPY,GL_DYNAMIC_DRAW,GL_DYNAMIC_READ,GL_DYNAMIC_COPY};
 for(GLenum usage:usages){glBufferData(GL_COPY_READ_BUFFER,sizeof(source),source,usage);int64_t value=-1;query(GL_COPY_READ_BUFFER,GL_BUFFER_SIZE,&value);CHECK(value==sizeof(source));query(GL_COPY_READ_BUFFER,GL_BUFFER_USAGE,&value);CHECK(value==usage);}
 glBindBuffer(GL_ARRAY_BUFFER,buffers[1]);glBufferData(GL_ARRAY_BUFFER,sizeof(positions),nullptr,GL_STATIC_DRAW);copy(GL_COPY_READ_BUFFER,GL_ARRAY_BUFFER,3,0,sizeof(positions));
 glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,buffers[2]);glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(indices),nullptr,GL_STATIC_DRAW);copy(GL_COPY_READ_BUFFER,GL_ELEMENT_ARRAY_BUFFER,35,0,sizeof(indices));
 unsigned char guard[48];std::memset(guard,0xa5,sizeof(guard));
 glBindBuffer(GL_COPY_WRITE_BUFFER,buffers[3]);glBufferData(GL_COPY_WRITE_BUFFER,sizeof(guard),guard,GL_DYNAMIC_COPY);copy(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,65,0,16);copy(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,65,32,16);
 glBindBufferBase(GL_UNIFORM_BUFFER,0,buffers[3]);
 GLint binding=0;glBindVertexArray(vaos[1]);glGetIntegerv(GL_COPY_READ_BUFFER_BINDING,&binding);CHECK(binding==(GLint)buffers[0]);glGetIntegerv(GL_COPY_WRITE_BUFFER_BINDING,&binding);CHECK(binding==(GLint)buffers[3]);glBindVertexArray(vaos[0]);
 auto* ctx=ps4glCurrentContext();PS4GLBuffer* dest=nullptr;for(auto& b:ctx->buffers)if(b.name==buffers[3]&&!b.deleted)dest=&b;CHECK(dest);unsigned char before[48];std::memcpy(before,dest->data,48);
 copy(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,-1,0,1);CHECK(glGetError()==GL_INVALID_VALUE);
 copy(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,0,-1,1);CHECK(glGetError()==GL_INVALID_VALUE);
 copy(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,0,0,-1);CHECK(glGetError()==GL_INVALID_VALUE);
 copy(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,INT64_MAX,0,1);CHECK(glGetError()==GL_INVALID_VALUE);
 copy(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,0,INT64_MAX,INT64_MAX);CHECK(glGetError()==GL_INVALID_VALUE);
 copy(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,128,48,0);CHECK(glGetError()==GL_NO_ERROR);
 copy(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,128,0,1);CHECK(glGetError()==GL_INVALID_VALUE);
 copy(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,0,48,1);CHECK(glGetError()==GL_INVALID_VALUE);
 // Different binding points naming the same object must still reject overlap.
 copy(GL_UNIFORM_BUFFER,GL_COPY_WRITE_BUFFER,0,4,16);CHECK(glGetError()==GL_INVALID_VALUE);
 copy(GL_COPY_WRITE_BUFFER,GL_UNIFORM_BUFFER,4,0,16);CHECK(glGetError()==GL_INVALID_VALUE);
 copy(GL_COPY_WRITE_BUFFER,GL_COPY_WRITE_BUFFER,0,0,16);CHECK(glGetError()==GL_INVALID_VALUE);
 copy(GL_COPY_WRITE_BUFFER,GL_COPY_WRITE_BUFFER,0,0,0);CHECK(glGetError()==GL_NO_ERROR);
 copy(GL_TEXTURE_2D,GL_COPY_WRITE_BUFFER,0,0,1);CHECK(glGetError()==GL_INVALID_ENUM);
 CHECK(!std::memcmp(before,dest->data,48));
 for(unsigned mode=0;mode<4;++mode){
  if(mode==2){copy(GL_COPY_WRITE_BUFFER,GL_UNIFORM_BUFFER,32,0,16);CHECK(glGetError()==GL_NO_ERROR);}
  glViewport(0,0,16,16);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_SHORT,nullptr);CHECK(glGetError()==GL_NO_ERROR);
  if(mode==0)copy(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,81,0,16);
  if(mode==3){glDeleteBuffers(1,&buffers[0]);glDeleteBuffers(1,&buffers[3]);glGetIntegerv(GL_COPY_READ_BUFFER_BINDING,&binding);CHECK(binding==0);glGetIntegerv(GL_COPY_WRITE_BUFFER_BINDING,&binding);CHECK(binding==0);copy(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,0,0,0);CHECK(glGetError()==GL_INVALID_OPERATION);}
  unsigned char pixel[4];read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==GL_NO_ERROR);bool is_red=mode==1;
  std::fprintf(out,"BUFFER COPY mode=%u rgba=%u,%u,%u,%u\n",mode,pixel[0],pixel[1],pixel[2],pixel[3]);CHECK(pixel[0]==(is_red?255:0)&&pixel[1]==(is_red?0:255)&&pixel[2]==0&&pixel[3]==255);CHECK(!cordial_gl_present());
  if(mode<3)CHECK(!std::memcmp(dest->data+16,guard+16,16));
 }
 glDeleteBuffers(4,buffers);glBindVertexArray(0);glDeleteVertexArrays(2,vaos);glDeleteProgram(program);CHECK(glGetError()==GL_NO_ERROR);
 std::fprintf(out,"PASS buffer copies vertices/indices/UBO/alias/ranges/guards/snapshot/deletion\n");return 0;
}
static int map_staging_test(FILE* out){
 auto* ctx=ps4glCurrentContext();const auto timing=ctx->timing;const unsigned original=ctx->map_staging_transient;ctx->timing.enabled=1;
 ps4glClearMapStaging(ctx);const size_t direct=ps4glBufferDirectBytes();
 for(unsigned transient=0;transient<2;++transient){
  ctx->map_staging_transient=transient;ps4glClearMapStaging(ctx);
  GLuint buffers[10];glGenBuffers(10,buffers);std::vector<unsigned char> data(512*1024,0x11);
  for(unsigned i=0;i<10;++i){glBindBuffer(GL_ARRAY_BUFFER,buffers[i]);glBufferData(GL_ARRAY_BUFFER,data.size(),data.data(),GL_DYNAMIC_DRAW);}
  const auto allocations=ctx->map_staging_allocations,reuses=ctx->map_staging_reuses;
  for(unsigned round=0;round<3;++round){
   unsigned char* mapped[2];
   for(unsigned i=0;i<2;++i){glBindBuffer(GL_ARRAY_BUFFER,buffers[i]);mapped[i]=(unsigned char*)glMapBufferRange(GL_ARRAY_BUFFER,0,data.size(),GL_MAP_READ_BIT|GL_MAP_WRITE_BIT);CHECK(mapped[i]);CHECK(mapped[i][0]==(round?0x33+i:0x11)&&mapped[i][data.size()-1]==0x11);mapped[i][0]=0x33+i;}
   CHECK(mapped[0]!=mapped[1]);
   for(unsigned i=0;i<2;++i){glBindBuffer(GL_ARRAY_BUFFER,buffers[i]);CHECK(glUnmapBuffer(GL_ARRAY_BUFFER));}
  }
  CHECK(ctx->map_staging_allocations-allocations==(transient?6u:2u));CHECK(ctx->map_staging_reuses-reuses==(transient?0u:4u));
  // Reusing larger storage must not widen explicit flush bounds or leak edits.
  glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);auto* partial=(unsigned char*)glMapBufferRange(GL_ARRAY_BUFFER,64,128,GL_MAP_WRITE_BIT|GL_MAP_FLUSH_EXPLICIT_BIT);CHECK(partial);std::memset(partial,0x55,128);
  glFlushMappedBufferRange(GL_ARRAY_BUFFER,128,1);CHECK(glGetError()==GL_INVALID_VALUE);glFlushMappedBufferRange(GL_ARRAY_BUFFER,16,16);CHECK(glUnmapBuffer(GL_ARRAY_BUFFER));
  auto* check=(unsigned char*)glMapBufferRange(GL_ARRAY_BUFFER,0,data.size(),GL_MAP_READ_BIT);CHECK(check&&check[0]==0x33&&check[79]==0x11&&check[80]==0x55&&check[95]==0x55&&check[96]==0x11&&check[191]==0x11);CHECK(glUnmapBuffer(GL_ARRAY_BUFFER));
  // Ten active maps exceed the idle retention budget; none may alias.
  void* active[10];for(unsigned i=0;i<10;++i){glBindBuffer(GL_ARRAY_BUFFER,buffers[i]);active[i]=glMapBufferRange(GL_ARRAY_BUFFER,0,data.size(),GL_MAP_READ_BIT);CHECK(active[i]);for(unsigned j=0;j<i;++j)CHECK(active[i]!=active[j]);}
  for(unsigned i=0;i<10;++i){glBindBuffer(GL_ARRAY_BUFFER,buffers[i]);CHECK(glUnmapBuffer(GL_ARRAY_BUFFER));}
  CHECK(ctx->map_staging_bytes==(transient?0:PS4GL_MAP_STAGING_BUDGET));
  ps4glClearMapStaging(ctx);glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);glBufferData(GL_ARRAY_BUFFER,PS4GL_MAP_STAGING_LIMIT+1,nullptr,GL_STATIC_DRAW);
  CHECK(glMapBufferRange(GL_ARRAY_BUFFER,0,PS4GL_MAP_STAGING_LIMIT+1,GL_MAP_READ_BIT));CHECK(glUnmapBuffer(GL_ARRAY_BUFFER));CHECK(!ctx->map_staging_bytes);
  glBindBuffer(GL_ARRAY_BUFFER,0);glDeleteBuffers(10,buffers);ps4glClearMapStaging(ctx);CHECK(!ctx->map_staging_bytes&&ps4glBufferDirectBytes()==direct);CHECK(glGetError()==0);
 }
 ctx->map_staging_transient=original;ctx->timing=timing;
 std::fprintf(out,"PASS map staging on/off large-map reuse, concurrent isolation, flush bounds, retention budget and direct-memory cleanup\n");return 0;
}
static int buffer_mapping_test(FILE* out,unsigned transient){
 auto* ctx=ps4glCurrentContext();const unsigned original=ctx->map_staging_transient;ctx->map_staging_transient=transient;ps4glClearMapStaging(ctx);
 auto map=reinterpret_cast<void*(*)(GLenum,GLintptr,GLsizeiptr,GLbitfield)>(cordial_gl_proc("glMapBufferRange"));
 auto unmap=reinterpret_cast<GLboolean(*)(GLenum)>(cordial_gl_proc("glUnmapBuffer"));
 auto flush=reinterpret_cast<void(*)(GLenum,GLintptr,GLsizeiptr)>(cordial_gl_proc("glFlushMappedBufferRange"));
 auto pointer=reinterpret_cast<void(*)(GLenum,GLenum,void**)>(cordial_gl_proc("glGetBufferPointerv"));
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(map&&unmap&&flush&&pointer&&read);
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;layout(std140) uniform Color{vec4 tint;} data;layout(location=0) out vec4 result;void main(){result=data.tint;}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);glUniformBlockBinding(program,glGetUniformBlockIndex(program,"Color"),0);
 GLuint vao,buffers[4];glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(4,buffers);
 const float positions[]={-1,-1,3,-1,-1,3},green[]={0,1,0,1},red[]={1,0,0,1};const uint16_t indices[]={0,1,2};
 glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);glBufferData(GL_ARRAY_BUFFER,sizeof(positions),nullptr,GL_DYNAMIC_DRAW);
 void* mapped=map(GL_ARRAY_BUFFER,0,sizeof(positions),GL_MAP_WRITE_BIT|GL_MAP_INVALIDATE_BUFFER_BIT);CHECK(mapped);std::memcpy(mapped,positions,sizeof(positions));CHECK(unmap(GL_ARRAY_BUFFER));
 glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,buffers[1]);glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(indices),nullptr,GL_STATIC_DRAW);
 mapped=map(GL_ELEMENT_ARRAY_BUFFER,0,sizeof(indices),GL_MAP_WRITE_BIT|GL_MAP_UNSYNCHRONIZED_BIT);CHECK(mapped);std::memcpy(mapped,indices,sizeof(indices));CHECK(unmap(GL_ELEMENT_ARRAY_BUFFER));
 unsigned char initial[512];std::memset(initial,0xa5,sizeof(initial));std::memcpy(initial+256,red,16);
 glBindBuffer(GL_UNIFORM_BUFFER,buffers[2]);glBufferData(GL_UNIFORM_BUFFER,sizeof(initial),initial,GL_DYNAMIC_DRAW);glBindBufferRange(GL_UNIFORM_BUFFER,0,buffers[2],256,16);
 glBindBuffer(GL_COPY_WRITE_BUFFER,buffers[2]);glBindBuffer(GL_COPY_READ_BUFFER,buffers[0]);
 auto draw=[&](){glViewport(0,0,16,16);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_SHORT,nullptr);};
 auto sample=[&](int r,int g){unsigned char pixel[4];read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);std::fprintf(out,"BUFFER MAP rgba=%u,%u,%u,%u expected=%d,%d,0,255\n",pixel[0],pixel[1],pixel[2],pixel[3],r,g);return glGetError()==GL_NO_ERROR&&pixel[0]==r&&pixel[1]==g&&pixel[2]==0&&pixel[3]==255&&!cordial_gl_present();};
 // Query state and reject writes/copies/draws through any alias of a mapped object.
 mapped=map(GL_COPY_WRITE_BUFFER,256,16,GL_MAP_READ_BIT|GL_MAP_WRITE_BIT);CHECK(mapped&&!std::memcmp(mapped,red,16));
 void* queried=nullptr;pointer(GL_UNIFORM_BUFFER,GL_BUFFER_MAP_POINTER,&queried);CHECK(queried==mapped);
 GLint state=0;glGetBufferParameteriv(GL_UNIFORM_BUFFER,GL_BUFFER_MAPPED,&state);CHECK(state==1);glGetBufferParameteriv(GL_UNIFORM_BUFFER,GL_BUFFER_ACCESS_FLAGS,&state);CHECK(state==(GL_MAP_READ_BIT|GL_MAP_WRITE_BIT));
 int64_t wide=0;glGetBufferParameteri64v(GL_UNIFORM_BUFFER,GL_BUFFER_MAP_OFFSET,&wide);CHECK(wide==256);glGetBufferParameteri64v(GL_UNIFORM_BUFFER,GL_BUFFER_MAP_LENGTH,&wide);CHECK(wide==16);
 CHECK(!map(GL_UNIFORM_BUFFER,0,4,GL_MAP_READ_BIT));CHECK(glGetError()==GL_INVALID_OPERATION);
 glBufferSubData(GL_UNIFORM_BUFFER,256,16,green);CHECK(glGetError()==GL_INVALID_OPERATION);
 glCopyBufferSubData(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,0,0,4);CHECK(glGetError()==GL_INVALID_OPERATION);
 glCopyBufferSubData(GL_COPY_WRITE_BUFFER,GL_COPY_READ_BUFFER,0,0,4);CHECK(glGetError()==GL_INVALID_OPERATION);
 flush(GL_UNIFORM_BUFFER,0,4);CHECK(glGetError()==GL_INVALID_OPERATION);
 draw();CHECK(glGetError()==GL_INVALID_OPERATION);std::memcpy(mapped,green,16);CHECK(unmap(GL_UNIFORM_BUFFER));
 pointer(GL_COPY_WRITE_BUFFER,GL_BUFFER_MAP_POINTER,&queried);CHECK(!queried);glGetBufferParameteriv(GL_UNIFORM_BUFFER,GL_BUFFER_MAPPED,&state);CHECK(state==0);glGetBufferParameteriv(GL_UNIFORM_BUFFER,GL_BUFFER_ACCESS_FLAGS,&state);CHECK(state==0);glGetBufferParameteri64v(GL_UNIFORM_BUFFER,GL_BUFFER_MAP_OFFSET,&wide);CHECK(wide==0);glGetBufferParameteri64v(GL_UNIFORM_BUFFER,GL_BUFFER_MAP_LENGTH,&wide);CHECK(wide==0);
 draw();CHECK(glGetError()==GL_NO_ERROR);
 mapped=map(GL_UNIFORM_BUFFER,256,16,GL_MAP_WRITE_BIT);CHECK(mapped);std::memcpy(mapped,red,16);CHECK(unmap(GL_UNIFORM_BUFFER));CHECK(sample(0,255));draw();CHECK(sample(255,0));
 // Flush offsets are relative to the map (240), not the buffer origin.
 mapped=map(GL_UNIFORM_BUFFER,240,64,GL_MAP_WRITE_BIT|GL_MAP_FLUSH_EXPLICIT_BIT|GL_MAP_INVALIDATE_RANGE_BIT);CHECK(mapped);std::memcpy((unsigned char*)mapped+16,green,16);
 flush(GL_UNIFORM_BUFFER,-1,1);CHECK(glGetError()==GL_INVALID_VALUE);flush(GL_UNIFORM_BUFFER,INT64_MAX,1);CHECK(glGetError()==GL_INVALID_VALUE);flush(GL_UNIFORM_BUFFER,63,2);CHECK(glGetError()==GL_INVALID_VALUE);
 flush(GL_UNIFORM_BUFFER,64,0);CHECK(glGetError()==GL_NO_ERROR);flush(GL_UNIFORM_BUFFER,16,8);flush(GL_UNIFORM_BUFFER,24,8);CHECK(glGetError()==GL_NO_ERROR);CHECK(unmap(GL_UNIFORM_BUFFER));draw();CHECK(sample(0,255));
 mapped=map(GL_UNIFORM_BUFFER,0,512,GL_MAP_READ_BIT);CHECK(mapped);CHECK(!std::memcmp(mapped,initial,240)&&!std::memcmp((unsigned char*)mapped+304,initial+304,208)&&!std::memcmp((unsigned char*)mapped+256,green,16));CHECK(unmap(GL_UNIFORM_BUFFER));
 // Mapped vertex and index sources must each block consumption, then recover.
 for(GLenum target:{GL_ARRAY_BUFFER,GL_ELEMENT_ARRAY_BUFFER}){mapped=map(target,0,4,GL_MAP_READ_BIT);CHECK(mapped);draw();CHECK(glGetError()==GL_INVALID_OPERATION);CHECK(unmap(target));draw();CHECK(sample(0,255));}
 CHECK(!map(GL_UNIFORM_BUFFER,-1,1,GL_MAP_READ_BIT));CHECK(glGetError()==GL_INVALID_VALUE);
 CHECK(!map(GL_UNIFORM_BUFFER,0,-1,GL_MAP_READ_BIT));CHECK(glGetError()==GL_INVALID_VALUE);
 CHECK(!map(GL_UNIFORM_BUFFER,INT64_MAX,1,GL_MAP_READ_BIT));CHECK(glGetError()==GL_INVALID_VALUE);
 CHECK(!map(GL_UNIFORM_BUFFER,0,INT64_MAX,GL_MAP_READ_BIT));CHECK(glGetError()==GL_INVALID_VALUE);
 CHECK(!map(GL_UNIFORM_BUFFER,0,1,0x80000000u));CHECK(glGetError()==GL_INVALID_VALUE);
 CHECK(!map(GL_UNIFORM_BUFFER,0,0,GL_MAP_READ_BIT));CHECK(glGetError()==GL_INVALID_OPERATION);
 for(GLbitfield flags:{0,GL_MAP_FLUSH_EXPLICIT_BIT,GL_MAP_READ_BIT|GL_MAP_FLUSH_EXPLICIT_BIT,GL_MAP_READ_BIT|GL_MAP_INVALIDATE_RANGE_BIT,GL_MAP_READ_BIT|GL_MAP_INVALIDATE_BUFFER_BIT,GL_MAP_READ_BIT|GL_MAP_UNSYNCHRONIZED_BIT}){CHECK(!map(GL_UNIFORM_BUFFER,0,1,flags));CHECK(glGetError()==GL_INVALID_OPERATION);}
 CHECK(!unmap(GL_UNIFORM_BUFFER));CHECK(glGetError()==GL_INVALID_OPERATION);
 // BufferData succeeds while mapped, but invalid reinitialization leaves mapping intact.
 mapped=map(GL_UNIFORM_BUFFER,256,16,GL_MAP_WRITE_BIT);CHECK(mapped);glBufferData(GL_UNIFORM_BUFFER,-1,nullptr,GL_STATIC_DRAW);CHECK(glGetError()==GL_INVALID_VALUE);pointer(GL_UNIFORM_BUFFER,GL_BUFFER_MAP_POINTER,&queried);CHECK(queried==mapped);
 glBufferData(GL_UNIFORM_BUFFER,512,initial,GL_DYNAMIC_DRAW);pointer(GL_UNIFORM_BUFFER,GL_BUFFER_MAP_POINTER,&queried);CHECK(!queried);draw();CHECK(sample(255,0));
 // Deletion unmaps even when an inactive VAO retains the old buffer object.
 glBindBuffer(GL_ARRAY_BUFFER,buffers[3]);glBufferData(GL_ARRAY_BUFFER,sizeof(positions),nullptr,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);
 mapped=map(GL_ARRAY_BUFFER,0,sizeof(positions),GL_MAP_WRITE_BIT);CHECK(mapped);std::memcpy(mapped,positions,sizeof(positions));glBindVertexArray(0);glDeleteBuffers(1,&buffers[3]);CHECK(!glIsBuffer(buffers[3]));glBindVertexArray(vao);draw();CHECK(sample(255,0));
 draw();CHECK(glGetError()==GL_NO_ERROR);mapped=map(GL_UNIFORM_BUFFER,256,16,GL_MAP_WRITE_BIT);CHECK(mapped);std::memcpy(mapped,green,16);glDeleteBuffers(1,&buffers[2]);CHECK(sample(255,0));
 CHECK(!map(GL_COPY_WRITE_BUFFER,0,1,GL_MAP_READ_BIT));CHECK(glGetError()==GL_INVALID_OPERATION);
 glDeleteBuffers(4,buffers);glBindVertexArray(0);glDeleteVertexArrays(1,&vao);glDeleteProgram(program);CHECK(glGetError()==GL_NO_ERROR);
 ps4glClearMapStaging(ctx);ctx->map_staging_transient=original;
 std::fprintf(out,"PASS buffer mapping read/write/flush/aliases/ranges/snapshots/reinit/deletion transient=%u\n",transient);return 0;
}
static int texture_storage_test(FILE* out){
 auto* upload_ctx=ps4glCurrentContext();
 const auto retained_pool=upload_ctx->texture_upload_pool;
 const auto retained_command=upload_ctx->texture_upload_command;
 const auto retained_fence=upload_ctx->texture_upload_fence;
 CHECK(upload_ctx->texture_upload_transient||(retained_pool&&retained_command&&retained_fence));

 auto storage=reinterpret_cast<void(*)(GLenum,GLsizei,GLenum,GLsizei,GLsizei)>(cordial_gl_proc("glTexStorage2D"));
 auto get=reinterpret_cast<void(*)(GLenum,GLenum,GLint*)>(cordial_gl_proc("glGetTexParameteriv"));
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(storage&&get&&read);
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;uniform sampler2D tex;uniform float lod;uniform vec2 coord;layout(location=0) out vec4 result;void main(){result=textureLod(tex,coord,lod);}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);glUniform1i(glGetUniformLocation(program,"tex"),0);GLint lod=glGetUniformLocation(program,"lod");CHECK(lod>=0);GLint coord=glGetUniformLocation(program,"coord");CHECK(coord>=0);glUniform2f(coord,0.5f,0.5f);
 GLuint vao,buffer;glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);
 const float positions[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 glActiveTexture(GL_TEXTURE0);glPixelStorei(GL_UNPACK_ALIGNMENT,1);
 auto draw=[&](float level){glUniform1f(lod,level);glViewport(0,0,16,16);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);};
 auto sample=[&](const unsigned char* expected){unsigned char pixel[4];read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);std::fprintf(out,"TEXTURE STORAGE rgba=%u,%u,%u,%u expected=%u,%u,%u,%u\n",pixel[0],pixel[1],pixel[2],pixel[3],expected[0],expected[1],expected[2],expected[3]);return glGetError()==GL_NO_ERROR&&!std::memcmp(pixel,expected,4)&&!cordial_gl_present();};
 const GLenum formats[]={GL_R8,GL_RG8,GL_RGB8,GL_RGBA8},external[]={GL_RED,GL_RG,GL_RGB,GL_RGBA};
 const unsigned dimensions[][3]={{4,4,3},{3,5,3},{8,4,2},{1,1,1}};
 for(unsigned f=0;f<4;++f)for(const auto& dims:dimensions){
  unsigned width=dims[0],height=dims[1],levels=dims[2];GLuint texture;size_t resident=ps4glCurrentContext()->texture_bytes;glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
  GLint value=-1;get(GL_TEXTURE_2D,GL_TEXTURE_IMMUTABLE_FORMAT,&value);CHECK(value==0);get(GL_TEXTURE_2D,GL_TEXTURE_IMMUTABLE_LEVELS,&value);CHECK(value==0);
  // Replace existing mutable storage and generated mips, including their byte accounting.
  const unsigned char old[16]={};glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,2,2,0,GL_RGBA,GL_UNSIGNED_BYTE,old);glGenerateMipmap(GL_TEXTURE_2D);CHECK(glGetError()==GL_NO_ERROR);
  storage(GL_TEXTURE_2D,0,formats[f],width,height);CHECK(glGetError()==GL_INVALID_VALUE);
  storage(GL_TEXTURE_2D,20,formats[f],width,height);CHECK(glGetError()==GL_INVALID_OPERATION);
  storage(GL_TEXTURE_2D,levels,GL_RGBA,width,height);CHECK(glGetError()==GL_INVALID_ENUM);
  get(GL_TEXTURE_2D,GL_TEXTURE_IMMUTABLE_FORMAT,&value);CHECK(value==0);
  storage(GL_TEXTURE_2D,levels,formats[f],width,height);CHECK(glGetError()==GL_NO_ERROR);
  get(GL_TEXTURE_2D,GL_TEXTURE_IMMUTABLE_FORMAT,&value);CHECK(value==1);get(GL_TEXTURE_2D,GL_TEXTURE_IMMUTABLE_LEVELS,&value);CHECK(value==(GLint)levels);
  GLfloat immutable=0;glGetTexParameterfv(GL_TEXTURE_2D,GL_TEXTURE_IMMUTABLE_FORMAT,&immutable);CHECK(immutable==1.f);
  GLint filter=GL_NEAREST_MIPMAP_NEAREST;glTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,&filter);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  unsigned char colors[3][4];size_t bytes=0;unsigned w=width,h=height;
  for(unsigned level=0;level<levels;++level){
   const unsigned char color[]={static_cast<unsigned char>(31+level*71),static_cast<unsigned char>(63+level*41),static_cast<unsigned char>(95+level*23),static_cast<unsigned char>(127+level*17)};
   colors[level][0]=color[0];colors[level][1]=f>=1?color[1]:0;colors[level][2]=f>=2?color[2]:0;colors[level][3]=f==3?color[3]:255;
   unsigned char pixels[128];for(unsigned i=0;i<w*h;++i)for(unsigned c=0;c<=f;++c)pixels[i*(f+1)+c]=color[c];
   glTexSubImage2D(GL_TEXTURE_2D,level,0,0,w,h,external[f],GL_UNSIGNED_BYTE,pixels);CHECK(glGetError()==GL_NO_ERROR);bytes+=(size_t)w*h*4;w=w>1?w/2:1;h=h>1?h/2:1;
  }
  CHECK(ps4glCurrentContext()->texture_bytes==resident+bytes);
  const auto* object=ps4glTextureAtUnit(ps4glCurrentContext(),0);uint64_t revision=object->revision;
  storage(GL_TEXTURE_2D,levels,formats[f],width,height);CHECK(glGetError()==GL_INVALID_OPERATION);
  glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);CHECK(glGetError()==GL_INVALID_OPERATION);
  glCopyTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,0,0,1,1,0);CHECK(glGetError()==GL_INVALID_OPERATION);
  unsigned char compressed[8]={};glCompressedTexImage2D(GL_TEXTURE_2D,0,0x83f0,4,4,0,8,compressed);CHECK(glGetError()==GL_INVALID_OPERATION);
  glTexSubImage2D(GL_TEXTURE_2D,levels,0,0,1,1,external[f],GL_UNSIGNED_BYTE,old);CHECK(glGetError()==GL_INVALID_VALUE);
  glTexSubImage2D(GL_TEXTURE_2D,0,width,0,1,1,external[f],GL_UNSIGNED_BYTE,old);CHECK(glGetError()==GL_INVALID_VALUE);CHECK(object->revision==revision);
  for(unsigned level=0;level<levels;++level){draw(level);CHECK(sample(colors[level]));}
  // A short immutable chain remains complete; sampling beyond it clamps to its last level.
  draw(20);CHECK(sample(colors[levels-1]));
  unsigned changed=levels>1?1:0;w=width>>changed;h=height>>changed;if(!w)w=1;if(!h)h=1;
  const unsigned char replacement[]={211,77,33,201};unsigned char pixels[128],expected[4]={211,0,0,255};
  for(unsigned c=1;c<=f;++c)expected[c]=replacement[c];for(unsigned i=0;i<w*h;++i)for(unsigned c=0;c<=f;++c)pixels[i*(f+1)+c]=replacement[c];
  draw(changed);CHECK(glGetError()==GL_NO_ERROR);glTexSubImage2D(GL_TEXTURE_2D,changed,0,0,w,h,external[f],GL_UNSIGNED_BYTE,pixels);CHECK(sample(colors[changed]));draw(changed);CHECK(sample(expected));
  if(width==8){glGenerateMipmap(GL_TEXTURE_2D);CHECK(glGetError()==GL_NO_ERROR);get(GL_TEXTURE_2D,GL_TEXTURE_IMMUTABLE_LEVELS,&value);CHECK(value==2);CHECK(object->mip_count==2&&ps4glCurrentContext()->texture_bytes==resident+bytes);draw(1);CHECK(sample(colors[0]));}
  draw(0);CHECK(glGetError()==GL_NO_ERROR);glDeleteTextures(1,&texture);CHECK(sample(changed==0?expected:colors[0]));CHECK(ps4glCurrentContext()->texture_bytes==resident);
 }
 // Edge-only channels detect dropping the odd final row/column; transpose tests both axes.
 for(unsigned f=0;f<4;++f)for(unsigned transpose=0;transpose<2;++transpose)for(unsigned mode=0;mode<3;++mode){
  unsigned width=transpose?5:3,height=transpose?3:5,levels=mode==2?2:3;GLuint texture;size_t resident=ps4glCurrentContext()->texture_bytes;
  glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);unsigned char pixels[60];const unsigned rows[]={10,30,70,90,110};
  for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){unsigned a=transpose?y:x,b=transpose?x:y;const unsigned char color[]={static_cast<unsigned char>(a==2?90:0),static_cast<unsigned char>(rows[b]),static_cast<unsigned char>(b==4?255:0),100};for(unsigned c=0;c<=f;++c)pixels[(y*width+x)*(f+1)+c]=color[c];}
  if(mode){storage(GL_TEXTURE_2D,levels,formats[f],width,height);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,width,height,external[f],GL_UNSIGNED_BYTE,pixels);}
  else glTexImage2D(GL_TEXTURE_2D,0,formats[f],width,height,0,external[f],GL_UNSIGNED_BYTE,pixels);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  glGenerateMipmap(GL_TEXTURE_2D);CHECK(glGetError()==GL_NO_ERROR);
  const auto* object=ps4glTextureAtUnit(ps4glCurrentContext(),0);CHECK(object->mip_count==levels);CHECK(ps4glCurrentContext()->texture_bytes==resident+60+8+(levels==3?4:0));
  const unsigned char expected[][4]={{30,20,0,100},{30,90,85,100},{30,55,43,100}};
  for(unsigned i=0;i<(levels==3?3:2);++i){unsigned char normalized[4]={expected[i][0],0,0,255};for(unsigned c=1;c<=f;++c)normalized[c]=expected[i][c];float location=i==0?0.25f:0.75f;glUniform2f(coord,transpose?location:0.5f,transpose?0.5f:location);draw(i==2?2:1);CHECK(sample(normalized));}
  // A base replacement cannot silently replace an already generated chain.
  unsigned char zero[60]={};glTexSubImage2D(GL_TEXTURE_2D,0,0,0,width,height,external[f],GL_UNSIGNED_BYTE,zero);CHECK(glGetError()==GL_NO_ERROR);
  unsigned char retained[4]={30,0,0,255};unsigned row=levels==3?2:1;for(unsigned c=1;c<=f;++c)retained[c]=expected[row][c];draw(levels-1);CHECK(sample(retained));
  draw(levels-1);glGenerateMipmap(GL_TEXTURE_2D);CHECK(sample(retained));unsigned char cleared[4]={0,0,0,static_cast<unsigned char>(f==3?0:255)};draw(levels-1);CHECK(sample(cleared));
  glDeleteTextures(1,&texture);CHECK(ps4glCurrentContext()->texture_bytes==resident);
 }
 glUniform2f(coord,0.5f,0.5f);std::fprintf(out,"PASS NPOT generated mips odd edges/transposition/formats/mutable/immutable/short chains/regeneration snapshots\n");
 glBindTexture(GL_TEXTURE_2D,0);storage(GL_TEXTURE_2D,1,GL_RGBA8,1,1);CHECK(glGetError()==GL_INVALID_OPERATION);
 glPixelStorei(GL_UNPACK_ALIGNMENT,4);glDeleteBuffers(1,&buffer);glBindVertexArray(0);glDeleteVertexArrays(1,&vao);glDeleteProgram(program);CHECK(glGetError()==GL_NO_ERROR);
 std::fprintf(out,"PASS immutable storage formats/mip uploads/NPOT/short chains/guards/snapshots/deletion\n");if(upload_ctx->texture_upload_transient)CHECK(!upload_ctx->texture_upload_pool&&!upload_ctx->texture_upload_command&&!upload_ctx->texture_upload_fence);
 else CHECK(upload_ctx->texture_upload_pool==retained_pool&&upload_ctx->texture_upload_command==retained_command&&upload_ctx->texture_upload_fence==retained_fence);
 std::fprintf(out,"PASS texture transition recording lifetime transient=%u with mutation/mip/snapshot pixels\n",upload_ctx->texture_upload_transient);
 return 0;
}
static int vertex_gap_test(FILE* out){
 for(const char* name:{"glVertexAttrib1f","glVertexAttrib1fv","glVertexAttrib2f","glVertexAttrib3f","glVertexAttrib4f","glDrawRangeElements"})CHECK(cordial_gl_proc(name));
 auto range=reinterpret_cast<void(*)(GLenum,GLuint,GLuint,GLsizei,GLenum,const void*)>(cordial_gl_proc("glDrawRangeElements"));
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;layout(location=1) in vec4 value;uniform vec4 expected;out vec4 color;void main(){gl_Position=vec4(position,0,1);color=all(equal(value,expected))&&gl_VertexID>=2&&gl_VertexID<=4?vec4(0,1,0,1):vec4(1,0,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;in vec4 color;layout(location=0) out vec4 result;void main(){result=color;}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);GLint expected=glGetUniformLocation(program,"expected");CHECK(expected>=0);
 GLuint vaos[2],buffers[2];glGenVertexArrays(2,vaos);glGenBuffers(2,buffers);glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);
 const float vertices[]={99,99,99,99,-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);
 for(GLuint vao:vaos){glBindVertexArray(vao);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);glDisableVertexAttribArray(1);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,buffers[1]);}
 auto clear=[&](){glViewport(0,0,16,16);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);};
 auto pixel=[&](unsigned r,unsigned g,unsigned b){unsigned char p[4];read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);std::fprintf(out,"VERTEX GAP rgba=%u,%u,%u,%u expected=%u,%u,%u,255\n",p[0],p[1],p[2],p[3],r,g,b);return glGetError()==GL_NO_ERROR&&p[0]==r&&p[1]==g&&p[2]==b&&p[3]==255&&!cordial_gl_present();};
 const GLfloat values[][4]={{-0.5f,0,0,1},{0.25f,0,0,1},{-0.5f,0.25f,0,1},{-0.5f,0.25f,2,1},{-0.5f,0.25f,2,-3}};
 auto set=[&](unsigned n){switch(n){case 0:glVertexAttrib1f(1,values[n][0]);break;case 1:glVertexAttrib1fv(1,values[n]);break;case 2:glVertexAttrib2f(1,values[n][0],values[n][1]);break;case 3:glVertexAttrib3f(1,values[n][0],values[n][1],values[n][2]);break;default:glVertexAttrib4f(1,values[n][0],values[n][1],values[n][2],values[n][3]);break;}};
 const GLenum types[]={GL_UNSIGNED_BYTE,GL_UNSIGNED_SHORT,GL_UNSIGNED_INT};
 for(unsigned n=0;n<5;++n)for(unsigned t=0;t<3;++t)for(unsigned strip=0;strip<2;++strip){
  glBindVertexArray(vaos[0]);set(n);glUniform4fv(expected,1,values[n]);glBindVertexArray(vaos[1]);
  // Nonzero offset and start ensure range hints do not rebase gl_VertexID.
  unsigned char packed[16]={};unsigned width=1u<<t;for(unsigned i=0;i<3;++i){uint32_t v=i+2;std::memcpy(packed+width*(i+1),&v,width);}glBufferData(GL_ELEMENT_ARRAY_BUFFER,width*4,packed,GL_STATIC_DRAW);
  GLenum mode=strip?GL_TRIANGLE_STRIP:GL_TRIANGLES;clear();range(mode,2,4,3,types[t],(void*)(uintptr_t)width);CHECK(pixel(0,255,0));
  // The intentionally wrong constant is a GPU control, then a snapshot lifetime check.
  clear();range(mode,2,UINT32_MAX,3,types[t],(void*)(uintptr_t)width);glVertexAttrib4f(1,9,9,9,9);CHECK(pixel(0,255,0));clear();range(mode,2,4,3,types[t],(void*)(uintptr_t)width);CHECK(pixel(255,0,0));set(n);
 }
 const uint16_t indices[]={2,3,4};glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(indices),indices,GL_STATIC_DRAW);
 set(4);glUniform4fv(expected,1,values[4]);
 glVertexAttrib1f(PS4GL_MAX_ATTRIBS,1);CHECK(glGetError()==GL_INVALID_VALUE);glVertexAttrib1fv(1,nullptr);CHECK(glGetError()==GL_INVALID_VALUE);
 clear();range(GL_TRIANGLES,4,2,3,GL_UNSIGNED_SHORT,nullptr);CHECK(glGetError()==GL_INVALID_VALUE);CHECK(pixel(0,0,255));
 clear();range(GL_TRIANGLES,2,4,-1,GL_UNSIGNED_SHORT,nullptr);CHECK(glGetError()==GL_INVALID_VALUE);CHECK(pixel(0,0,255));
 clear();range(GL_TRIANGLES,3,4,3,GL_UNSIGNED_SHORT,nullptr);CHECK(glGetError()==GL_INVALID_OPERATION);CHECK(pixel(0,0,255));
 clear();range(GL_TRIANGLES,2,3,3,GL_UNSIGNED_SHORT,nullptr);CHECK(glGetError()==GL_INVALID_OPERATION);CHECK(pixel(0,0,255));
 clear();range(GL_TRIANGLES,2,4,3,GL_FLOAT,nullptr);CHECK(glGetError()==GL_INVALID_ENUM);CHECK(pixel(0,0,255));
 clear();range(0xffff,2,4,3,GL_UNSIGNED_SHORT,nullptr);CHECK(glGetError()==GL_INVALID_ENUM);CHECK(pixel(0,0,255));
 clear();range(GL_TRIANGLES,2,4,3,GL_UNSIGNED_SHORT,(void*)UINTPTR_MAX);CHECK(glGetError()==GL_INVALID_OPERATION);CHECK(pixel(0,0,255));
 clear();range(GL_TRIANGLES,2,4,4,GL_UNSIGNED_SHORT,nullptr);CHECK(glGetError()==GL_INVALID_OPERATION);CHECK(pixel(0,0,255));
 clear();range(GL_TRIANGLES,2,4,0,GL_UNSIGNED_SHORT,nullptr);CHECK(pixel(0,0,255));
 CHECK(glMapBufferRange(GL_ELEMENT_ARRAY_BUFFER,0,sizeof(indices),GL_MAP_READ_BIT));clear();range(GL_TRIANGLES,2,4,3,GL_UNSIGNED_SHORT,nullptr);CHECK(glGetError()==GL_INVALID_OPERATION);CHECK(pixel(0,0,255));CHECK(glUnmapBuffer(GL_ELEMENT_ARRAY_BUFFER));
 glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);clear();range(GL_TRIANGLES,2,4,3,GL_UNSIGNED_SHORT,nullptr);CHECK(glGetError()==GL_INVALID_OPERATION);CHECK(pixel(0,0,255));glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,buffers[1]);
 clear();range(GL_TRIANGLES,2,4,3,GL_UNSIGNED_SHORT,nullptr);CHECK(pixel(0,255,0));
 // Instance rows below the minimum vertex index must survive prefix clearing.
 GLuint instance_buffer;glGenBuffers(1,&instance_buffer);glBindBuffer(GL_ARRAY_BUFFER,instance_buffer);
 GLfloat instance_values[24];for(unsigned i=0;i<24;++i)instance_values[i]=values[4][i%4];
 glBufferData(GL_ARRAY_BUFFER,sizeof(instance_values),instance_values,GL_STATIC_DRAW);
 glVertexAttribPointer(1,4,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(1);
 auto* ctx=ps4glCurrentContext();const auto timing=ctx->timing;ctx->timing.enabled=1;
 // Poison fresh uploads to make an accidentally fetched prefix observable.
 // Inspect before pixel() completes and retires this recording's upload pages.
 static decltype(ctx->map_vertices) prefix_map;
 static unsigned char* prefix_upload;
 prefix_map=ctx->map_vertices;CHECK(prefix_map);
 ctx->map_vertices=[](PS4GLContext* c,size_t bytes,size_t vertex_bytes,GLenum type)->void*{
  void* result=prefix_map(c,bytes,vertex_bytes,type);
  prefix_upload=(unsigned char*)result;if(result)std::memset(result,0xa5,bytes);return result;
 };
 auto prefix_canary=[&](){
  if(!ctx->pack_skip_prefix_zero||ctx->pack_full_prefix)return true;
  if(!prefix_upload)return false;
  for(unsigned row=0;row<2;++row)for(unsigned byte=0;byte<8;++byte)
   if(prefix_upload[row*24+byte]!=0xa5)return false;
  return true;
 };
 auto skipped=ctx->pack_prefix_bytes;
 for(unsigned skip_zero=0;skip_zero<2;++skip_zero)for(unsigned full=0;full<2;++full)for(unsigned scalar=0;scalar<2;++scalar)for(unsigned converted=0;converted<2;++converted){
  ctx->pack_skip_prefix_zero=skip_zero;ctx->pack_full_prefix=full;ctx->pack_scalar=scalar;
  const short shorts[]={99,99,99,99,-1,-1,3,-1,-1,3};
  glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);
  glBufferData(GL_ARRAY_BUFFER,converted?sizeof(shorts):sizeof(vertices),converted?(const void*)shorts:(const void*)vertices,GL_STATIC_DRAW);
  glVertexAttribPointer(0,2,converted?GL_SHORT:GL_FLOAT,GL_FALSE,0,nullptr);
  for(unsigned divisor=1;divisor<=2;++divisor){
   glVertexAttribDivisor(1,divisor);
   clear();glDrawElementsInstanced(GL_TRIANGLES,3,GL_UNSIGNED_SHORT,nullptr,6);CHECK(prefix_canary());CHECK(pixel(0,255,0));
   clear();glDrawArraysInstanced(GL_TRIANGLES,2,3,2);CHECK(prefix_canary());CHECK(pixel(0,255,0));
  }
 }
 glDisableVertexAttribArray(1);glVertexAttrib4fv(1,values[4]);
 ctx->pack_skip_prefix_zero=1;ctx->pack_full_prefix=0;
 clear();glDrawArrays(GL_TRIANGLES,2,3);CHECK(prefix_canary());CHECK(pixel(0,255,0));
 ctx->map_vertices=prefix_map;
 CHECK(ctx->pack_prefix_bytes>skipped);ctx->pack_skip_prefix_zero=0;ctx->pack_full_prefix=0;ctx->pack_scalar=0;ctx->timing=timing;
 glDisableVertexAttribArray(1);glVertexAttribDivisor(1,0);glDeleteBuffers(1,&instance_buffer);
 std::fprintf(out,"PASS unused vertex prefix zero/untouched indexed/arrays/scalar/exact/conversion/instance rows and vertex IDs\n");
 glBindVertexArray(0);glDeleteVertexArrays(2,vaos);glDeleteBuffers(2,buffers);glDeleteProgram(program);CHECK(glGetError()==GL_NO_ERROR);
 std::fprintf(out,"PASS scalar vertex defaults/VAO constants/range indices/vertex IDs/guards/negative controls/snapshots\n");return 0;
}
static int sync_test(FILE* out){
 auto fence=reinterpret_cast<GLsync(*)(GLenum,GLbitfield)>(cordial_gl_proc("glFenceSync"));
 auto wait=reinterpret_cast<GLenum(*)(GLsync,GLbitfield,GLuint64)>(cordial_gl_proc("glClientWaitSync"));
 auto server=reinterpret_cast<void(*)(GLsync,GLbitfield,GLuint64)>(cordial_gl_proc("glWaitSync"));
 auto query=reinterpret_cast<void(*)(GLsync,GLenum,GLsizei,GLsizei*,GLint*)>(cordial_gl_proc("glGetSynciv"));
 auto destroy=reinterpret_cast<void(*)(GLsync)>(cordial_gl_proc("glDeleteSync"));
 auto is_sync=reinterpret_cast<GLboolean(*)(GLsync)>(cordial_gl_proc("glIsSync"));
 CHECK(fence&&wait&&server&&query&&destroy&&is_sync);
 auto* ctx=ps4glCurrentContext();CHECK(ctx&&ctx->finish_commands);
 unsigned presents=cordial_gl_present_count();
 glViewport(0,0,16,16);glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);CHECK(ctx->command);
 GLsync first=fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0);CHECK(first&&!ctx->command&&is_sync(first));
 unsigned char pixel[4]={};glReadPixels(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
 CHECK(glGetError()==GL_NO_ERROR&&pixel[0]==255&&pixel[1]==0&&pixel[2]==0&&pixel[3]==255);
 glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);CHECK(ctx->command);
 // Waiting on an old fence must not complete commands recorded after it.
 CHECK(wait(first,0,0)==GL_ALREADY_SIGNALED&&ctx->command);
 CHECK(wait(first,GL_SYNC_FLUSH_COMMANDS_BIT,UINT64_MAX)==GL_ALREADY_SIGNALED);
 server(first,0,GL_TIMEOUT_IGNORED);CHECK(ctx->command&&cordial_gl_present_count()==presents);
 auto owner=ctx->finish_commands;
 ctx->finish_commands=nullptr;CHECK(!fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0)&&glGetError()==GL_INVALID_OPERATION&&ctx->command);
 ctx->finish_commands=[](PS4GLContext*){return 0;};CHECK(!fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0)&&glGetError()==GL_INVALID_OPERATION);
 ctx->finish_commands=[](PS4GLContext*){return 1;};CHECK(!fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0)&&glGetError()==GL_INVALID_OPERATION&&ctx->command);
 ctx->finish_commands=owner;
 // A previously recorded GL error must not prevent valid fence work.
 CHECK(!fence(0,0));GLsync second=fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
 CHECK(second&&second!=first&&!ctx->command&&glGetError()==GL_INVALID_ENUM);
 glReadPixels(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
 CHECK(glGetError()==GL_NO_ERROR&&pixel[0]==0&&pixel[1]==255&&pixel[2]==0&&pixel[3]==255);
 CHECK(cordial_gl_present_count()==presents);
 const GLenum names[]={GL_OBJECT_TYPE,GL_SYNC_CONDITION,GL_SYNC_STATUS,GL_SYNC_FLAGS};
 const GLint expected[]={GL_SYNC_FENCE,GL_SYNC_GPU_COMMANDS_COMPLETE,GL_SIGNALED,0};
 for(unsigned i=0;i<4;++i){
  GLint values[]={-7,-9};GLsizei length=-1;query(second,names[i],2,&length,values);
  CHECK(glGetError()==GL_NO_ERROR&&length==1&&values[0]==expected[i]&&values[1]==-9);
 }
 GLint value=123;GLsizei length=456;query(second,GL_SYNC_STATUS,0,&length,&value);CHECK(length==0&&value==123);
 query(second,GL_SYNC_STATUS,1,nullptr,&value);CHECK(value==GL_SIGNALED);
 value=123;length=456;query(second,0,1,&length,&value);CHECK(glGetError()==GL_INVALID_ENUM&&value==123&&length==456);
 query(second,GL_SYNC_STATUS,-1,&length,&value);CHECK(glGetError()==GL_INVALID_VALUE&&value==123&&length==456);
 query(second,GL_SYNC_STATUS,1,&length,nullptr);CHECK(glGetError()==GL_INVALID_VALUE&&length==456);
 CHECK(!fence(GL_SYNC_GPU_COMMANDS_COMPLETE,1)&&glGetError()==GL_INVALID_VALUE);
 CHECK(wait(second,2,0)==GL_WAIT_FAILED&&glGetError()==GL_INVALID_VALUE);
 server(second,1,GL_TIMEOUT_IGNORED);CHECK(glGetError()==GL_INVALID_VALUE);
 server(second,0,0);CHECK(glGetError()==GL_INVALID_VALUE);
 CHECK(!is_sync(nullptr));destroy(nullptr);CHECK(glGetError()==GL_NO_ERROR);
 destroy(first);CHECK(!is_sync(first));CHECK(wait(first,0,0)==GL_WAIT_FAILED&&glGetError()==GL_INVALID_VALUE);
 destroy(first);CHECK(glGetError()==GL_INVALID_VALUE);
 query(first,GL_SYNC_STATUS,1,&length,&value);CHECK(glGetError()==GL_INVALID_VALUE&&value==123&&length==456);
 // Handles are context-owned and never resurrect after slot reuse or reset.
 auto* other=static_cast<PS4GLContext*>(std::calloc(1,sizeof(PS4GLContext)));CHECK(other&&ps4glInit(other,16,16));
 ps4glMakeCurrent(other);CHECK(!is_sync(second));GLsync temporary=fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0);CHECK(temporary&&temporary!=first&&temporary!=second);
 CHECK(ps4glInit(other,16,16)&&!is_sync(temporary));GLsync renewed=fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0);CHECK(renewed&&renewed!=temporary);destroy(renewed);
 ps4glMakeCurrent(ctx);std::free(other);CHECK(is_sync(second));destroy(second);
 GLsync handles[PS4GL_SYNC_OBJECTS];
 for(unsigned i=0;i<PS4GL_SYNC_OBJECTS;++i){handles[i]=fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0);CHECK(handles[i]&&handles[i]!=first&&handles[i]!=second);}
 CHECK(!fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0)&&glGetError()==GL_OUT_OF_MEMORY);
 destroy(handles[0]);GLsync replacement=fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0);CHECK(replacement&&replacement!=handles[0]&&!is_sync(handles[0]));destroy(replacement);
 for(unsigned i=1;i<PS4GL_SYNC_OBJECTS;++i)destroy(handles[i]);
 CHECK(glGetError()==GL_NO_ERROR&&!cordial_gl_present()&&cordial_gl_present_count()==presents+1);
 std::fprintf(out,"PASS sync fences raw red/green GPU pixels/old fence ordering/no implicit present/owner failures/queries/invalid handles/context reset/capacity\n");return 0;
}
static int dispatch_cache_test(FILE* out){
 auto* ctx=ps4glCurrentContext();CHECK(ctx);
 auto get_error=reinterpret_cast<GLenum(*)()>(cordial_gl_proc("glGetError"));
 auto depth=reinterpret_cast<void(*)(double)>(cordial_gl_proc("glClearDepth"));
 auto color=reinterpret_cast<void(*)(GLfloat,GLfloat,GLfloat,GLfloat)>(cordial_gl_proc("glClearColor"));
 auto clear=reinterpret_cast<void(*)(GLbitfield)>(cordial_gl_proc("glClear"));
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));
 auto string=reinterpret_cast<const unsigned char*(*)(GLenum)>(cordial_gl_proc("glGetString"));
 auto integer=reinterpret_cast<void(*)(GLenum,GLint*)>(cordial_gl_proc("glGetIntegerv"));
 CHECK(get_error&&depth&&color&&clear&&read&&string&&integer);
 unsigned char reference[4]={};
 for(unsigned pass=0;pass<4;++pass){
  const int cached=pass&1;cordial_gl_dispatch_cache(cached);
  CHECK(get_error()==GL_NO_ERROR);depth(.25);CHECK(ctx->clear_depth==.25);depth(.75);CHECK(ctx->clear_depth==.75);
  auto lookups=ctx->diagnostic_dispatch_lookups;
  ctx->error=GL_INVALID_ENUM;CHECK(get_error()==GL_INVALID_ENUM&&get_error()==GL_NO_ERROR);
  CHECK(ctx->diagnostic_dispatch_lookups-lookups==(cached?0:2));
  GLint major=0;integer(0x821B,&major);CHECK(major==3&&string(GL_VERSION));
  color(0,1,0,1);clear(GL_COLOR_BUFFER_BIT);unsigned char pixel[4]={};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
  CHECK(get_error()==GL_NO_ERROR&&pixel[0]==0&&pixel[1]==255&&pixel[2]==0&&pixel[3]==255);
  if(!pass)std::memcpy(reference,pixel,4);else CHECK(!std::memcmp(reference,pixel,4));
  CHECK(!cordial_gl_present());
 }
 // Cached code must still use the current context on every invocation.
 cordial_gl_dispatch_cache(1);
 auto* other=static_cast<PS4GLContext*>(std::calloc(1,sizeof(PS4GLContext)));CHECK(other&&ps4glInit(other,16,16));
 ctx->error=GL_INVALID_ENUM;other->error=GL_INVALID_VALUE;ps4glMakeCurrent(other);
 CHECK(get_error()==GL_INVALID_VALUE&&get_error()==GL_NO_ERROR&&ctx->error==GL_INVALID_ENUM);
 ps4glMakeCurrent(ctx);std::free(other);CHECK(get_error()==GL_INVALID_ENUM);
 cordial_gl_dispatch_cache(0);
 std::fprintf(out,"PASS dispatch cache: off/on/off/on resolution counts, mutable errors, contexts, double/float/pointer ABI and identical pixels\n");return 0;
}
static int async_sync_test(FILE* out){
 auto* ctx=ps4glCurrentContext();CHECK(ctx&&ctx->insert_sync&&ctx->wait_sync);
 CHECK(!cordial_gl_diagnostic(2));
 auto fence=reinterpret_cast<GLsync(*)(GLenum,GLbitfield)>(cordial_gl_proc("glFenceSync"));
 auto wait=reinterpret_cast<GLenum(*)(GLsync,GLbitfield,GLuint64)>(cordial_gl_proc("glClientWaitSync"));
 auto server=reinterpret_cast<void(*)(GLsync,GLbitfield,GLuint64)>(cordial_gl_proc("glWaitSync"));
 auto query=reinterpret_cast<void(*)(GLsync,GLenum,GLsizei,GLsizei*,GLint*)>(cordial_gl_proc("glGetSynciv"));
 auto destroy=reinterpret_cast<void(*)(GLsync)>(cordial_gl_proc("glDeleteSync"));
 auto delete_buffers=reinterpret_cast<void(*)(GLsizei,const GLuint*)>(cordial_gl_proc("glDeleteBuffers"));
 CHECK(fence&&wait&&server&&query&&destroy&&delete_buffers);
 ctx->timing.enabled=1;ctx->diagnostic_async_sync=1;
 GLuint buffer;glGenBuffers(1,&buffer);
 glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
 auto waits=ctx->timing.calls[PS4GL_TIME_WAIT];
 GLsync first=fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0);CHECK(first&&!ctx->command&&ctx->timing.calls[PS4GL_TIME_WAIT]==waits);
 GLint status=-7;GLsizei length=-1;query(first,GL_SYNC_STATUS,1,&length,&status);
 CHECK(glGetError()==GL_NO_ERROR&&length==1&&(status==GL_SIGNALED||status==GL_UNSIGNALED));
 ctx->diagnostic_async_sync=0; // Old pending tokens retain their semantics after mode-off.
 GLenum result=wait(first,0,5000000000ULL);CHECK(result==GL_ALREADY_SIGNALED||result==GL_CONDITION_SATISFIED);
 unsigned char pixel[4]={};glReadPixels(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==GL_NO_ERROR&&pixel[0]==255&&pixel[1]==0);
 ctx->diagnostic_async_sync=1;glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);
 GLsync second=fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0);GLsync third=fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0);CHECK(second&&third&&second!=third);
 waits=ctx->timing.calls[PS4GL_TIME_WAIT];CHECK(wait(first,0,0)==GL_ALREADY_SIGNALED&&ctx->timing.calls[PS4GL_TIME_WAIT]==waits);
 auto callback=ctx->wait_sync;ctx->wait_sync=[](PS4GLContext*,uint64_t,uint64_t){return -1;};
 status=-7;length=-9;query(third,GL_SYNC_STATUS,1,&length,&status);CHECK(glGetError()==GL_INVALID_OPERATION&&status==-7&&length==-9);
 CHECK(wait(third,0,0)==GL_WAIT_FAILED&&glGetError()==GL_INVALID_OPERATION);ctx->wait_sync=callback;
 destroy(second);auto guards=ctx->async_sync_guards;
 delete_buffers(1,&buffer);CHECK(ctx->async_sync_guards==guards+1&&glGetError()==GL_NO_ERROR);
 CHECK(wait(second,0,0)==GL_WAIT_FAILED&&glGetError()==GL_INVALID_VALUE);
 CHECK(wait(third,0,0)==GL_ALREADY_SIGNALED);
 glReadPixels(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==GL_NO_ERROR&&pixel[0]==0&&pixel[1]==255);
 glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);GLsync fourth=fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0);CHECK(fourth);
 server(fourth,0,GL_TIMEOUT_IGNORED);CHECK(glGetError()==GL_NO_ERROR&&wait(fourth,0,0)==GL_ALREADY_SIGNALED);
 glReadPixels(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==GL_NO_ERROR&&pixel[2]==255);
 destroy(first);destroy(third);destroy(fourth);ctx->diagnostic_async_sync=0;
 CHECK(!cordial_gl_present());
 std::fprintf(out,"PASS guarded async GL sync: pending tokens, old/new serials, mode-off, status/error, deletion guard, server wait and pixels\n");return 0;
}
static int finish_test(FILE* out){
 auto finish=reinterpret_cast<void(*)()>(cordial_gl_proc("glFinish"));auto flush=reinterpret_cast<void(*)()>(cordial_gl_proc("glFlush"));CHECK(finish&&flush);
 auto* ctx=ps4glCurrentContext();CHECK(ctx&&ctx->finish_commands);
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;uniform vec4 tint;layout(location=0) out vec4 result;void main(){result=tint;}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);GLint tint=glGetUniformLocation(program,"tint");CHECK(tint>=0);
 GLuint vao,buffer;glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);const GLfloat positions[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 const GLfloat colors[][4]={{1,0,0,1},{0,1,0,1},{1,1,0,1}};
 for(unsigned method=0;method<2;++method)for(unsigned n=0;n<3;++n){
  auto sync=method?flush:finish;unsigned presents=cordial_gl_present_count();sync();CHECK(glGetError()==GL_NO_ERROR&&cordial_gl_present_count()==presents&&!ctx->command);
  glViewport(0,0,16,16);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glUniform4fv(tint,1,colors[n]);glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==GL_NO_ERROR&&ctx->command&&ctx->recording.snapshot_count);
  unsigned snapshots=ctx->recording.snapshot_count;unsigned char pixel[4]={17,23,31,47},canary[4];std::memcpy(canary,pixel,4);
  // Raw PS4GL readback refuses recording. Using the bridge wrapper here would
  // hide a missing Finish implementation by submitting on our behalf.
  glReadPixels(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==GL_INVALID_OPERATION&&!std::memcmp(pixel,canary,4));
  auto owner=ctx->finish_commands;
  ctx->finish_commands=nullptr;sync();CHECK(glGetError()==GL_INVALID_OPERATION&&ctx->command);
  ctx->finish_commands=[](PS4GLContext*){return 0;};sync();CHECK(glGetError()==GL_INVALID_OPERATION&&ctx->command);
  ctx->finish_commands=owner;sync();CHECK(glGetError()==GL_NO_ERROR&&!ctx->command&&!ctx->recording.snapshot_count&&cordial_gl_frame_resources()->snapshot_count==snapshots&&cordial_gl_present_count()==presents);
  for(unsigned repeat=0;repeat<3;++repeat)sync();CHECK(glGetError()==GL_NO_ERROR&&!ctx->command&&!ctx->recording.snapshot_count&&cordial_gl_frame_resources()->snapshot_count==snapshots&&cordial_gl_present_count()==presents);
  glReadPixels(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==GL_NO_ERROR);
  std::fprintf(out,"FINISH method=%u color=%u rgba=%u,%u,%u,%u snapshots=%u\n",method,n,pixel[0],pixel[1],pixel[2],pixel[3],snapshots);
  for(unsigned c=0;c<4;++c)CHECK(pixel[c]==static_cast<unsigned char>(colors[n][c]*255));
  CHECK(!cordial_gl_present());CHECK(cordial_gl_present_count()==presents+1&&!ctx->recording.snapshot_count);
 }
 // Exercise pending submission separately from GL sync tokens. The four
 // consumers must complete before readback, presentation or recording reuse.
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 unsigned timed=ctx->timing.enabled;ctx->timing.enabled=1;
 for(unsigned route=0;route<4;++route){
  glUniform4fv(tint,1,colors[route%3]);glDrawArrays(GL_TRIANGLES,0,3);
  CHECK(glGetError()==GL_NO_ERROR&&ctx->command&&ctx->recording.snapshot_count);
  unsigned snapshots=ctx->recording.snapshot_count,presents=cordial_gl_present_count();
  auto submits=ctx->timing.calls[PS4GL_TIME_QUEUE_SUBMIT];
  auto waits=ctx->timing.calls[PS4GL_TIME_WAIT];
  CHECK(!cordial_gl_submit_pending()&&!ctx->command&&!ctx->recording.snapshot_count&&cordial_gl_frame_resources()->snapshot_count==snapshots);
  CHECK(ctx->timing.calls[PS4GL_TIME_QUEUE_SUBMIT]==submits+1&&ctx->timing.calls[PS4GL_TIME_WAIT]==waits);
  CHECK(ctx->detached_recordings==1&&!ctx->recording.snapshots&&!ctx->recording.upload_page_count);
  ps4glReleaseVertexSnapshots(ctx);CHECK(glGetError()==GL_INVALID_OPERATION);
  CHECK(cordial_gl_frame_resources()->snapshot_count==snapshots&&ctx->detached_recordings==1);
  CHECK(!cordial_gl_submit_pending()&&ctx->timing.calls[PS4GL_TIME_QUEUE_SUBMIT]==submits+1);
  unsigned char pixel[4]={};
  if(route==0){
   int poll=cordial_gl_wait_pending(0);CHECK(poll==0||poll==1);
   CHECK(!ctx->recording.snapshot_count&&cordial_gl_frame_resources()->snapshot_count==snapshots&&cordial_gl_present_count()==presents);
   CHECK(!cordial_gl_wait_pending(5000000000ULL));
   CHECK(!cordial_gl_submit_pending()&&ctx->timing.calls[PS4GL_TIME_QUEUE_SUBMIT]==submits+1);
   std::fprintf(out,"PENDING zero_timeout=%d snapshots=%u\n",poll,snapshots);
  }else if(route==1){read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);}
  else if(route==2){CHECK(!cordial_gl_present()&&!ctx->recording.snapshot_count&&cordial_gl_present_count()==presents+1);}
  else {glDrawArrays(GL_TRIANGLES,0,3);CHECK(ctx->command);glFinish();}
  CHECK(!cordial_gl_wait_pending(0)||route==2);
  glReadPixels(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==GL_NO_ERROR);
  for(unsigned c=0;c<4;++c)CHECK(pixel[c]==static_cast<unsigned char>(colors[route%3][c]*255));
  CHECK(!cordial_gl_present()&&!ctx->recording.snapshot_count);
 }
 ctx->timing.enabled=timed;
 std::fprintf(out,"PASS pending submission: no initial wait, idempotent enqueue, retained snapshots, poll, readback, present and resume\n");
 glDeleteBuffers(1,&buffer);glBindVertexArray(0);glDeleteVertexArrays(1,&vao);glDeleteProgram(program);CHECK(glGetError()==GL_NO_ERROR);
 std::fprintf(out,"PASS Finish/Flush raw GPU readback/idle/repeat/no presentation/snapshot lifetime/missing owner/failure recovery\n");return 0;
}
static void* retired_upload_address;
// Eighteen distinct revisions of a real 16MiB texture exceed the 256MiB
// recording budget. Each stripe must survive retirement of earlier uploads.
static int upload_rollover_test(FILE* out){
 auto* ctx=ps4glCurrentContext();CHECK(ctx);CHECK(!cordial_gl_present());
 GLuint original=ctx->framebuffer;unsigned presents=cordial_gl_present_count(),rollovers=ctx->upload_rollovers;
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;uniform float depth;void main(){gl_Position=vec4(position,depth,1);}";
 const char* fs="#version 300 es\nprecision highp float;uniform sampler2D source;layout(location=0) out vec4 result;void main(){result=texture(source,vec2(0.5/2048.0));}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);
 GLint depth=glGetUniformLocation(program,"depth");CHECK(depth>=0);glUniform1i(glGetUniformLocation(program,"source"),0);
 GLuint vao,buffer;glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);
 const GLfloat positions[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 GLuint textures[2],fbo,ds;glGenTextures(2,textures);glActiveTexture(GL_TEXTURE0);
 glBindTexture(GL_TEXTURE_2D,textures[0]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,32,4,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,textures[0],0);
 glGenRenderbuffers(1,&ds);glBindRenderbuffer(GL_RENDERBUFFER,ds);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH24_STENCIL8,32,4);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,ds);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,ds);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 glBindTexture(GL_TEXTURE_2D,textures[1]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,2048,2048,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
 glViewport(0,0,32,4);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);glDisable(GL_SCISSOR_TEST);glColorMask(1,1,1,1);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glDepthMask(1);glEnable(GL_STENCIL_TEST);glStencilMask(255);glStencilFunc(GL_ALWAYS,7,255);glStencilOp(GL_KEEP,GL_KEEP,GL_REPLACE);
 glClearColor(0,0,1,1);glClearDepth(1);glClearStencil(0);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);glUniform1f(depth,-.5f);glEnable(GL_SCISSOR_TEST);
 for(unsigned i=0;i<18;++i){
  unsigned char pixel[4]={(unsigned char)(i+1),0,0,255};glTexSubImage2D(GL_TEXTURE_2D,0,0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);glScissor(i,0,1,4);glDrawArrays(GL_TRIANGLES,0,3);
  CHECK(glGetError()==GL_NO_ERROR&&ctx->recording.snapshot_bytes<=PS4GL_UPLOAD_BUDGET&&cordial_gl_present_count()==presents);
 }
 CHECK(ctx->upload_rollovers>rollovers);
 // Farther fragments must still fail depth after the automatic continuation.
 unsigned char pixel[4]={0,255,0,255};glTexSubImage2D(GL_TEXTURE_2D,0,0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
 glScissor(0,0,32,4);glStencilFunc(GL_EQUAL,7,255);glStencilOp(GL_KEEP,GL_KEEP,GL_KEEP);glUniform1f(depth,.5f);glDrawArrays(GL_TRIANGLES,0,3);glFinish();CHECK(glGetError()==GL_NO_ERROR);
 unsigned char pixels[32*4*4];glReadPixels(0,0,32,4,GL_RGBA,GL_UNSIGNED_BYTE,pixels);CHECK(glGetError()==GL_NO_ERROR);
 for(unsigned y=0;y<4;++y)for(unsigned x=0;x<32;++x){auto* p=pixels+(y*32+x)*4;CHECK(p[0]==(x<18?x+1:0)&&p[1]==0&&p[2]==(x<18?0:255)&&p[3]==255);}
 // Nearer fragments pass only where the retained stencil was written.
 glUniform1f(depth,-.75f);glDrawArrays(GL_TRIANGLES,0,3);glFinish();glReadPixels(0,0,32,4,GL_RGBA,GL_UNSIGNED_BYTE,pixels);CHECK(glGetError()==GL_NO_ERROR);
 for(unsigned y=0;y<4;++y)for(unsigned x=0;x<32;++x){auto* p=pixels+(y*32+x)*4;CHECK(p[0]==0&&p[1]==(x<18?255:0)&&p[2]==(x<18?0:255)&&p[3]==255);}
 CHECK(cordial_gl_present_count()==presents);CHECK(!cordial_gl_present()&&cordial_gl_present_count()==presents+1&&!ctx->recording.snapshot_count);
 glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glBindFramebuffer(GL_FRAMEBUFFER,original);glDeleteFramebuffers(1,&fbo);glDeleteRenderbuffers(1,&ds);glDeleteTextures(2,textures);glDeleteBuffers(1,&buffer);glBindVertexArray(0);glDeleteVertexArrays(1,&vao);glDeleteProgram(program);CHECK(glGetError()==GL_NO_ERROR);
 std::fprintf(out,"PASS real 288MiB upload continuation: colour/depth/stencil/one presentation/rebound vertex and texture inputs\n");return 0;
}
static int continuation_test(FILE* out){
 auto* ctx=ps4glCurrentContext();CHECK(ctx);GLuint original=ctx->framebuffer;
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;uniform float depth;void main(){gl_Position=vec4(position,depth,1);}";
 const char* fs="#version 300 es\nprecision highp float;uniform vec4 tint;layout(location=0) out vec4 result;void main(){result=tint;}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);GLint tint=glGetUniformLocation(program,"tint"),depth=glGetUniformLocation(program,"depth");CHECK(tint>=0&&depth>=0);
 GLuint vao,buffer;glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);const GLfloat positions[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 GLuint textures[2],fbos[2],ds;glGenTextures(2,textures);glGenFramebuffers(2,fbos);
 for(unsigned i=0;i<2;++i){glBindTexture(GL_TEXTURE_2D,textures[i]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);glBindFramebuffer(GL_FRAMEBUFFER,fbos[i]);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,textures[i],0);}
 glGenRenderbuffers(1,&ds);glBindRenderbuffer(GL_RENDERBUFFER,ds);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH24_STENCIL8,16,16);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,ds);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,ds);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 for(unsigned offscreen=0;offscreen<2;++offscreen)for(unsigned method=0;method<2;++method){
  GLuint target=offscreen?fbos[1]:0;unsigned presents=cordial_gl_present_count();auto sync=method?glFlush:glFinish;
  glBindFramebuffer(GL_FRAMEBUFFER,target);glDisable(GL_SCISSOR_TEST);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glDepthMask(GL_TRUE);glEnable(GL_STENCIL_TEST);glStencilMask(255);glStencilFunc(GL_ALWAYS,7,255);glStencilOp(GL_KEEP,GL_KEEP,GL_REPLACE);
  glViewport(0,0,16,16);glClearColor(0,0,1,1);glClearDepth(1);glClearStencil(0);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);
  glUniform1f(depth,-0.5f);glUniform4f(tint,1,0,0,1);glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==GL_NO_ERROR);VkImage image=ctx->default_image;CHECK(image);
  if(!offscreen){glBindTexture(GL_TEXTURE_2D,textures[0]);glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,16,16);CHECK(glGetError()==GL_NO_ERROR);}
  sync();CHECK(glGetError()==GL_NO_ERROR&&cordial_gl_present_count()==presents);
  if(!offscreen){glBindFramebuffer(GL_FRAMEBUFFER,fbos[0]);unsigned char initial[4];glReadPixels(0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,initial);std::fprintf(out,"CONTINUATION initial default copy rgba=%u,%u,%u,%u\n",initial[0],initial[1],initial[2],initial[3]);CHECK(glGetError()==GL_NO_ERROR&&initial[0]==255&&initial[1]==0&&initial[2]==0&&initial[3]==255);glBindFramebuffer(GL_FRAMEBUFFER,target);}
  auto check=[&](bool green){
   if(!offscreen){glBindTexture(GL_TEXTURE_2D,textures[0]);glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,16,16);if(glGetError()!=GL_NO_ERROR||ctx->default_image!=image||cordial_gl_present_count()!=presents)return false;sync();glBindFramebuffer(GL_FRAMEBUFFER,fbos[0]);}
   unsigned char pixels[16*16*4];glReadPixels(0,0,16,16,GL_RGBA,GL_UNSIGNED_BYTE,pixels);if(glGetError()!=GL_NO_ERROR)return false;
   for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x){const auto* p=pixels+(y*16+x)*4;bool g=green&&x>=8;if(p[0]!=(g?0:255)||p[1]!=(g?255:0)||p[2]!=0||p[3]!=255){std::fprintf(out,"FAIL continuation target=%u method=%u xy=%u,%u rgba=%u,%u,%u,%u\n",offscreen,method,x,y,p[0],p[1],p[2],p[3]);return false;}}
   glBindFramebuffer(GL_FRAMEBUFFER,target);return cordial_gl_present_count()==presents;
  };
  // Retained depth must reject a farther blue draw, including across submission.
  glEnable(GL_SCISSOR_TEST);glScissor(8,0,8,16);glStencilFunc(GL_EQUAL,7,255);glStencilOp(GL_KEEP,GL_KEEP,GL_KEEP);glUniform1f(depth,0.5f);glUniform4f(tint,0,0,1,1);glDrawArrays(GL_TRIANGLES,0,3);
  CHECK(glGetError()==GL_NO_ERROR&&ctx->default_image==image&&cordial_gl_present_count()==presents);sync();CHECK(check(false));
  // Retained stencil must admit the nearer green draw. Untouched left half stays red.
  glUniform1f(depth,-0.75f);glUniform4f(tint,0,1,0,1);glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==GL_NO_ERROR&&ctx->default_image==image&&cordial_gl_present_count()==presents);sync();CHECK(check(true));
  // Wrong stencil reference is a negative control; it must not turn the right side blue.
  glStencilFunc(GL_EQUAL,6,255);glUniform1f(depth,-0.9f);glUniform4f(tint,0,0,1,1);glDrawArrays(GL_TRIANGLES,0,3);sync();CHECK(check(true));
  CHECK(cordial_gl_frame_resources()->upload_page_count);retired_upload_address=cordial_gl_frame_resources()->upload_pages[0].mapped;
  CHECK(!cordial_gl_present());CHECK(cordial_gl_present_count()==presents+1&&!ctx->recording.snapshot_count);CHECK(!cordial_gl_present()&&cordial_gl_present_count()==presents+1);
  std::fprintf(out,"PASS continuation target=%u method=%u color/depth/stencil/image identity/single explicit present\n",offscreen,method);
 }
 glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glStencilMask(255);glBindFramebuffer(GL_FRAMEBUFFER,original);glDeleteFramebuffers(2,fbos);glDeleteRenderbuffers(1,&ds);glDeleteTextures(2,textures);glDeleteBuffers(1,&buffer);glBindVertexArray(0);glDeleteVertexArrays(1,&vao);glDeleteProgram(program);CHECK(glGetError()==GL_NO_ERROR);return 0;
}
static int native_vertex_fetch_test(FILE* out){
 auto* ctx=ps4glCurrentContext();const auto saved=ctx->native_vertex_fetch,saved_gpu=ctx->gpu_packed_cache_enabled;
 CHECK(!cordial_gl_present());ctx->gpu_packed_cache_enabled=1;
 GLuint tex,fb,buf[2];glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glGenFramebuffers(1,&fb);glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);
 glGenBuffers(2,buf);std::vector<float> positions(8192*2,0);const float triangle[]={-1,-1,3,-1,-1,3};std::memcpy(positions.data()+8189*2,triangle,sizeof(triangle));
 glBindBuffer(GL_ARRAY_BUFFER,buf[0]);glBufferData(GL_ARRAY_BUFFER,positions.size()*4,positions.data(),GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,0,0,nullptr);glEnableVertexAttribArray(0);glEnableVertexAttribArray(1);
 glViewport(0,0,16,16);glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 const GLenum types[]={GL_BYTE,GL_UNSIGNED_BYTE,GL_SHORT,GL_UNSIGNED_SHORT};
 for(unsigned t=0;t<4;++t)for(unsigned width:{1u,2u,3u,4u})for(unsigned kind=0;kind<3;++kind){
  const bool integer=kind==1,normalized=kind==0;
  bool sign=!(t&1);unsigned bytes=t<2?1:2,maximum=sign?(bytes==1?127u:32767u):(bytes==1?255u:65535u);
  uint32_t raw[4]={sign?~maximum:maximum,maximum/2,maximum,1};float expected[4]={0,0,0,1};
  for(unsigned c=0;c<width;++c){int32_t v=sign?(bytes==1?(int8_t)raw[c]:(int16_t)raw[c]):(int32_t)raw[c];expected[c]=(integer||!normalized)?(float)v:std::max(-1.f,(float)((double)v/maximum));}
  char input[24],vs[1400];if(width==1)std::snprintf(input,sizeof(input),"%s",integer?(sign?"int":"uint"):"float");else std::snprintf(input,sizeof(input),"%svec%u",integer?(sign?"i":"u"):"",width);
  const char* expand=width==1?"vec4(float(value),0,0,1)":width==2?"vec4(vec2(value),0,1)":width==3?"vec4(vec3(value),1)":"vec4(value)";
  std::snprintf(vs,sizeof(vs),"#version 300 es\nprecision highp float;precision highp int;layout(location=0) in vec2 position;layout(location=1) in %s value;uniform vec4 expected;out vec4 color;void main(){gl_Position=vec4(position,0,1);color=gl_VertexID>=8189&&gl_VertexID<=8191&&all(lessThan(abs(%s-expected),vec4(.00001)))?vec4(0,1,0,1):vec4(1,0,0,1);}",input,expand);
  const char* fs="#version 300 es\nprecision highp float;in vec4 color;out vec4 result;void main(){result=color;}";
  GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);CHECK(ctx->programs[program-1].components[1]==width);
  glUniform4f(glGetUniformLocation(program,"expected"),expected[0],expected[1],expected[2],expected[3]);
  unsigned supplied=width==3?4:width;unsigned stride=supplied*bytes+1;std::vector<unsigned char> data(1+8192*stride,0xa5);
  for(unsigned v=0;v<8192;++v)for(unsigned c=0;c<supplied;++c)std::memcpy(data.data()+1+v*stride+c*bytes,&raw[c],bytes);
  glBindBuffer(GL_ARRAY_BUFFER,buf[1]);glBufferData(GL_ARRAY_BUFFER,data.size(),data.data(),GL_STATIC_DRAW);
  if(integer)glVertexAttribIPointer(1,supplied,types[t],stride,(void*)1);else glVertexAttribPointer(1,supplied,types[t],normalized,stride,(void*)1);
  auto before=ctx->native_vertex_bytes;
  for(unsigned mode:{0u,1u,0u,1u}){
   ctx->native_vertex_fetch=mode;glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,8189,3);
   unsigned char pixel[4]={};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
   std::fprintf(out,"NATIVE FETCH type=%x components=%u kind=%u mode=%u rgba=%u,%u,%u,%u\n",types[t],width,kind,mode,pixel[0],pixel[1],pixel[2],pixel[3]);
   CHECK(glGetError()==GL_NO_ERROR&&pixel[0]==0&&pixel[1]==255&&pixel[2]==0&&pixel[3]==255);CHECK(!cordial_gl_present());
  }
  if(ctx->timing.enabled)CHECK(ctx->native_vertex_bytes>before);
  // Divisors must retain the widened path even while native fetch is enabled.
  glVertexAttribDivisor(1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArraysInstanced(GL_TRIANGLES,8189,3,2);
  unsigned char fallback_pixel[4]={};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,fallback_pixel);
  CHECK(glGetError()==GL_NO_ERROR&&fallback_pixel[0]==0&&fallback_pixel[1]==255&&fallback_pixel[2]==0&&fallback_pixel[3]==255);
  CHECK(!cordial_gl_present());glVertexAttribDivisor(1,0);
  if(kind==2 && t==0 && width==4){
   glClear(GL_COLOR_BUFFER_BIT);glDrawArraysInstanced(GL_TRIANGLES,8189,3,8193);
   read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,fallback_pixel);
   CHECK(glGetError()==GL_NO_ERROR&&fallback_pixel[0]==0&&fallback_pixel[1]==255&&fallback_pixel[2]==0&&fallback_pixel[3]==255);
   CHECK(!cordial_gl_present());
  }
  glUseProgram(0);glDeleteProgram(program);
 }
 ctx->native_vertex_fetch=saved;ctx->gpu_packed_cache_enabled=saved_gpu;ps4glClearPackedCache(ctx);
 glDisableVertexAttribArray(0);glDisableVertexAttribArray(1);glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fb);glDeleteTextures(1,&tex);glDeleteBuffers(2,buf);
 std::fprintf(out,"PASS native fetch 8/16-bit signed/unsigned normalized/scaled/integer widths1/2/3/4, extra-source truncation, unaligned input, firstVertex IDs and policy/cache controls\n");return 0;
}
static int normalized_vertex_test(FILE* out){
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;layout(location=1) in vec4 value;uniform vec4 expected;out vec4 color;void main(){gl_Position=vec4(position,0,1);color=all(lessThan(abs(value-expected),vec4(.00001)))?vec4(0,1,0,1):vec4(1,0,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;in vec4 color;out vec4 result;void main(){result=color;}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);
 GLint expected=glGetUniformLocation(program,"expected");CHECK(expected>=0);
 GLuint texture,fb,buffer[2];glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glGenFramebuffers(1,&fb);glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);
 glGenBuffers(2,buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer[0]);const GLfloat positions[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,0,0,nullptr);glEnableVertexAttribArray(0);glEnableVertexAttribArray(1);glViewport(0,0,16,16);
 const GLenum types[]={GL_BYTE,GL_UNSIGNED_BYTE,GL_SHORT,GL_UNSIGNED_SHORT,GL_INT,GL_UNSIGNED_INT};
 const unsigned widths[]={1,1,2,2,4,4};
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 for(unsigned t=0;t<6;++t)for(unsigned normal=0;normal<2;++normal){
  unsigned w=widths[t],stride=3*w+1;bool sign=!(t&1);
  uint32_t maximum=sign?(w==1?127u:w==2?32767u:0x7fffffffu):(w==1?255u:w==2?65535u:0xffffffffu);
  uint32_t values[]={normal?(sign?~maximum:0u):(sign?uint32_t(-2):2u),normal?maximum/2:3u,normal?maximum:5u};
  GLfloat wanted[]={normal?(sign?-1.f:0.f):(sign?-2.f:2.f),normal?(GLfloat)((double)(maximum/2)/maximum):3.f,normal?1.f:5.f,1.f};
  unsigned char data[64]={};for(unsigned v=0;v<3;++v)for(unsigned c=0;c<3;++c)std::memcpy(data+1+v*stride+c*w,&values[c],w);
  glBindBuffer(GL_ARRAY_BUFFER,buffer[1]);glBufferData(GL_ARRAY_BUFFER,sizeof(data),data,GL_STATIC_DRAW);glVertexAttribPointer(1,3,types[t],normal,stride,(void*)1);
  glUniform4f(expected,wanted[0],wanted[1],wanted[2],1);glDrawArrays(GL_TRIANGLES,0,3);
  unsigned char pixel[4];read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==0 && pixel[0]==0 && pixel[1]==255 && pixel[2]==0 && pixel[3]==255);
  CHECK(!cordial_gl_present());
 }
 glDisableVertexAttribArray(0);glDisableVertexAttribArray(1);glUseProgram(0);glDeleteProgram(program);glDeleteBuffers(2,buffer);glDeleteFramebuffers(1,&fb);glDeleteTextures(1,&texture);
 std::fprintf(out,"PASS normalized/raw signed/unsigned 8/16/32-bit float attributes, unaligned interleaving and default W\n");return 0;
}
// Spatial RT sampling control: distinguish row/pitch corruption from projective
// varying interpolation. All texels and shaders here are owned test data.
static int projective_target_test(FILE* out,int packed=0){
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;uniform float projective;out vec2 uv;void main(){uv=(position+1.0)*0.5;float w=1.0+projective*uv.x;gl_Position=vec4(position*w,0,w);}";
 const char* fs="#version 300 es\nprecision highp float;in vec2 uv;uniform sampler2D image;out vec4 result;void main(){result=texture(image,uv);}";
 if(packed==1){
  vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;uniform float projective;out vec4 packedUv;out vec2 guard;void main(){vec2 uv=(position+1.0)*0.5;float w=1.0+projective*uv.x;gl_Position=vec4(position*w,0,w);packedUv=vec4(0.25,uv.x,0.75,uv.y);guard=vec2(0.125,0.875);}";
  fs="#version 300 es\nprecision highp float;in vec4 packedUv;in vec2 guard;uniform sampler2D image;out vec4 result;void main(){result=texture(image,packedUv.yw);if(abs(packedUv.x-0.25)>0.01||abs(packedUv.z-0.75)>0.01||abs(guard.x-0.125)>0.01||abs(guard.y-0.875)>0.01)result=vec4(0,0,1,1);}";
 }
 if(packed==2){
  vs="#version 300 es\nprecision highp float;layout(location=0) in vec4 point;layout(location=2) in vec4 tint;layout(location=4) in vec2 coord;uniform float projective;out vec2 a;out vec4 b;out vec3 c;out vec3 d;out vec4 e;out vec3 f;out vec2 g;void main(){float w=1.0+projective*coord.x;gl_Position=vec4(point.xy*w,0,w);a=coord;b=tint;c=point.xyz;d=point.yxz;e=vec4(coord,point.xy);f=vec3(coord,point.w);g=point.xy;}";
  fs="#version 300 es\nprecision highp float;in vec2 a;in vec4 b;in vec3 c;in vec3 d;in vec4 e;in vec3 f;in vec2 g;uniform sampler2D image;out vec4 result;void main(){result=texture(image,a);if(any(greaterThan(abs(b-vec4(1)),vec4(0.01)))||any(greaterThan(abs(c.xy-g),vec2(0.01)))||any(greaterThan(abs(d.yx-g),vec2(0.01)))||any(greaterThan(abs(e.xy-a),vec2(0.01)))||any(greaterThan(abs(e.zw-g),vec2(0.01)))||any(greaterThan(abs(f.xy-a),vec2(0.01)))||abs(f.z-1.0)>0.01||abs(c.z)>0.01||abs(d.z)>0.01)result=vec4(0,0,1,1);}";
 }
 if(packed==3){
  vs="#version 300 es\nprecision highp float;layout(location=0) in vec4 point;layout(location=2) in vec4 tint;layout(location=4) in vec2 coord;uniform float projective;uniform vec4 basis[6];out vec2 a;out vec4 b;out vec3 c;out vec3 d;out vec4 e;out vec3 f;out vec2 g;void main(){float w=1.0+projective*coord.x;gl_Position=vec4(point.xy*w,0,w);a=coord;b=tint*basis[0];c=point.xyz+basis[1].xyz;d=point.yxz+basis[2].xyz;e=vec4(coord,point.xy)+basis[3];f=vec3(coord,point.w)+basis[4].xyz;g=point.xy+basis[5].xy;}";
  fs="#version 300 es\nprecision highp float;in vec2 a;in vec4 b;in vec3 c;in vec3 d;in vec4 e;in vec3 f;in vec2 g;uniform sampler2D image;uniform vec4 basis[6];out vec4 result;void main(){vec2 q=g-basis[5].xy;vec3 cc=c-basis[1].xyz,dd=d-basis[2].xyz,ff=f-basis[4].xyz;vec4 ee=e-basis[3];result=texture(image,a);if(any(greaterThan(abs(b-basis[0]),vec4(0.01)))||any(greaterThan(abs(cc.xy-q),vec2(0.01)))||any(greaterThan(abs(dd.yx-q),vec2(0.01)))||any(greaterThan(abs(ee.xy-a),vec2(0.01)))||any(greaterThan(abs(ee.zw-q),vec2(0.01)))||any(greaterThan(abs(ff.xy-a),vec2(0.01)))||abs(ff.z-1.0)>0.01||abs(cc.z)>0.01||abs(dd.z)>0.01)result=vec4(0,0,1,1);}";
 }
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);
 glUniform1i(glGetUniformLocation(program,"image"),0);glActiveTexture(GL_TEXTURE0);
 if(packed==3){const GLfloat values[]={1,0.5f,0.25f,1, 0.25f,0.5f,0.75f,1, 2,3,4,5, 0.5f,1,1.5f,2, 4,3,2,1, -2,-1,0,1};glUniform4fv(glGetUniformLocation(program,"basis"),6,values);}
 GLuint textures[2],fb[2],buffer;glGenTextures(2,textures);glGenFramebuffers(2,fb);glGenBuffers(1,&buffer);
 glBindBuffer(GL_ARRAY_BUFFER,buffer);const GLfloat positions[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,0,0,nullptr);glEnableVertexAttribArray(0);
 if(packed>=2){
  struct Vertex {GLfloat point[3];unsigned char tint[4];GLfloat uv[2];};static_assert(sizeof(Vertex)==24);
  const Vertex vertices[]={{{-1,-1,0},{255,255,255,255},{0,0}},{{3,-1,0},{255,255,255,255},{2,0}},{{-1,3,0},{255,255,255,255},{0,2}}};
  glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);glVertexAttribPointer(0,3,GL_FLOAT,0,24,nullptr);
  glVertexAttribPointer(2,4,GL_UNSIGNED_BYTE,1,24,(void*)12);glEnableVertexAttribArray(2);
  glVertexAttribPointer(4,2,GL_FLOAT,0,24,(void*)16);glEnableVertexAttribArray(4);
 }
 glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glColorMask(1,1,1,1);
 const int sizes[2][2]={{130,66},{256,128}};
 for(const auto& size:sizes){
  for(int i=0;i<2;++i){glBindTexture(GL_TEXTURE_2D,textures[i]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,i?64:size[0],i?64:size[1],0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
   glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
   glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
   glBindFramebuffer(GL_FRAMEBUFFER,fb[i]);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,textures[i],0);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);}
  glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);glEnable(GL_SCISSOR_TEST);
  for(int y=0;y<2;++y)for(int x=0;x<2;++x){glScissor(x*size[0]/2,y*size[1]/2,size[0]/2,size[1]/2);glClearColor(x,y,0,1);glClear(GL_COLOR_BUFFER_BIT);}
  glDisable(GL_SCISSOR_TEST);glBindFramebuffer(GL_FRAMEBUFFER,fb[1]);glBindTexture(GL_TEXTURE_2D,textures[0]);glViewport(0,0,64,64);
  for(int projective=0;projective<2;++projective){
   glUniform1f(glGetUniformLocation(program,"projective"),(float)projective);
   if(!packed && !projective && size[0]==130){
    auto* ctx=ps4glCurrentContext();const auto enabled=ctx->timing.enabled;const auto before=ctx->diagnostic_omitted_draws;
    ctx->timing.enabled=1;ctx->diagnostic_omit_program=program;
    glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);
    unsigned char p[4];read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);CHECK(p[0]==0&&p[1]==0&&p[2]==255&&p[3]==255&&ctx->diagnostic_omitted_draws==before+1);
    ctx->timing.enabled=0;glDrawArrays(GL_TRIANGLES,0,3);read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);
    CHECK(p[0]==0&&p[1]==0&&p[2]==0&&p[3]==255&&ctx->diagnostic_omitted_draws==before+1);
    ctx->diagnostic_omit_program=0;ctx->timing.enabled=enabled;
    std::fprintf(out,"PASS explicit draw omission and disabled-profile normal rendering\n");
   }
   glDrawArrays(GL_TRIANGLES,0,3);
   unsigned char pixels[64*64*4];read(0,0,64,64,GL_RGBA,GL_UNSIGNED_BYTE,pixels);CHECK(glGetError()==0);
   for(int y=8;y<64;y+=16)for(int x=8;x<64;x+=16){
    float u=(x+0.5f)/64,v=(y+0.5f)/64;
    if(projective){float denominator=1-u/3;u=u/3/denominator;v=v/denominator;}
    const auto* p=pixels+(y*64+x)*4;unsigned r=u>=0.5f?255:0,g=v>=0.5f?255:0;
    if(p[0]!=r||p[1]!=g||p[2]!=0||p[3]!=255)std::fprintf(out,"PROJECTIVE RT size=%dx%d mode=%d xy=%d,%d rgba=%u,%u,%u,%u expected=%u,%u,0,255\n",size[0],size[1],projective,x,y,p[0],p[1],p[2],p[3],r,g);
    CHECK(p[0]==r&&p[1]==g&&p[2]==0&&p[3]==255);
   }
   CHECK(!cordial_gl_present());
   std::fprintf(out,"PASS spatial RT sampling size=%dx%d projective=%d packed=%d 16 pixels\n",size[0],size[1],projective,packed);
  }
 }
 if(packed>=2){glDisableVertexAttribArray(2);glDisableVertexAttribArray(4);}
 glDisableVertexAttribArray(0);glBindFramebuffer(GL_FRAMEBUFFER,0);glUseProgram(0);glDeleteProgram(program);glDeleteBuffers(1,&buffer);glDeleteFramebuffers(2,fb);glDeleteTextures(2,textures);return 0;
}
static int framebuffer_blit_test(FILE* out){
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));
 CHECK(read && cordial_gl_proc("glBlitFramebuffer") && cordial_gl_proc("glBlitFramebufferEXT"));
 GLuint textures[2],fb[2];glGenTextures(2,textures);glGenFramebuffers(2,fb);
 glDisable(GL_SCISSOR_TEST);glColorMask(1,1,1,1);
 for(int i=0;i<2;++i){glBindTexture(GL_TEXTURE_2D,textures[i]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,8,8,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
  glBindFramebuffer(GL_FRAMEBUFFER,fb[i]);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,textures[i],0);
  CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);glClearColor(i?0:1,0,i?1:0,1);glClear(GL_COLOR_BUFFER_BIT);}
 glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);glEnable(GL_SCISSOR_TEST);glScissor(0,4,8,4);glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fb[1]);glScissor(3,2,2,3);
 GLint value=0;glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&value);CHECK(value==(GLint)fb[0]);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&value);CHECK(value==(GLint)fb[1]);
 glBlitFramebuffer(1,2,5,6,2,1,6,5,GL_COLOR_BUFFER_BIT,GL_NEAREST);CHECK(glGetError()==0);
 glBindFramebuffer(GL_READ_FRAMEBUFFER,fb[1]);unsigned char pixels[8*8*4];read(0,0,8,8,GL_RGBA,GL_UNSIGNED_BYTE,pixels);CHECK(glGetError()==0);
 for(int y=0;y<8;++y)for(int x=0;x<8;++x){auto* p=pixels+(y*8+x)*4;bool copy=x>=3&&x<5&&y>=2&&y<5,green=y>=3;
  if(!(p[0]==(copy&&!green?255:0)&&p[1]==(copy&&green?255:0)&&p[2]==(copy?0:255)&&p[3]==255))std::fprintf(out,"BLIT pixel x=%d y=%d rgba=%u,%u,%u,%u copied=%d green=%d\n",x,y,p[0],p[1],p[2],p[3],copy,green);
  CHECK(p[0]==(copy&&!green?255:0)&&p[1]==(copy&&green?255:0)&&p[2]==(copy?0:255)&&p[3]==255);}
 CHECK(!cordial_gl_present());glDisable(GL_SCISSOR_TEST);
 // Destination is the display: GL bottom-left maps to VideoOut bottom rows.
 glBindFramebuffer(GL_FRAMEBUFFER,0);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glBindFramebuffer(GL_READ_FRAMEBUFFER,fb[0]);
 glBlitFramebuffer(0,0,8,8,4,4,12,12,GL_COLOR_BUFFER_BIT,GL_LINEAR);CHECK(glGetError()==0);
 int width,height;CHECK(!cordial_gl_geometry(&width,&height));size_t bytes=(size_t)width*height*4;auto* frame=(unsigned char*)std::malloc(bytes);CHECK(frame && cordial_gl_read_frame(frame,bytes));
 for(int y=0;y<height;++y)for(int x=0;x<width;++x){auto* p=frame+((size_t)y*width+x)*4;int gy=height-y-1;bool copy=x>=4&&x<12&&gy>=4&&gy<12,green=gy>=8;
  if(!(p[0]==(copy&&!green?255:0)&&p[1]==(copy&&green?255:0)&&p[2]==(copy?0:255)&&p[3]==255))std::fprintf(out,"BLIT pixel x=%d y=%d rgba=%u,%u,%u,%u copied=%d green=%d\n",x,y,p[0],p[1],p[2],p[3],copy,green);
  CHECK(p[0]==(copy&&!green?255:0)&&p[1]==(copy&&green?255:0)&&p[2]==(copy?0:255)&&p[3]==255);}
 std::free(frame);CHECK(!cordial_gl_present());
 // Display source, offscreen destination, and negative-destination clipping.
 glBindFramebuffer(GL_FRAMEBUFFER,0);glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);glEnable(GL_SCISSOR_TEST);glScissor(0,4,8,4);glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);glDisable(GL_SCISSOR_TEST);
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fb[1]);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);
 glBlitFramebuffer(0,0,8,8,-2,0,6,8,GL_COLOR_BUFFER_BIT,GL_NEAREST);CHECK(glGetError()==0);glBindFramebuffer(GL_READ_FRAMEBUFFER,fb[1]);
 read(0,0,8,8,GL_RGBA,GL_UNSIGNED_BYTE,pixels);CHECK(glGetError()==0);
 for(int y=0;y<8;++y)for(int x=0;x<8;++x){auto* p=pixels+(y*8+x)*4;bool copy=x<6,green=y>=4;
  if(!(p[0]==(copy&&!green?255:0)&&p[1]==(copy&&green?255:0)&&p[2]==(copy?0:255)&&p[3]==255))std::fprintf(out,"BLIT pixel x=%d y=%d rgba=%u,%u,%u,%u copied=%d green=%d\n",x,y,p[0],p[1],p[2],p[3],copy,green);
  CHECK(p[0]==(copy&&!green?255:0)&&p[1]==(copy&&green?255:0)&&p[2]==(copy?0:255)&&p[3]==255);}
 CHECK(!cordial_gl_present());
 // CopyTex also reads READ_FRAMEBUFFER while preserving DRAW_FRAMEBUFFER.
 glBindFramebuffer(GL_READ_FRAMEBUFFER,fb[0]);glBindTexture(GL_TEXTURE_2D,textures[1]);
 glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,8,8);CHECK(glGetError()==0);
 glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&value);CHECK(value==(GLint)fb[1]);glBindFramebuffer(GL_READ_FRAMEBUFFER,fb[1]);
 read(0,0,8,8,GL_RGBA,GL_UNSIGNED_BYTE,pixels);CHECK(glGetError()==0);
 for(int y=0;y<8;++y)for(int x=0;x<8;++x){auto* p=pixels+(y*8+x)*4;CHECK(p[0]==(y<4?255:0)&&p[1]==(y<4?0:255)&&p[2]==0&&p[3]==255);}
 CHECK(!cordial_gl_present());
 glBlitFramebuffer(0,0,4,4,0,0,8,8,GL_COLOR_BUFFER_BIT,GL_NEAREST);CHECK(glGetError()==GL_INVALID_OPERATION);
 glBlitFramebuffer(0,0,4,4,0,0,4,4,GL_DEPTH_BUFFER_BIT,GL_NEAREST);CHECK(glGetError()==GL_INVALID_OPERATION);
 glDeleteFramebuffers(2,fb);glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&value);CHECK(value==0);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&value);CHECK(value==0);glDeleteTextures(2,textures);
 std::fprintf(out,"PASS native equal-size framebuffer blit pixels/scissor/clip/display orientation/bindings/errors\n");return 0;
}
static int cpu_texture_budget_test(FILE* out){
 auto* ctx=ps4glCurrentContext();const size_t resident=ctx->texture_bytes,direct=ps4glBufferDirectBytes();
 const size_t bytes=2048u*2048u*4u;const unsigned count=(PS4GL_CPU_TEXTURE_BUDGET-resident)/bytes;
 CHECK(count>16&&count+1<64);GLuint textures[64]={0};glGenTextures(count+1,textures);CHECK(glGetError()==GL_NO_ERROR);
 for(unsigned i=0;i<count;++i){
  glBindTexture(GL_TEXTURE_2D,textures[i]);glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,2048,2048);
  CHECK(glGetError()==GL_NO_ERROR&&ctx->texture_bytes==resident+(i+1)*bytes);
 }
 glBindTexture(GL_TEXTURE_2D,textures[count]);glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,2048,2048);
 CHECK(glGetError()==GL_OUT_OF_MEMORY&&ctx->texture_bytes==resident+count*bytes);
 const auto* rejected=ps4glTextureAtUnit(ctx,0);CHECK(rejected&&!rejected->pixels&&!rejected->immutable);
 glDeleteTextures(count+1,textures);CHECK(glGetError()==GL_NO_ERROR&&ctx->texture_bytes==resident&&ps4glBufferDirectBytes()==direct);
 std::fprintf(out,"PASS CPU texture budget above256MiB,512MiB rejection and full backing release\n");return 0;
}
static int cull_test(FILE* out){
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;out vec4 color;void main(){color=vec4(1,0,0,1);}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);
 GLuint buffer,target,fb;glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);const float positions[]={-1,-1,3,-1,-1,3};
 glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 glActiveTexture(GL_TEXTURE0);glGenTextures(1,&target);glBindTexture(GL_TEXTURE_2D,target);glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,16,16);
 glGenFramebuffers(1,&fb);glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);
 glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glDisable(GL_SCISSOR_TEST);glColorMask(1,1,1,1);
 for(unsigned display=0;display<2;++display){glBindFramebuffer(GL_FRAMEBUFFER,display?0:fb);glViewport(0,0,16,16);
  for(GLenum front:{GL_CCW,GL_CW})for(GLenum face:{GL_BACK,GL_FRONT,GL_FRONT_AND_BACK}){
   glFrontFace(front);glCullFace(face);glEnable(GL_CULL_FACE);CHECK(glGetError()==0&&glIsEnabled(GL_CULL_FACE));
   bool visible=(face==GL_BACK&&front==GL_CCW)||(face==GL_FRONT&&front==GL_CW);
   glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==0);
   unsigned char pixel[4];if(!display)read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
   else {int w,h;CHECK(!cordial_gl_geometry(&w,&h));size_t bytes=(size_t)w*h*4;auto* data=(unsigned char*)std::malloc(bytes);CHECK(data&&cordial_gl_read_frame(data,bytes));std::memcpy(pixel,data+((size_t)(h-9)*w+8)*4,4);std::free(data);}
   std::fprintf(out,"CULL display=%u front=%x face=%x rgba=%u,%u,%u,%u visible=%d\n",display,front,face,pixel[0],pixel[1],pixel[2],pixel[3],visible);
   CHECK(pixel[0]==(visible?255:0)&&pixel[1]==0&&pixel[2]==(visible?0:255)&&pixel[3]==255);CHECK(!cordial_gl_present());
  }
 }
 glDisable(GL_CULL_FACE);CHECK(!glIsEnabled(GL_CULL_FACE));glCullFace(GL_BACK);glFrontFace(GL_CCW);
 glUseProgram(0);glDisableVertexAttribArray(0);glDeleteBuffers(1,&buffer);glDeleteProgram(program);glDeleteFramebuffers(1,&fb);glDeleteTextures(1,&target);
 std::fprintf(out,"PASS culling front/back/both and both winding orders on offscreen/display GPU pixels\n");return 0;
}
static int etc2_texture_test(FILE* out){
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;uniform sampler2D tex;uniform float lod;uniform vec2 coord;out vec4 result;void main(){result=textureLod(tex,coord,lod);}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);
 GLint lod=glGetUniformLocation(program,"lod"),coord=glGetUniformLocation(program,"coord");glUniform1i(glGetUniformLocation(program,"tex"),0);
 GLuint buffer,target,fb;glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);const float positions[]={-1,-1,3,-1,-1,3};
 glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 glActiveTexture(GL_TEXTURE0);glGenTextures(1,&target);glBindTexture(GL_TEXTURE_2D,target);glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,16,16);
 glGenFramebuffers(1,&fb);glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);
 glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glDisable(GL_SCISSOR_TEST);glColorMask(1,1,1,1);glViewport(0,0,16,16);
 for(GLenum format: {0x9274u,0x9278u}){
  GLuint texture;glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);glTexStorage2D(GL_TEXTURE_2D,3,format,7,5);CHECK(glGetError()==0);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  unsigned stride=format==0x9278?16:8;
  for(unsigned level=0;level<3;++level){
   unsigned w=7>>level,h=5>>level;if(!h)h=1;unsigned blocks=((w+3)/4)*((h+3)/4);unsigned char data[64]={};
   for(unsigned b=0;b<blocks;++b){unsigned char* rgb=data+b*stride+(stride==16?8:0);rgb[0]=rgb[1]=rgb[2]=level*0x11;if(stride==16)data[b*stride]=177+level;}
   glCompressedTexSubImage2D(GL_TEXTURE_2D,level,0,0,w,h,format,blocks*stride,data);CHECK(glGetError()==0);
  }
  auto sample=[&](unsigned level,unsigned color,unsigned alpha){glUniform1f(lod,level);glUniform2f(coord,.95f,.95f);glDrawArrays(GL_TRIANGLES,0,3);unsigned char pixel[4]={};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
   std::fprintf(out,"ETC2 format=%x lod=%u rgba=%u,%u,%u,%u expected=%u,%u\n",format,level,pixel[0],pixel[1],pixel[2],pixel[3],color,alpha);
   return glGetError()==0&&pixel[0]==color&&pixel[1]==color&&pixel[2]==color&&pixel[3]==alpha&&!cordial_gl_present();};
  for(unsigned level=0;level<3;++level)CHECK(sample(level,2+level*17,stride==16?177+level:255));
  // Update only the cropped bottom-right block; reject malformed requests atomically.
  unsigned char block[16]={};unsigned char* rgb=block+(stride==16?8:0);rgb[0]=rgb[1]=rgb[2]=0x55;if(stride==16)block[0]=201;
  const auto* object=ps4glTextureAtUnit(ps4glCurrentContext(),0);uint64_t revision=object->revision;
  glCompressedTexSubImage2D(GL_TEXTURE_2D,0,4,4,3,1,format,stride-1,block);CHECK(glGetError()==GL_INVALID_VALUE&&object->revision==revision);
  glCompressedTexSubImage2D(GL_TEXTURE_2D,0,1,0,4,4,format,stride,block);CHECK(glGetError()==GL_INVALID_OPERATION&&object->revision==revision);
  glCompressedTexSubImage2D(GL_TEXTURE_2D,3,0,0,1,1,format,stride,block);CHECK(glGetError()==GL_INVALID_VALUE&&object->revision==revision);
  glCompressedTexSubImage2D(GL_TEXTURE_2D,0,4,4,3,1,format,stride,block);CHECK(glGetError()==0);
  CHECK(sample(0,87,stride==16?201:255));CHECK(sample(1,19,stride==16?178:255));
  glDeleteTextures(1,&texture);
 }
 glUseProgram(0);glDisableVertexAttribArray(0);glDeleteBuffers(1,&buffer);glDeleteProgram(program);glDeleteFramebuffers(1,&fb);glDeleteTextures(1,&target);
 std::fprintf(out,"PASS ETC2 RGB/EAC-alpha odd-size mip uploads, cropped edge updates and error preservation GPU pixels\n");return 0;
}
static int volume_attachment_test(FILE* out){
 CHECK(cordial_gl_proc("glFramebufferTextureLayer"));glActiveTexture(GL_TEXTURE0);
 GLuint texture,fb[2];glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_3D,texture);
 glTexStorage3D(GL_TEXTURE_3D,4,GL_RGBA8,8,4,4);glGenFramebuffers(2,fb);
 unsigned char pixels[8*4*4*4];const unsigned char blue[4]={0,0,255,255},green[4]={0,255,0,255};
 for(size_t i=0;i<sizeof(pixels);i+=4)std::memcpy(pixels+i,blue,4);
 glTexSubImage3D(GL_TEXTURE_3D,0,0,0,0,8,4,4,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
 glTexSubImage3D(GL_TEXTURE_3D,1,0,0,0,4,2,2,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
 glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);glFramebufferTextureLayer(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,texture,0,0);
 glBindFramebuffer(GL_READ_FRAMEBUFFER,fb[1]);glFramebufferTextureLayer(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,texture,0,1);
 CHECK(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);CHECK(glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 glDisable(GL_SCISSOR_TEST);glColorMask(1,1,1,1);glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
 unsigned char sample[4];glReadPixels(7,3,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sample);CHECK(!std::memcmp(sample,blue,4));
 glFramebufferTextureLayer(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,texture,0,0);
 glReadPixels(7,3,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sample);CHECK(sample[0]==255&&sample[1]==0&&sample[2]==0&&sample[3]==255);
 GLint binding=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&binding);CHECK(binding==(GLint)fb[0]);
 // Updating the active parent must preserve its previous GPU writes.
 glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
 glTexSubImage3D(GL_TEXTURE_3D,0,0,0,0,1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,green);
 glReadPixels(0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sample);CHECK(!std::memcmp(sample,green,4));
 glReadPixels(7,3,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sample);CHECK(sample[0]==255&&sample[1]==0&&sample[2]==0&&sample[3]==255);
 // Mip one is rectangular and its second layer must not alias the first.
 glFramebufferTextureLayer(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,texture,1,1);
 glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);
 glFramebufferTextureLayer(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,texture,1,0);
 glReadPixels(3,1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sample);CHECK(!std::memcmp(sample,blue,4));
 glFramebufferTextureLayer(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,texture,1,1);
 glReadPixels(3,1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sample);CHECK(!std::memcmp(sample,green,4));
 GLint layer=-1,level=-1;
 glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,0x8cd4,&layer);
 glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,0x8cd2,&level);CHECK(layer==1&&level==1);
 for(unsigned mip=2;mip<=3;++mip){
  glFramebufferTextureLayer(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,texture,mip,0);
  glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
  glFramebufferTextureLayer(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,texture,mip,0);
  glReadPixels(mip==2?1:0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sample);CHECK(sample[0]==255&&sample[1]==0&&sample[2]==0&&sample[3]==255);
 }
 glFramebufferTextureLayer(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,texture,1,1);
 glFramebufferTextureLayer(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,texture,1,1);
 glFramebufferTextureLayer(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,texture,1,-1);CHECK(glGetError()==GL_INVALID_VALUE);
 glReadPixels(3,1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sample);CHECK(!std::memcmp(sample,green,4));
 glFramebufferTextureLayer(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,texture,1,2);CHECK(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)==GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT);
 glFramebufferTextureLayer(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,texture,4,0);CHECK(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)==GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT);
 glFramebufferTextureLayer(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,0,-1,-1);CHECK(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)==GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT);
 // Sample the modified volume through the real GPU upload/cache path.
 GLuint program=compile_program(out,"#version 300 es\nlayout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}",
   "#version 300 es\nprecision highp float;uniform highp sampler3D image;uniform vec3 coordinate;out vec4 result;void main(){result=textureLod(image,coordinate,1.0);}");CHECK(program);
 glUseProgram(program);glUniform1i(glGetUniformLocation(program,"image"),0);
 glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_NEAREST);glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
 const float positions[]={-1,-1,3,-1,-1,3};GLuint buffer,target,output;
 glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);
 glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);glViewport(0,0,4,2);
 glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);
 glUniform3f(glGetUniformLocation(program,"coordinate"),.5f,.5f,.75f);
 glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==GL_INVALID_OPERATION); // Same parent feedback is refused.
 glGenTextures(1,&target);glBindTexture(GL_TEXTURE_2D,target);glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,4,2);
 glGenFramebuffers(1,&output);glBindFramebuffer(GL_FRAMEBUFFER,output);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);
 GLenum setup_error=glGetError();std::fprintf(out,"VOLUME SAMPLE setup error=%x\n",setup_error);CHECK(setup_error==0);
 glDrawArrays(GL_TRIANGLES,0,3);GLenum draw_error=glGetError();std::fprintf(out,"VOLUME SAMPLE draw error=%x\n",draw_error);CHECK(draw_error==0);
 glFinish();std::memset(sample,19,4);glReadPixels(2,1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sample);GLenum read_error=glGetError();std::fprintf(out,"VOLUME SAMPLE green rgba=%u,%u,%u,%u error=%x\n",sample[0],sample[1],sample[2],sample[3],read_error);CHECK(read_error==0&&!std::memcmp(sample,green,4));
 glUniform3f(glGetUniformLocation(program,"coordinate"),.5f,.5f,.25f);
 glDrawArrays(GL_TRIANGLES,0,3);glFinish();glReadPixels(2,1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sample);CHECK(glGetError()==0&&!std::memcmp(sample,blue,4));
 glUseProgram(0);glDisableVertexAttribArray(0);glBindBuffer(GL_ARRAY_BUFFER,0);glDeleteBuffers(1,&buffer);glDeleteProgram(program);
 glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&output);glDeleteTextures(1,&target);
 glDeleteFramebuffers(2,fb);glDeleteTextures(1,&texture);CHECK(glGetError()==GL_NO_ERROR);CHECK(!cordial_gl_present());
 std::fprintf(out,"PASS volume framebuffer layers: rectangular mips, read/draw separation, GPU writeback, CPU updates, bounds, detach and GPU sampling pixels\n");return 0;
}
static int cube_copy_test(FILE* out,bool packed){
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));
 GLuint cube,source,fb[2];glGenTextures(1,&cube);glGenTextures(1,&source);glGenFramebuffers(2,fb);
 glBindTexture(GL_TEXTURE_CUBE_MAP,cube);glTexStorage2D(GL_TEXTURE_CUBE_MAP,4,packed?GL_RGB10_A2:GL_RGBA8,8,8);
 glBindTexture(GL_TEXTURE_2D,source);glTexStorage2D(GL_TEXTURE_2D,1,packed?GL_RGB10_A2:GL_RGBA8,8,8);CHECK(glGetError()==0);
 glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,source,0);
 glDisable(GL_SCISSOR_TEST);glColorMask(1,1,1,1);glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
 glEnable(GL_SCISSOR_TEST);glScissor(0,4,8,4);glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);glDisable(GL_SCISSOR_TEST);
 for(unsigned face=0;face<6;++face){
  glCopyTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X+face,0,0,0,0,0,8,8);CHECK(glGetError()==0);
  glCopyTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X+face,3,0,0,0,face&1?4:0,1,1);CHECK(glGetError()==0);
 }
 for(unsigned face=0;face<6;++face)for(unsigned level: {0u,3u}){
  glBindFramebuffer(GL_FRAMEBUFFER,fb[1]);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_CUBE_MAP_POSITIVE_X+face,cube,level);
  CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
  unsigned char pixels[256];unsigned size=level?1:8;read(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels);CHECK(glGetError()==0);
  for(unsigned y=0;y<size;++y)for(unsigned x=0;x<size;++x){auto* p=pixels+(y*size+x)*4;bool green=level?(face&1):y>=4;CHECK(p[0]==(green?0:255)&&p[1]==(green?255:0)&&p[2]==0&&p[3]==255);}
 }
 if(packed){
  glBindFramebuffer(GL_FRAMEBUFFER,fb[0]);glClearColor(257.f/1023,513.f/1023,769.f/1023,1);glClear(GL_COLOR_BUFFER_BIT);
  glCopyTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X,3,0,0,0,0,1,1);CHECK(glGetError()==0);
  glBindFramebuffer(GL_FRAMEBUFFER,fb[1]);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_CUBE_MAP_POSITIVE_X,cube,3);
  uint32_t raw=0;read(0,0,1,1,GL_RGBA,GL_UNSIGNED_INT_2_10_10_10_REV,&raw);CHECK(glGetError()==0);
  CHECK(raw==(257u|(513u<<10)|(769u<<20)|(3u<<30)));
 }
 glBindFramebuffer(GL_FRAMEBUFFER,0);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);
 glEnable(GL_SCISSOR_TEST);glScissor(0,0,1,1);glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);glDisable(GL_SCISSOR_TEST);
 glCopyTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X,3,0,0,0,0,1,1);CHECK(glGetError()==0);
 glBindFramebuffer(GL_FRAMEBUFFER,fb[1]);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_CUBE_MAP_POSITIVE_X,cube,3);
 unsigned char p[4];read(0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);CHECK(glGetError()==0&&p[0]==255&&p[1]==0&&p[2]==0&&p[3]==255);
 glBindFramebuffer(GL_READ_FRAMEBUFFER,fb[0]);
 glCopyTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X,3,1,0,0,0,1,1);CHECK(glGetError()==GL_INVALID_VALUE);
 glCopyTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X,4,0,0,0,0,1,1);CHECK(glGetError()==GL_INVALID_VALUE);
 GLint binding=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&binding);CHECK(binding==(GLint)fb[1]);
 CHECK(!cordial_gl_present());glDeleteFramebuffers(2,fb);glDeleteTextures(1,&cube);glDeleteTextures(1,&source);
 std::fprintf(out,"PASS cube copy packed=%d six faces/base/mip3/display orientation/bounds/bindings GPU pixels\n",packed);return 0;
}
static int native_frame_capture_test(FILE* out){
 int width,height;CHECK(!cordial_gl_geometry(&width,&height));glBindFramebuffer(GL_FRAMEBUFFER,0);
 glDisable(GL_SCISSOR_TEST);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);
 glEnable(GL_SCISSOR_TEST);glScissor(0,0,16,16);glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);glDisable(GL_SCISSOR_TEST);
 size_t bytes=(size_t)width*height*4;auto* pixels=static_cast<unsigned char*>(std::malloc(bytes));CHECK(pixels);
 CHECK(cordial_gl_read_frame(pixels,bytes));
 for(int y=0;y<height;++y)for(int x=0;x<width;++x){auto* p=pixels+((size_t)y*width+x)*4;bool red=x<16 && y>=height-16;CHECK(p[0]==(red?255:0) && p[1]==0 && p[2]==(red?0:255) && p[3]==255);}
 std::free(pixels);CHECK(glGetError()==0 && !cordial_gl_present());std::fprintf(out,"PASS full native frame readback and top-left orientation %dx%d\n",width,height);return 0;
}
static int thin_upload_test(FILE* out){
 for(unsigned width:{1u,7u,8u,9u,31u,64u,128u,257u,1024u})for(unsigned depth:{1u,3u,64u}){
  if(depth==64 && width!=128)continue;
  unsigned height=(width==1024||width==128)?width:width+2;
  GpaSurfaceContext c={};c.tilemode=GNM_TM_DISPLAY_1D_THIN;
  c.bitsperelement=32;c.numfragsperpixel=1;c.paddeddepth=1;
  c.paddedwidth=(width+7)&~7u;c.paddedheight=(height+7)&~7u;
  size_t slice=(size_t)c.paddedwidth*c.paddedheight*4,bytes=slice*depth;
  std::vector<unsigned char> source((size_t)width*height*depth*4),fast(bytes+32,0xa5),reference(bytes+32,0xa5);
  for(size_t i=0;i<source.size();++i)source[i]=(i*37+(i>>8)*19)&255;
  timespec start={},middle={},end={};clock_gettime(CLOCK_MONOTONIC,&start);
  for(unsigned z=0;z<depth;++z)for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
   uint64_t offset=0,bit=0;CHECK(sceGpaComputeSurfaceCoord(&offset,&bit,&c,x,y,0,0)==GPA_ERR_OK);
   CHECK(!bit && offset+4<=slice);
   std::memcpy(reference.data()+16+z*slice+offset,source.data()+(((size_t)z*height+y)*width+x)*4,4);
  }
  clock_gettime(CLOCK_MONOTONIC,&middle);
  CHECK(ps4glPackThin32(&c,width,height,depth,source.data(),fast.data()+16,bytes)==1);
  clock_gettime(CLOCK_MONOTONIC,&end);CHECK(fast==reference);
  if(width==1024){
   double ref=(middle.tv_sec-start.tv_sec)*1000.0+(middle.tv_nsec-start.tv_nsec)/1e6;
   double optimized=(end.tv_sec-middle.tv_sec)*1000.0+(end.tv_nsec-middle.tv_nsec)/1e6;
   std::fprintf(out,"THIN upload 1024x1024 depth=%u reference_ms=%.3f fast_ms=%.3f\n",depth,ref,optimized);
  }
  std::fill(fast.begin(),fast.end(),0xa5);
  timespec candidate_start={},candidate_end={};clock_gettime(CLOCK_MONOTONIC,&candidate_start);
  CHECK(ps4glPackThin32Mode(&c,width,height,depth,source.data(),fast.data()+16,bytes,1)==1);
  clock_gettime(CLOCK_MONOTONIC,&candidate_end);CHECK(fast==reference);
  if(width==128 && depth==64)std::fprintf(out,"THIN volume 128x128x64 old_ms=%.3f candidate_ms=%.3f\n",
    (end.tv_sec-middle.tv_sec)*1000.0+(end.tv_nsec-middle.tv_nsec)/1e6,
    (candidate_end.tv_sec-candidate_start.tv_sec)*1000.0+(candidate_end.tv_nsec-candidate_start.tv_nsec)/1e6);
  // Unsupported contexts and undersized destinations must remain untouched.
  std::fill(fast.begin(),fast.end(),0xa5);
  for(unsigned invalid=0;invalid<6;++invalid){
   GpaSurfaceContext bad=c;size_t capacity=bytes;unsigned w=width;
   switch(invalid){
    case 0:bad.tilemode=GNM_TM_DISPLAY_2D_THIN;break;
    case 1:bad.bitsperelement=16;break;
    case 2:bad.numfragsperpixel=2;break;
    case 3:bad.paddeddepth=2;break;
    case 4:capacity=bytes-1;break;
    case 5:w=c.paddedwidth+1;break;
   }
   CHECK(ps4glPackThin32(&bad,w,height,depth,source.data(),fast.data()+16,capacity)==0);
   CHECK(ps4glPackThin32Mode(&bad,w,height,depth,source.data(),fast.data()+16,capacity,1)==0);
   for(auto b:fast)CHECK(b==0xa5);
  }
 }
 std::fprintf(out,"PASS thin upload byte equivalence, edge tiles, volume slices, padding, guards and fallback\n");return 0;
}
// Both paths share upload ownership/budgets. Alternate them in one process;
// recording time excludes readback and is not a frame-rate benchmark.
static int direct_vertex_upload_test(FILE* out){
 auto* ctx=ps4glCurrentContext();auto direct=ctx->map_vertices;CHECK(direct);
 const unsigned original_descriptor_limit=ctx->descriptor_cache_limit;
 const unsigned original_upload_policy=ctx->upload_pages_transient,original_snapshot_pool=ctx->snapshot_pool_enabled,original_large=ctx->upload_pages_large;
 // End any frame inherited from the preceding fixture before counting acquires.
 CHECK(!cordial_gl_present());
 ctx->timing.enabled=1;const auto timing_before=ctx->timing;
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;layout(location=1) in vec4 value;out vec4 color;void main(){gl_Position=vec4(position,0,1);color=value;}";
 const char* fs="#version 300 es\nprecision highp float;in vec4 color;uniform float gain;out vec4 result;void main(){result=color*gain;}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);glUniform1f(glGetUniformLocation(program,"gain"),1.f);
 GLuint texture,fb,buffer;glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glGenFramebuffers(1,&fb);glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);
 glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);const GLfloat positions[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,0,0,nullptr);glEnableVertexAttribArray(0);glDisableVertexAttribArray(1);
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 constexpr unsigned rounds=8;
 for(unsigned round=0;round<rounds;++round){
  ctx->upload_pages_large=round>=6;
  ctx->snapshot_pool_enabled=round>=4;
  const auto record_reuses=ctx->snapshot_record_reuses;
  ctx->upload_pages_transient=round<2||round>=4;
  const auto page_creates=ctx->upload_page_creates,page_reuses=ctx->upload_page_reuses;
  ctx->descriptor_cache_limit=round<2?512:128;
  ctx->descriptor_cache_disabled=round==2||round==3;
  const auto reuses_before=ctx->descriptor_cache_reuses;
  const auto checked_before=ctx->upload_probe_checked, matches_before=ctx->upload_probe_matches;
  ctx->map_vertices=(round&1)?direct:nullptr;
  glViewport(0,0,8,16);glVertexAttrib4f(1,1,0,0,1);glDrawArrays(GL_TRIANGLES,0,3);
  if(round>=6){CHECK(ctx->recording.upload_page_count>0);CHECK(ctx->recording.upload_pages[0].size==4u*PS4GL_UPLOAD_PAGE_BYTES);}
  glFinish();
  timespec start{},end{};clock_gettime(CLOCK_MONOTONIC,&start);
  for(unsigned i=0;i<512;++i){
   glUniform1f(glGetUniformLocation(program,"gain"),(i&1)?1.f:((round&1)?0.25f:0.75f));
   glViewport((i&1)?8:0,0,8,16);glVertexAttrib4f(1,(i&1)?0:1,(i&1)?1:0,0,1);glDrawArrays(GL_TRIANGLES,0,3);
  }
  clock_gettime(CLOCK_MONOTONIC,&end);
  CHECK(ctx->upload_probe_checked-checked_before==((round&1)?513u:0u));
  CHECK(ctx->upload_probe_matches-matches_before==((round&1)?510u:0u));
  unsigned char pixels[2][4];read(4,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixels[0]);read(12,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixels[1]);
  const unsigned expected_red=(round&1)?64:191;
  std::fprintf(out,"DESCRIPTOR PIXELS round=%u left=%u,%u,%u,%u right=%u,%u,%u,%u expected_red_alpha=%u\n",round,pixels[0][0],pixels[0][1],pixels[0][2],pixels[0][3],pixels[1][0],pixels[1][1],pixels[1][2],pixels[1][3],expected_red);
  CHECK(glGetError()==0 && pixels[0][0]+1>=expected_red && pixels[0][0]<=expected_red+1 && pixels[0][1]==0 && pixels[1][0]==0 && pixels[1][1]==255 && pixels[0][3]+1>=expected_red && pixels[0][3]<=expected_red+1 && pixels[1][3]==255);
  CHECK(!cordial_gl_present());
  CHECK(ctx->upload_sample_count==0 && ctx->upload_sample_frame_bytes==0);
  if(round==5)CHECK(ctx->snapshot_record_reuses>record_reuses);
  if(ctx->upload_pages_transient)CHECK(ctx->upload_memory_bytes==0&&ctx->recording.upload_page_count==0);
  else CHECK(ctx->upload_memory_bytes>0&&ctx->upload_memory_bytes<=PS4GL_UPLOAD_RETAIN_BUDGET);
  if(round==3)CHECK(ctx->upload_page_creates==page_creates&&ctx->upload_page_reuses>page_reuses);
  if(round==1||round==5)CHECK(ctx->upload_page_creates>page_creates);
  std::fprintf(out,"PASS upload pages round=%u transient=%u reserved=%zu creates=%llu reuses=%llu immutable pixels\n",round,ctx->upload_pages_transient,ctx->upload_memory_bytes,(unsigned long long)(ctx->upload_page_creates-page_creates),(unsigned long long)(ctx->upload_page_reuses-page_reuses));
  CHECK(ctx->descriptor_cache_count<=ctx->descriptor_cache_limit);
  if(round<2)CHECK(ctx->descriptor_cache_count>128);
  if(ctx->descriptor_cache_disabled)CHECK(ctx->descriptor_cache_count==0&&ctx->descriptor_cache_reuses==reuses_before);
  else {CHECK(ctx->descriptor_cache_count>0);if(round==1||round==5)CHECK(ctx->descriptor_cache_reuses>reuses_before);}
  std::fprintf(out,"PASS descriptor retirement cache round=%u disabled=%u entries=%u reused=%llu immutable pixels\n",round,ctx->descriptor_cache_disabled,ctx->descriptor_cache_count,(unsigned long long)(ctx->descriptor_cache_reuses-reuses_before));
  double ms=(end.tv_sec-start.tv_sec)*1000.0+(end.tv_nsec-start.tv_nsec)/1e6;
  std::fprintf(out,"PASS vertex upload path=%s round=%u immutable pixels 512 draws recording_ms=%.3f\n",(round&1)?"direct":"copy",round,ms);
 }
 CHECK(ctx->timing.calls[PS4GL_TIME_DRAW]-timing_before.calls[PS4GL_TIME_DRAW]==rounds*513);
 CHECK(ctx->timing.calls[PS4GL_TIME_PACK]-timing_before.calls[PS4GL_TIME_PACK]==rounds*513);
 CHECK(ctx->timing.calls[PS4GL_TIME_PRESENT]-timing_before.calls[PS4GL_TIME_PRESENT]==rounds);
 CHECK(ctx->timing.us[PS4GL_TIME_WAIT]>timing_before.us[PS4GL_TIME_WAIT]);
 auto phase_calls=[&](unsigned phase){return ctx->timing.calls[phase]-timing_before.calls[phase];};
 CHECK(phase_calls(PS4GL_TIME_QUEUE_PRESENT)==rounds);
 CHECK(phase_calls(PS4GL_TIME_FLIP_SUBMIT)==rounds&&phase_calls(PS4GL_TIME_FLIP_EVENT_WAIT)==rounds);
 CHECK(phase_calls(PS4GL_TIME_FLIP_TO_COMPLETE)==rounds&&phase_calls(PS4GL_TIME_FLIP_WAKEUP)==rounds);
 CHECK(!ctx->present_trace_errors&&!ctx->fence_status_errors);
 CHECK(phase_calls(PS4GL_TIME_ACQUIRE)==rounds&&phase_calls(PS4GL_TIME_ACQUIRE_WAIT)==rounds);
 CHECK(phase_calls(PS4GL_TIME_QUEUE_SUBMIT)==phase_calls(PS4GL_TIME_WAIT));
 CHECK(phase_calls(PS4GL_TIME_COMMAND_END)<=phase_calls(PS4GL_TIME_QUEUE_SUBMIT));
 CHECK(phase_calls(PS4GL_TIME_QUERY_COMPLETE)==phase_calls(PS4GL_TIME_QUEUE_SUBMIT));
 // Each frame was already submitted for readback; present must not resubmit it.
 CHECK(phase_calls(PS4GL_TIME_PRESENT_SUBMIT)==0);
 const auto present_before=ctx->timing;
 glDrawArrays(GL_TRIANGLES,0,3);CHECK(!cordial_gl_present());
 CHECK(ctx->timing.calls[PS4GL_TIME_PRESENT_SUBMIT]==present_before.calls[PS4GL_TIME_PRESENT_SUBMIT]+1);
 CHECK(ctx->timing.calls[PS4GL_TIME_QUEUE_PRESENT]==present_before.calls[PS4GL_TIME_QUEUE_PRESENT]+1);
 std::fprintf(out,"PRESENT BOUNDARY single_triangle queue_submit_us=%llu fence_wait_us=%llu present_us=%llu flip_submit_us=%llu event_wait_us=%llu submit_to_flip_us=%llu wakeup_us=%llu errors=%llu\n",
  (unsigned long long)(ctx->timing.us[PS4GL_TIME_QUEUE_SUBMIT]-present_before.us[PS4GL_TIME_QUEUE_SUBMIT]),
  (unsigned long long)(ctx->timing.us[PS4GL_TIME_WAIT]-present_before.us[PS4GL_TIME_WAIT]),
  (unsigned long long)(ctx->timing.us[PS4GL_TIME_QUEUE_PRESENT]-present_before.us[PS4GL_TIME_QUEUE_PRESENT]),
  (unsigned long long)(ctx->timing.us[PS4GL_TIME_FLIP_SUBMIT]-present_before.us[PS4GL_TIME_FLIP_SUBMIT]),
  (unsigned long long)(ctx->timing.us[PS4GL_TIME_FLIP_EVENT_WAIT]-present_before.us[PS4GL_TIME_FLIP_EVENT_WAIT]),
  (unsigned long long)(ctx->timing.us[PS4GL_TIME_FLIP_TO_COMPLETE]-present_before.us[PS4GL_TIME_FLIP_TO_COMPLETE]),
  (unsigned long long)(ctx->timing.us[PS4GL_TIME_FLIP_WAKEUP]-present_before.us[PS4GL_TIME_FLIP_WAKEUP]),(unsigned long long)ctx->present_trace_errors);

 // Repeated minimal frames isolate presentation pacing from scene complexity.
 const auto minimal_before=ctx->timing;uint64_t present_min=UINT64_MAX,present_max=0;
 for(unsigned sample=0;sample<30;++sample){
  const auto before=ctx->timing.us[PS4GL_TIME_QUEUE_PRESENT];
  glDrawArrays(GL_TRIANGLES,0,3);CHECK(!cordial_gl_present());
  const auto elapsed=ctx->timing.us[PS4GL_TIME_QUEUE_PRESENT]-before;
  present_min=std::min(present_min,elapsed);present_max=std::max(present_max,elapsed);
 }
 CHECK(!ctx->present_trace_errors&&!ctx->fence_status_errors);
 CHECK(ctx->timing.calls[PS4GL_TIME_FLIP_TO_COMPLETE]-minimal_before.calls[PS4GL_TIME_FLIP_TO_COMPLETE]==30);
 std::fprintf(out,"PRESENT MINIMAL frames=30");
 const unsigned phases[]={PS4GL_TIME_QUEUE_SUBMIT,PS4GL_TIME_WAIT,PS4GL_TIME_QUEUE_PRESENT,PS4GL_TIME_FLIP_SUBMIT,PS4GL_TIME_FLIP_EVENT_WAIT,PS4GL_TIME_FLIP_TO_COMPLETE,PS4GL_TIME_FLIP_WAKEUP};
 const char* names[]={"queue_submit","fence_wait","present","flip_submit","event_wait","submit_to_flip","wakeup"};
 for(unsigned i=0;i<7;++i)std::fprintf(out," %s_us=%llu",names[i],(unsigned long long)(ctx->timing.us[phases[i]]-minimal_before.us[phases[i]]));
 std::fprintf(out," present_min_us=%llu present_max_us=%llu errors=%llu\n",(unsigned long long)present_min,(unsigned long long)present_max,(unsigned long long)ctx->present_trace_errors);
 ctx->timing.enabled=0;const auto disabled=ctx->timing;const auto probe_disabled=ctx->upload_probe_draws;
 glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==0 && !cordial_gl_present());
 CHECK(!std::memcmp(&disabled,&ctx->timing,sizeof(disabled)));
 CHECK(ctx->upload_probe_draws==probe_disabled);
 std::fprintf(out,"PASS bounded exact upload duplicate counts, retirement reset and disabled control\n");
 std::fprintf(out,"PASS frame phase timing counts, elapsed fence wait and disabled control\n");
 ctx->upload_pages_transient=original_upload_policy;ctx->snapshot_pool_enabled=original_snapshot_pool;ctx->upload_pages_large=original_large;
 ctx->descriptor_cache_limit=original_descriptor_limit;
 ctx->map_vertices=direct;glDisableVertexAttribArray(0);glUseProgram(0);glDeleteProgram(program);glDeleteBuffers(1,&buffer);glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fb);glDeleteTextures(1,&texture);
 return 0;
}
// Reproduce menu-layout pollution at a tiny capacity, with real native pixels.
static int descriptor_replacement_test(FILE* out){
 auto* ctx=ps4glCurrentContext();CHECK(ctx);CHECK(!cordial_gl_present());
 const auto old_limit=ctx->descriptor_cache_limit,old_disabled=ctx->descriptor_cache_disabled;
 const auto old_policy=ctx->descriptor_cache_keep_first;
 ctx->descriptor_cache_disabled=1;glClear(GL_COLOR_BUFFER_BIT);CHECK(!cordial_gl_present());
 CHECK(ctx->descriptor_cache_count==0);ctx->descriptor_cache_disabled=0;
 ctx->descriptor_cache_limit=2;ctx->descriptor_cache_keep_first=1;
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;uniform float gain;out vec4 color;void main(){color=vec4(gain,0,0,1);}";
 GLuint programs[3];for(auto& p:programs){p=compile_program(out,vs,fs);CHECK(p);}
 GLuint vao,vbo,tex,fb;glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);
 const float positions[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,0,0,nullptr);glEnableVertexAttribArray(0);
 glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glGenFramebuffers(1,&fb);glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);glViewport(0,0,16,16);
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 auto draw=[&](unsigned i,float gain)->int{
  glUseProgram(programs[i]);glUniform1f(glGetUniformLocation(programs[i],"gain"),gain);glDrawArrays(GL_TRIANGLES,0,3);
  unsigned char pixel[4];read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
  unsigned expected=(unsigned)(gain*255.f+0.5f);CHECK(pixel[0]+1>=expected&&pixel[0]<=expected+1&&pixel[1]==0&&pixel[3]==255);
  CHECK(glGetError()==GL_NO_ERROR);CHECK(!cordial_gl_present());CHECK(ctx->descriptor_cache_count<=2);return 0;
 };
 CHECK(!draw(0,.25f));CHECK(!draw(1,.75f));CHECK(ctx->descriptor_cache_count==2);
 auto misses=ctx->descriptor_cache_misses;CHECK(!draw(2,.25f));CHECK(!draw(2,.75f));CHECK(ctx->descriptor_cache_misses==misses+2);
 ctx->descriptor_cache_keep_first=0;misses=ctx->descriptor_cache_misses;auto hits=ctx->descriptor_cache_reuses;
 CHECK(!draw(2,.25f));CHECK(!draw(2,.75f));CHECK(!draw(1,.25f));
 CHECK(ctx->descriptor_cache_misses==misses+1&&ctx->descriptor_cache_reuses==hits+2);
 CHECK(!draw(0,.75f));CHECK(ctx->descriptor_cache_misses==misses+2);
 ctx->descriptor_cache_limit=old_limit;ctx->descriptor_cache_disabled=old_disabled;ctx->descriptor_cache_keep_first=old_policy;
 glDeleteBuffers(1,&vbo);glDeleteVertexArrays(1,&vao);glUseProgram(0);for(auto p:programs)glDeleteProgram(p);
 glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fb);glDeleteTextures(1,&tex);
 std::fprintf(out,"PASS descriptor oldest-completed replacement, stale-layout control, retained live layout and uniform pixels\n");return 0;
}
static int upload_page_budget_test(FILE* out){
 auto* ctx=ps4glCurrentContext();CHECK(ctx&&ctx->map_vertices&&ctx->begin_frame);
 const auto original_policy=ctx->upload_pages_transient;
 CHECK(!cordial_gl_present());ctx->upload_pages_transient=0;
 CHECK(ctx->begin_frame(ctx));
 for(unsigned i=0;i<32;++i)CHECK(ctx->map_vertices(ctx,PS4GL_UPLOAD_PAGE_BYTES,0,0));
 CHECK(!cordial_gl_present());CHECK(ctx->upload_memory_bytes==PS4GL_UPLOAD_RETAIN_BUDGET&&ctx->recording.upload_page_count==32);
 CHECK(ctx->begin_frame(ctx));
 // All cached pages are unused by this submission and must yield to this
 // allocation, without exceeding the existing total reservation cap.
 CHECK(ctx->map_vertices(ctx,PS4GL_UPLOAD_BUDGET,0,0));
 CHECK(ctx->upload_memory_bytes==PS4GL_UPLOAD_BUDGET&&ctx->recording.upload_page_count==1);
 CHECK(!ctx->map_vertices(ctx,1,0,0));CHECK(glGetError()==GL_OUT_OF_MEMORY);
 CHECK(ctx->upload_memory_bytes==PS4GL_UPLOAD_BUDGET);
 CHECK(!cordial_gl_present());CHECK(ctx->upload_memory_bytes==0&&ctx->recording.upload_page_count==0);
 const auto original_large=ctx->upload_pages_large;ctx->upload_pages_large=1;ctx->upload_pages_transient=1;
 CHECK(ctx->begin_frame(ctx));
 CHECK(ctx->map_vertices(ctx,PS4GL_UPLOAD_BUDGET-PS4GL_UPLOAD_PAGE_BYTES,0,0));
 CHECK(ctx->map_vertices(ctx,1,0,0));
 CHECK(ctx->recording.upload_page_count==2 && ctx->recording.upload_pages[1].size==PS4GL_UPLOAD_PAGE_BYTES);
 CHECK(ctx->upload_memory_bytes==PS4GL_UPLOAD_BUDGET);
 CHECK(!ctx->map_vertices(ctx,PS4GL_UPLOAD_PAGE_BYTES,0,0));CHECK(glGetError()==GL_OUT_OF_MEMORY);
 CHECK(!cordial_gl_present());CHECK(ctx->upload_memory_bytes==0&&ctx->recording.upload_page_count==0);
 ctx->upload_pages_large=original_large;ctx->upload_pages_transient=original_policy;
 std::fprintf(out,"PASS transient 4MiB policy falls back to 1MiB at reservation ceiling and preserves budget failure\n");
 std::fprintf(out,"PASS upload retention32MiB, reclaim unused pages for256MiB, active budget guard, large-page retirement\n");return 0;
}
// Analytic derivatives and smooth coverage across every quad parity.
// Keep the CPU float magnitude explicit: this SDK's std::abs resolves to int.
static int fragment_derivative_test(FILE* out){
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;out vec2 coord;void main(){coord=(position+1.0)*32.0;gl_Position=vec4(position,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;in vec2 coord;uniform vec2 slope;uniform int source;out vec4 result;void main(){vec2 p=source==0?coord:gl_FragCoord.xy;float v=dot(p,slope);float width=max(4.0*fwidth(v),0.25);float coverage=smoothstep(-width,width,abs(p.x-32.0)-10.0);result=vec4(abs(dFdx(v)),abs(dFdy(v)),fwidth(v),coverage);}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);
 GLuint texture,fb,buffer;glGenTextures(1,&texture);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texture);
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,64,64,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glGenFramebuffers(1,&fb);glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 const float positions[]={-1,-1,3,-1,-1,3};glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,0,0,nullptr);glEnableVertexAttribArray(0);
 glViewport(0,0,64,64);glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_SCISSOR_TEST);glDisable(GL_CULL_FACE);glColorMask(1,1,1,1);
 const float slopes[][2]={{.125f,0},{0,.25f},{-.125f,.25f}};
 unsigned checked=0;
 for(int source=0;source<2;++source)for(const auto& slope:slopes){
  glUniform1i(glGetUniformLocation(program,"source"),source);glUniform2f(glGetUniformLocation(program,"slope"),slope[0],slope[1]);glDrawArrays(GL_TRIANGLES,0,3);glFinish();
  unsigned char pixels[64*64*4];glReadPixels(0,0,64,64,GL_RGBA,GL_UNSIGNED_BYTE,pixels);CHECK(glGetError()==GL_NO_ERROR);
  float dx=slope[0]<0?-slope[0]:slope[0],dy=slope[1]<0?-slope[1]:slope[1];int expected[]={int(dx*255+.5f),int(dy*255+.5f),int((dx+dy)*255+.5f),255};
  for(int y=4;y<60;++y)for(int x=4;x<60;++x){float width=std::max(4*(dx+dy),.25f);float delta=float(x)+.5f-32;float distance=(delta<0?-delta:delta)-10;float t=std::clamp((distance+width)/(2*width),0.0f,1.0f);expected[3]=int(t*t*(3-2*t)*255+.5f);const auto* q=pixels+(y*64+x)*4;for(int c=0;c<4;++c)if(std::abs(int(q[c])-expected[c])>1){std::fprintf(out,"DERIVATIVE source=%d slope=%g,%g xy=%d,%d channel=%d got=%u expected=%d distance=%g width=%g t=%g\n",source,slope[0],slope[1],x,y,c,q[c],expected[c],distance,width,t);CHECK(false);}++checked;}
 }
 glDisableVertexAttribArray(0);glBindBuffer(GL_ARRAY_BUFFER,0);glUseProgram(0);glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteBuffers(1,&buffer);glDeleteFramebuffers(1,&fb);glDeleteTextures(1,&texture);glDeleteProgram(program);
 std::fprintf(out,"PASS analytic dFdx/dFdy/fwidth/smoothstep coverage varying/FragCoord all quad parities pixels=%u\n",checked);return 0;
}
// Implicit samples inside divergent flow move coordinates into strict WQM.
// An asymmetric texture exposes selecting component zero for both axes.
static int divergent_texture_coordinate_test(FILE* out){
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;out vec2 uv;uniform int swapped;void main(){vec2 p=swapped==0?position:position.yx;uv=(p+1.0)*0.5;gl_Position=vec4(position,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;in vec2 uv;uniform sampler2D image;out vec4 result;void main(){if(uv.x+uv.y>0.5)result=texture(image,uv);else result=vec4(0,0,0,1);}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);
 GLuint target,fb,buffer,texture;glActiveTexture(GL_TEXTURE0);glGenTextures(1,&target);glBindTexture(GL_TEXTURE_2D,target);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glGenFramebuffers(1,&fb);glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 unsigned char data[16*16*4];for(int y=0;y<16;++y)for(int x=0;x<16;++x){auto* q=data+(y*16+x)*4;q[0]=x*16;q[1]=y*16;q[2]=37;q[3]=255;}
 glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,data);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);glUniform1i(glGetUniformLocation(program,"image"),0);
 const float positions[]={-1,-1,3,-1,-1,3};glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,0,0,nullptr);glEnableVertexAttribArray(0);
 glViewport(0,0,16,16);glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_SCISSOR_TEST);glDisable(GL_CULL_FACE);glColorMask(1,1,1,1);
 unsigned checked=0;
 for(int swapped=0;swapped<2;++swapped){glUniform1i(glGetUniformLocation(program,"swapped"),swapped);glDrawArrays(GL_TRIANGLES,0,3);glFinish();unsigned char pixels[16*16*4];glReadPixels(0,0,16,16,GL_RGBA,GL_UNSIGNED_BYTE,pixels);CHECK(glGetError()==GL_NO_ERROR);
  for(int y=1;y<15;++y)for(int x=1;x<15;++x){if(x+y<10)continue;const auto* q=pixels+(y*16+x)*4;int expected[]={16*(swapped?y:x),16*(swapped?x:y),37,255};for(int c=0;c<4;++c)if(std::abs(int(q[c])-expected[c])>1){std::fprintf(out,"WQM COORD swapped=%d xy=%d,%d channel=%d got=%u expected=%d\n",swapped,x,y,c,q[c],expected[c]);CHECK(false);}++checked;}
 }
 glDisableVertexAttribArray(0);glBindBuffer(GL_ARRAY_BUFFER,0);glUseProgram(0);glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteBuffers(1,&buffer);glDeleteFramebuffers(1,&fb);glDeleteTextures(1,&target);glDeleteTextures(1,&texture);glDeleteProgram(program);
 std::fprintf(out,"PASS divergent texture coordinate components pixels=%u\n",checked);return 0;
}
// Compare exact-copy and scalar packing byte for byte, including mixed
// fallback attributes, unaligned offsets, padding and all component widths.
static int packed_cache_test(FILE* out,unsigned scan,unsigned recycle=0){
 auto* previous=ps4glCurrentContext();auto* ctx=(PS4GLContext*)std::calloc(1,sizeof(PS4GLContext));
 auto* p=(PS4GLProgram*)std::calloc(1,sizeof(PS4GLProgram));CHECK(ctx&&p&&ps4glInit(ctx,16,16));ps4glMakeCurrent(ctx);
 ctx->pack_invalidation_scan=scan;ctx->timing.enabled=1;ctx->timing.detail_pack=scan;
 ctx->cpu_packed_recycle=recycle;
 unsigned count=8192;std::vector<float> source(count*4+4,0.25f),reference(count*8),cached(count*8);
 GLuint buffer;glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);glBufferData(GL_ARRAY_BUFFER,source.size()*sizeof(float),source.data(),GL_STATIC_DRAW);
 glVertexAttribPointer(0,4,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 p->components[0]=p->components[1]=4;p->input_types[0]=p->input_types[1]=GL_FLOAT;p->vertex_stride=32;
 auto compare=[&]{
  ctx->pack_cache_enabled=0;if(!ps4glPackVertices(ctx,p,count,reference.data()))return false;
  ctx->pack_cache_enabled=1;if(!ps4glPackVertices(ctx,p,count,cached.data())||cached!=reference)return false;
  auto hits=ctx->pack_cache_hits;
  return ps4glPackVertices(ctx,p,count,cached.data())&&cached==reference&&ctx->pack_cache_hits==hits+1;
 };
 CHECK(compare());CHECK(ctx->attribs[0].object->packed_references==1);
 // An unrelated uniform write must preserve the cached vertex data and hit.
 GLuint unrelated;glGenBuffers(1,&unrelated);glBindBuffer(GL_UNIFORM_BUFFER,unrelated);
 glBufferData(GL_UNIFORM_BUFFER,16,nullptr,GL_DYNAMIC_DRAW);
 auto scans=ctx->pack_invalidation_scans,skips=ctx->pack_invalidation_skips;
 float uniform_value=3;glBufferSubData(GL_UNIFORM_BUFFER,0,4,&uniform_value);
 CHECK(ctx->pack_invalidation_scans==scans+scan && ctx->pack_invalidation_skips==skips+!scan);CHECK(compare());
 glDeleteBuffers(1,&unrelated);
 // One object referenced by two attributes must survive eviction bookkeeping.
 glVertexAttribPointer(1,4,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(1);CHECK(compare());
 CHECK(ctx->attribs[0].object->packed_references==3);ps4glClearPackedCache(ctx);
 CHECK(!ctx->attribs[0].object->packed_references);glDisableVertexAttribArray(1);CHECK(compare());
 float value=0.75f;glBufferSubData(GL_ARRAY_BUFFER,0,sizeof(value),&value);CHECK(compare());
 auto* mapped=(float*)glMapBufferRange(GL_ARRAY_BUFFER,0,16,GL_MAP_WRITE_BIT);CHECK(mapped);mapped[0]=0.5f;CHECK(glUnmapBuffer(GL_ARRAY_BUFFER));CHECK(compare());
 mapped=(float*)glMapBufferRange(GL_ARRAY_BUFFER,0,16,GL_MAP_WRITE_BIT|GL_MAP_FLUSH_EXPLICIT_BIT);CHECK(mapped);mapped[0]=0.125f;glFlushMappedBufferRange(GL_ARRAY_BUFFER,0,4);mapped[0]=0.875f;CHECK(glUnmapBuffer(GL_ARRAY_BUFFER));CHECK(compare());CHECK(cached[0]==0.125f);
 GLuint other;glGenBuffers(1,&other);glBindBuffer(GL_COPY_READ_BUFFER,other);value=0.625f;glBufferData(GL_COPY_READ_BUFFER,4,&value,GL_STATIC_DRAW);glCopyBufferSubData(GL_COPY_READ_BUFFER,GL_ARRAY_BUFFER,0,0,4);CHECK(compare());CHECK(cached[0]==value);
 glBufferData(GL_ARRAY_BUFFER,source.size()*sizeof(float),source.data(),GL_STATIC_DRAW);CHECK(compare());
 glVertexAttribPointer(0,4,GL_FLOAT,GL_FALSE,16,(void*)16);CHECK(compare());
 glVertexAttrib4f(1,9,8,7,6);CHECK(compare());CHECK(cached[4]==9);
 glVertexAttribDivisor(0,2);CHECK(compare());glVertexAttribDivisor(0,0);
 p->input_types[0]=GL_UNSIGNED_INT;glVertexAttribIPointer(0,4,GL_UNSIGNED_INT,16,nullptr);CHECK(compare());
 p->input_types[0]=GL_FLOAT;glVertexAttribPointer(0,4,GL_UNSIGNED_BYTE,GL_TRUE,16,nullptr);CHECK(compare());
 CHECK(glMapBufferRange(GL_ARRAY_BUFFER,0,16,GL_MAP_READ_BIT));auto hits=ctx->pack_cache_hits;
 CHECK(!ps4glPackVertices(ctx,p,count,cached.data()));CHECK(glGetError()==GL_INVALID_OPERATION&&ctx->pack_cache_hits==hits);CHECK(glUnmapBuffer(GL_ARRAY_BUFFER));CHECK(compare());
 glDeleteBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);glBufferData(GL_ARRAY_BUFFER,source.size()*sizeof(float),source.data(),GL_STATIC_DRAW);glVertexAttribPointer(0,4,GL_FLOAT,GL_FALSE,0,nullptr);CHECK(compare());
 GLuint retained;glGenVertexArrays(1,&retained);glBindVertexArray(retained);
 glVertexAttribPointer(0,4,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);CHECK(compare());
 auto* old_object=ctx->attribs[0].object;glBindVertexArray(0);glDeleteBuffers(1,&buffer);
 glBindBuffer(GL_ARRAY_BUFFER,buffer);glBufferData(GL_ARRAY_BUFFER,source.size()*sizeof(float),source.data(),GL_STATIC_DRAW);
 glVertexAttribPointer(0,4,GL_FLOAT,GL_FALSE,0,nullptr);value=0.875f;glBufferSubData(GL_ARRAY_BUFFER,0,4,&value);
 CHECK(ctx->attribs[0].object!=old_object);CHECK(compare());CHECK(cached[0]==value);
 glBindVertexArray(retained);CHECK(compare());CHECK(cached[0]==0.25f);
 glDeleteVertexArrays(1,&retained);CHECK(compare());CHECK(cached[0]==value);
 ps4glClearPackedCache(ctx);count=2048;reference.resize(count*8);cached.resize(count*8);
 for(unsigned i=0;i<520;++i){glVertexAttrib4f(1,(float)i,0,0,1);CHECK(compare());CHECK(ctx->pack_cache_bytes<=64u*1024u*1024u);}
 CHECK(ctx->pack_cache_bytes==512u*65536u);CHECK(ctx->attribs[0].object->packed_references==512);
 ps4glClearPackedCache(ctx);
 constexpr unsigned large_count=262144;source.resize(large_count*4,0.25f);cached.resize(large_count*8);
 glBufferData(GL_ARRAY_BUFFER,source.size()*sizeof(float),source.data(),GL_STATIC_DRAW);
 for(unsigned i=0;i<10;++i){
  glVertexAttrib4f(1,(float)i,0,0,1);CHECK(ps4glPackVertices(ctx,p,large_count,cached.data()));
  CHECK(cached[4]==(float)i&&cached[cached.size()-4]==(float)i);
  CHECK(ctx->pack_cache_bytes<=64u*1024u*1024u);
 }
 CHECK(ctx->pack_cache_bytes==64u*1024u*1024u);
 for(unsigned phase=PS4GL_TIME_PACK_LOOKUP;phase<=PS4GL_TIME_PACK_COPY;++phase)
  CHECK((ctx->timing.calls[phase]>0)==!!scan);
 for(unsigned phase=PS4GL_TIME_PACK_EXACT;phase<=PS4GL_TIME_PACK_CONVERT;++phase)
  CHECK((ctx->timing.calls[phase]>0)==!!scan);
 CHECK(ctx->pack_cache_invalidations>=6);
 CHECK((ctx->cpu_packed_reuses>0)==!!recycle);
 ps4glClearPackedCache(ctx);CHECK(!ctx->pack_cache_bytes&&!ctx->packed_cache&&!ctx->pack_cache_pool_bytes);
 for(const auto& b:ctx->buffers)CHECK(!b.packed_references);
 glDeleteBuffers(1,&other);glDeleteBuffers(1,&buffer);ps4glDestroyBuffers(ctx);ps4glMakeCurrent(previous);std::free(p);std::free(ctx);
 std::fprintf(out,"PASS packed cache byte controls, data/subdata/copy/map/flush/reused names/layout/constants/instance/mapped-source rejection/slot bound/cleanup scan=%u\n",scan);return 0;
}
static int typed_pack_test(FILE* out){
 auto* ctx=(PS4GLContext*)std::calloc(1,sizeof(PS4GLContext));
 auto* p=(PS4GLProgram*)std::calloc(1,sizeof(PS4GLProgram));CHECK(ctx&&p);
 unsigned char source[8193];for(unsigned i=0;i<sizeof(source);++i)source[i]=(unsigned char)(i*73+19);
 const uint32_t edges[]={0,1,0xffffffffu,0x80000000u,0x7fffffffu,0x80008000u,0x7fff7fffu,0x01000001u,0x7fc00001u,0x80000001u};
 for(unsigned i=0;i<sizeof(edges)/sizeof(edges[0]);++i)std::memcpy(source+1+i*17,&edges[i],4);
 PS4GLBuffer buffer={};buffer.created=1;buffer.data=source;buffer.size=sizeof(source);
 std::vector<unsigned char> reference(257*16),fast(reference.size());
 const GLenum types[]={GL_BYTE,GL_UNSIGNED_BYTE,GL_SHORT,GL_UNSIGNED_SHORT,GL_INT,GL_UNSIGNED_INT,GL_FLOAT};
 ctx->timing.enabled=1;auto& a=ctx->attribs[0];a.enabled=1;a.object=&buffer;a.offset=1;a.stride=17;
 for(GLenum type:types)for(unsigned integer=0;integer<3;++integer)for(unsigned norm=0;norm<2;++norm)
 for(unsigned input=1;input<=4;++input)for(unsigned output=1;output<=4;++output){
  if(integer&&type==GL_FLOAT)continue;
  a.type=type;a.size=input;a.integer=!!integer;a.normalized=norm;
  p->components[0]=output;p->vertex_stride=output*4;p->input_types[0]=integer?(integer==1?GL_INT:GL_UNSIGNED_INT):GL_FLOAT;
  ctx->pack_scalar=1;CHECK(ps4glPackVertices(ctx,p,257,reference.data()));
  ctx->pack_scalar=0;ctx->pack_typed=1;CHECK(ps4glPackVertices(ctx,p,257,fast.data()));
  CHECK(!std::memcmp(reference.data(),fast.data(),257*output*4));
 }
 CHECK(ctx->pack_typed_bytes>0);
 a.type=GL_SHORT;a.integer=0;a.normalized=1;a.size=3;a.divisor=2;
 p->components[0]=4;p->vertex_stride=16;p->input_types[0]=GL_FLOAT;
 ctx->pack_scalar=1;CHECK(ps4glPackVertices(ctx,p,257,reference.data()));
 auto before=ctx->pack_typed_bytes;ctx->pack_scalar=0;CHECK(ps4glPackVertices(ctx,p,257,fast.data()));
 CHECK(reference==fast&&ctx->pack_typed_bytes==before);
 std::free(p);std::free(ctx);std::fprintf(out,"PASS typed packing all formats, normalized/raw, float/signed/unsigned outputs, widths/defaults, unaligned inputs and instance fallback\n");return 0;
}
static int unorm8_pack_test(FILE* out){
 auto* ctx=(PS4GLContext*)std::calloc(1,sizeof(PS4GLContext));
 auto* p=(PS4GLProgram*)std::calloc(1,sizeof(PS4GLProgram));CHECK(ctx&&p);
 unsigned char source[4097];for(unsigned i=0;i<sizeof(source);++i)source[i]=(unsigned char)i;
 PS4GLBuffer buffer={};buffer.created=1;buffer.data=source;buffer.size=sizeof(source);
 std::vector<unsigned char> reference(256*16),fast(reference.size());
 ctx->timing.enabled=1;auto& a=ctx->attribs[0];a.enabled=1;a.object=&buffer;a.offset=1;
 a.type=GL_UNSIGNED_BYTE;a.normalized=1;p->input_types[0]=GL_FLOAT;
 for(unsigned width=1;width<=4;++width){
  a.size=width;a.stride=5;p->components[0]=width;p->vertex_stride=width*4;
  ctx->pack_unorm8=0;CHECK(ps4glPackVertices(ctx,p,256,reference.data()));
  auto before=ctx->pack_unorm8_bytes;ctx->pack_unorm8=1;
  CHECK(ps4glPackVertices(ctx,p,256,fast.data()));
  CHECK(!std::memcmp(reference.data(),fast.data(),256*width*4));
  CHECK(ctx->pack_unorm8_bytes==before+256*width*4);
 }
 // Mismatched reflected width and instanced sources retain the generic path.
 for(unsigned mode=0;mode<2;++mode){
  a.size=mode?4:3;a.divisor=mode?2:0;
  ctx->pack_unorm8=0;CHECK(ps4glPackVertices(ctx,p,256,reference.data()));
  auto before=ctx->pack_unorm8_bytes;ctx->pack_unorm8=1;CHECK(ps4glPackVertices(ctx,p,256,fast.data()));
  CHECK(reference==fast&&ctx->pack_unorm8_bytes==before);
 }
 std::free(p);std::free(ctx);std::fprintf(out,"PASS UNORM8 all 256 values, 1-4 widths, unaligned strides, defaults and instance fallback\n");return 0;
}
static int exact_vertex_pack_test(FILE* out){
 auto* ctx=(PS4GLContext*)std::calloc(1,sizeof(PS4GLContext));
 auto* p=(PS4GLProgram*)std::calloc(1,sizeof(PS4GLProgram));CHECK(ctx&&p);
 unsigned char source[4096];for(unsigned i=0;i<sizeof(source);++i)source[i]=(unsigned char)(i*73+19);
 PS4GLBuffer buffer={};buffer.created=1;buffer.data=source;buffer.size=sizeof(source);
 unsigned char scalar[33*40],fast[33*40];
 for(unsigned mode=0;mode<6;++mode){
  p->vertex_stride=40;
  for(unsigned i=0;i<4;++i){
   p->components[i]=i+1;p->input_types[i]=mode==1?GL_UNSIGNED_INT:GL_FLOAT;
   auto& a=ctx->attribs[i];a={};a.enabled=1;a.object=&buffer;a.offset=1+i*16;a.stride=80;a.size=i+1;
   a.type=mode==1?GL_UNSIGNED_INT:GL_FLOAT;a.integer=mode==1;
   a.constant[3]=1;a.iconstant[3]=1;
   if(mode==2&&i==1){a.type=GL_UNSIGNED_BYTE;a.normalized=1;}
   if(mode==3&&i==2)a.enabled=0;
   if(mode==4&&i==1)a.divisor=2;
   if(mode==5&&i==2)a.size=1;
  }
  std::memset(scalar,0xa5,sizeof(scalar));std::memset(fast,0x5a,sizeof(fast));
  ctx->pack_scalar=1;CHECK(ps4glPackVertices(ctx,p,33,scalar));
  ctx->pack_scalar=0;CHECK(ps4glPackVertices(ctx,p,33,fast));
  CHECK(!std::memcmp(scalar,fast,sizeof(scalar)));
 }
 std::free(p);std::free(ctx);
 std::fprintf(out,"PASS exact vertex packing scalar comparison, widths, unaligned mixed fallback layouts\n");return 0;
}
// Fill the byte budget with valid but subsequently unused images. Retention
// must recover space for the new working set without changing sampled pixels.
static int texture_lookup_hint_test(FILE* out){
 auto* ctx=(PS4GLContext*)std::calloc(1,sizeof(PS4GLContext));CHECK(ctx);
 ctx->recording.snapshots=(PS4GLSnapshot*)std::calloc(2,sizeof(PS4GLSnapshot));CHECK(ctx->recording.snapshots);ctx->timing.enabled=1;
 // Fake sampler identities are compared only; no GPU operation owns these records.
 PS4GLTexture source={};source.name=1;source.revision=7;source.min_filter=GL_NEAREST;source.mag_filter=GL_LINEAR;
 source.wrap_s=source.wrap_t=source.wrap_r=GL_CLAMP_TO_EDGE;
 auto record=[](const PS4GLTexture& t){PS4GLTextureSnapshot r={};r.sampler=(VkSampler)(uintptr_t)1;r.source_name=t.name;r.source_revision=t.revision;r.source_target=t.render_target;r.min_filter=t.min_filter;r.mag_filter=t.mag_filter;r.wrap_s=t.wrap_s;r.wrap_t=t.wrap_t;r.wrap_r=t.wrap_r;return r;};
 for(unsigned scan=0;scan<2;++scan){
  ctx->texture_lookup_scan=scan;ctx->texture_cache_epoch=42;
  std::memset(ctx->texture_cache,0,sizeof(ctx->texture_cache));std::memset(ctx->recording.snapshots,0,2*sizeof(PS4GLSnapshot));ctx->recording.snapshot_count=2;
  auto& persistent=ctx->texture_cache[17];auto& frame=ctx->recording.snapshots[1].textures[3];persistent=record(source);frame=record(source);
  CHECK(find_texture_snapshot(ctx,&source)==&persistent);CHECK(find_texture_snapshot(ctx,&source)==&persistent);CHECK(ctx->texture_cache_used[17]==42);
  // Colliding names must fall back, then still return the correct owner.
  PS4GLTexture collision=source;collision.name+=PS4GL_TEXTURE_LOOKUP_HINTS;ctx->texture_cache[18]=record(collision);
  CHECK(find_texture_snapshot(ctx,&collision)==&ctx->texture_cache[18]);CHECK(find_texture_snapshot(ctx,&source)==&persistent);
  // Complete keys remain authoritative even if a stale hint points at the slot.
  for(unsigned field=0;field<8;++field){PS4GLTexture changed=source;
   switch(field){case 0:++changed.revision;break;case 1:changed.render_target=1;break;case 2:changed.min_filter=GL_LINEAR;break;case 3:changed.mag_filter=GL_NEAREST;break;case 4:changed.wrap_s=GL_REPEAT;break;case 5:changed.wrap_t=GL_REPEAT;break;case 6:changed.wrap_r=GL_REPEAT;break;case 7:changed.deleted=1;break;}
   CHECK(!find_texture_snapshot(ctx,&changed));
  }
  persistent={};CHECK(find_texture_snapshot(ctx,&source)==&frame);CHECK(find_texture_snapshot(ctx,&source)==&frame);
  // Persistent owners retain priority and get their current use epoch updated.
  persistent=record(source);ctx->texture_cache_epoch=43;CHECK(find_texture_snapshot(ctx,&source)==&persistent);CHECK(ctx->texture_cache_used[17]==43);persistent={};
  frame=record(collision);CHECK(!find_texture_snapshot(ctx,&source));frame=record(source);
  ctx->texture_persistent_hints[1]=UINT32_MAX;ctx->recording.texture_frame_hints[1]=UINT32_MAX;
  CHECK(find_texture_snapshot(ctx,&source)==&frame);
  ctx->recording.snapshot_count=0;CHECK(!find_texture_snapshot(ctx,&source));ctx->recording.snapshot_count=2;
  frame.sampler=VK_NULL_HANDLE;CHECK(!find_texture_snapshot(ctx,&source));
 }
 CHECK(ctx->texture_persistent_hint_hits&&ctx->texture_frame_hint_hits);
 std::free(ctx->recording.snapshots);std::free(ctx);
 std::fprintf(out,"PASS texture lookup scan/hints complete keys, collisions, retired/reused slots, bounds and persistent-owner priority\n");return 0;
}
static int texture_cache_pressure_test(FILE* out,unsigned scan){
 auto* ctx=ps4glCurrentContext();CHECK(ctx);const unsigned original_scan=ctx->texture_lookup_scan;ctx->texture_lookup_scan=scan;const unsigned original_budget=ctx->texture_cache_large;ctx->texture_cache_large=0;const auto timing=ctx->timing;ctx->timing.enabled=1;ctx->texture_cache_keep_first=1;
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;uniform sampler2D image;out vec4 result;void main(){result=texture(image,vec2(0.5));}";
 GLuint program=compile_program(out,vs,fs);CHECK(program);glUseProgram(program);glUniform1i(glGetUniformLocation(program,"image"),0);
 GLuint target,fb,buffer,images[33];glActiveTexture(GL_TEXTURE0);glGenTextures(1,&target);glBindTexture(GL_TEXTURE_2D,target);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glGenFramebuffers(1,&fb);glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 const float positions[]={-1,-1,3,-1,-1,3};glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,0,0,nullptr);glEnableVertexAttribArray(0);
 glViewport(0,0,16,16);glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_SCISSOR_TEST);glDisable(GL_CULL_FACE);glColorMask(1,1,1,1);
 std::vector<unsigned char> red(512*512*4);for(size_t i=0;i<red.size();i+=4){red[i]=red[i+3]=255;}
 glGenTextures(33,images);
 for(unsigned i=0;i<32;++i){glBindTexture(GL_TEXTURE_2D,images[i]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,512,512,0,GL_RGBA,GL_UNSIGNED_BYTE,red.data());glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);glDrawArrays(GL_TRIANGLES,0,3);}
 CHECK(!cordial_gl_present());CHECK(ctx->texture_cache_bytes==PS4GL_TEXTURE_CACHE_BUDGET);
 unsigned char green[]={0,255,0,255};std::vector<unsigned char> green_image(red.size());for(size_t i=0;i<green_image.size();i+=4)std::memcpy(green_image.data()+i,green,4);glBindTexture(GL_TEXTURE_2D,images[32]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,512,512,0,GL_RGBA,GL_UNSIGNED_BYTE,green_image.data());glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
 uint64_t builds=ctx->texture_profile_builds;
 for(unsigned round=0;round<4;++round){
  ctx->texture_cache_keep_first=round<2;
  CHECK(glGetError()==GL_NO_ERROR);glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==GL_NO_ERROR);glFinish();unsigned char pixel[4]={};glReadPixels(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(glGetError()==GL_NO_ERROR);std::fprintf(out,"TEXTURE PRESSURE round=%u rgba=%u,%u,%u,%u\n",round,pixel[0],pixel[1],pixel[2],pixel[3]);CHECK(!std::memcmp(pixel,green,4));CHECK(!cordial_gl_present());
  const auto delta=ctx->texture_profile_builds-builds;CHECK(delta==(round<3?1u:0u));builds=ctx->texture_profile_builds;
  CHECK(ctx->texture_cache_bytes<=PS4GL_TEXTURE_CACHE_BUDGET);CHECK(glGetError()==GL_NO_ERROR);
  std::fprintf(out,"PASS texture pressure round=%u keep_first=%u builds=%llu evictions=%llu bytes=%zu green pixel\n",round,ctx->texture_cache_keep_first,(unsigned long long)delta,(unsigned long long)ctx->texture_profile_evictions,ctx->texture_cache_bytes);
 }
 CHECK(ctx->texture_profile_budget_rejects>=2&&ctx->texture_profile_evictions>=1);
 // All 33 MiB fit only with the larger policy. Keep identical green pixels,
 // then shrink while the completed frame still has borrowed snapshot records.
 ctx->texture_cache_large=1;
 for(unsigned round=0;round<3;++round){
  if(round==2)ctx->texture_cache_large=0;
  const auto before=ctx->texture_profile_builds;
  for(unsigned i=0;i<33;++i){glBindTexture(GL_TEXTURE_2D,images[i]);glDrawArrays(GL_TRIANGLES,0,3);}
  unsigned refs=0,pins=0;for(auto count:ctx->texture_cache_refs){CHECK(count<=1);refs+=count;}
  for(auto word:ctx->recording.texture_cache_pins)pins+=(unsigned)__builtin_popcount(word);
  CHECK(refs==pins);if(round==1)CHECK(refs==33);
  glFinish();unsigned char sample[4]={};glReadPixels(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sample);
  unsigned submitted_pins=0;for(auto word:cordial_gl_frame_resources()->texture_cache_pins)submitted_pins+=(unsigned)__builtin_popcount(word);
  CHECK(submitted_pins==pins);for(auto word:ctx->recording.texture_cache_pins)CHECK(!word);
  CHECK(!std::memcmp(sample,green,4));CHECK(!cordial_gl_present());CHECK(glGetError()==GL_NO_ERROR);
  for(auto count:ctx->texture_cache_refs)CHECK(!count);
  for(auto word:ctx->recording.texture_cache_pins)CHECK(!word);
  if(round<2)CHECK(ctx->texture_cache_bytes>PS4GL_TEXTURE_CACHE_BUDGET&&ctx->texture_cache_bytes<=2*PS4GL_TEXTURE_CACHE_BUDGET);
  else CHECK(ctx->texture_cache_bytes<=PS4GL_TEXTURE_CACHE_BUDGET);
  if(round==1)CHECK(ctx->texture_profile_builds==before);
 }
 std::fprintf(out,"PASS texture 33 MiB working set retained at 64 MiB and safely trimmed to 32 MiB; green pixels unchanged\n");
 // A 66 MiB live working set exceeds the default but fits the optional budget.
 ctx->texture_cache_large=ctx->texture_cache_extended=1;
 red.resize(512*1024*4);green_image.resize(red.size());
 for(size_t i=0;i<red.size();i+=4){red[i]=red[i+3]=255;std::memcpy(green_image.data()+i,green,4);}
 for(unsigned i=0;i<33;++i){glBindTexture(GL_TEXTURE_2D,images[i]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,512,1024,0,GL_RGBA,GL_UNSIGNED_BYTE,i==32?green_image.data():red.data());}
 for(unsigned round=0;round<3;++round){
  if(round==2)ctx->texture_cache_extended=0;
  const auto before=ctx->texture_profile_builds;
  for(unsigned i=0;i<33;++i){glBindTexture(GL_TEXTURE_2D,images[i]);glDrawArrays(GL_TRIANGLES,0,3);}
  unsigned refs=0,pins=0;for(auto count:ctx->texture_cache_refs){CHECK(count<=1);refs+=count;}
  for(auto word:ctx->recording.texture_cache_pins)pins+=(unsigned)__builtin_popcount(word);
  CHECK(refs==pins);if(round==1)CHECK(refs==33);
  glFinish();unsigned char sample[4]={};glReadPixels(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sample);
  unsigned submitted_pins=0;for(auto word:cordial_gl_frame_resources()->texture_cache_pins)submitted_pins+=(unsigned)__builtin_popcount(word);
  CHECK(submitted_pins==pins);for(auto word:ctx->recording.texture_cache_pins)CHECK(!word);
  CHECK(!std::memcmp(sample,green,4));CHECK(!cordial_gl_present());CHECK(glGetError()==GL_NO_ERROR);
  for(auto count:ctx->texture_cache_refs)CHECK(!count);
  for(auto word:ctx->recording.texture_cache_pins)CHECK(!word);
  if(round<2)CHECK(ctx->texture_cache_bytes>2*PS4GL_TEXTURE_CACHE_BUDGET&&ctx->texture_cache_bytes<=4*PS4GL_TEXTURE_CACHE_BUDGET);
  else CHECK(ctx->texture_cache_bytes<=2*PS4GL_TEXTURE_CACHE_BUDGET);
  if(round==1)CHECK(ctx->texture_profile_builds==before);
 }
 std::fprintf(out,"PASS texture 66 MiB working set retained at 128 MiB and safely trimmed to 64 MiB; green pixels unchanged\n");

 // An evicted source is still a valid GL texture and must upload correctly.
 glBindTexture(GL_TEXTURE_2D,images[0]);glDrawArrays(GL_TRIANGLES,0,3);glFinish();unsigned char pixel[4];glReadPixels(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(pixel[0]==255&&pixel[1]==0&&pixel[2]==0&&pixel[3]==255);CHECK(!cordial_gl_present());
 glDisableVertexAttribArray(0);glBindBuffer(GL_ARRAY_BUFFER,0);glUseProgram(0);glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteBuffers(1,&buffer);glDeleteFramebuffers(1,&fb);glDeleteTextures(1,&target);glDeleteTextures(33,images);glDeleteProgram(program);CHECK(!cordial_gl_present());
 // An empty present does not submit work or retire deleted cache owners.
 CHECK(!ctx->command);ps4glReleaseVertexSnapshots(ctx);CHECK(ctx->texture_cache_bytes==0);ctx->texture_cache_large=original_budget;ctx->timing=timing;ctx->texture_lookup_scan=original_scan;
 std::fprintf(out,"PASS bounded texture eviction, stale working set recovery and live source reload scan=%u\n",scan);return 0;
}
static int swapchain_ownership_probe(FILE* out){
 #define SWAP_CHECK(x) do{if(!(x)){std::fprintf(out,"FAIL swapchain ownership line=%d\n",__LINE__);return 1;}}while(0)
 PS4GLDisplayOwner display={};SWAP_CHECK(!ps4glDisplayInit(&display));
 VkFenceCreateInfo ci={};ci.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;VkFence fences[3]={};
 for(auto& fence:fences)SWAP_CHECK(vkCreateFence(display.device,&ci,nullptr,&fence)==VK_SUCCESS);
 VkSemaphoreCreateInfo si={};si.sType=VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;VkSemaphore semaphore={};
 SWAP_CHECK(vkCreateSemaphore(display.device,&si,nullptr,&semaphore)==VK_SUCCESS);
 for(auto fence:fences){
  SWAP_CHECK(vkGetFenceStatus(display.device,fence)==VK_NOT_READY);
  SWAP_CHECK(vkWaitForFences(display.device,1,&fence,VK_TRUE,0)==VK_TIMEOUT);
  SWAP_CHECK(vkResetFences(display.device,1,&fence)==VK_SUCCESS);
  SWAP_CHECK(vkGetFenceStatus(display.device,fence)==VK_NOT_READY);
 }
 uint32_t first=99,second=99,unavailable=99;
 SWAP_CHECK(vkAcquireNextImageKHR(display.device,display.swap,0,VK_NULL_HANDLE,fences[0],&first)==VK_SUCCESS);
 SWAP_CHECK(vkAcquireNextImageKHR(display.device,display.swap,0,semaphore,fences[1],&second)==VK_SUCCESS);
 SWAP_CHECK(first<2&&second<2&&first!=second);
 SWAP_CHECK(vkWaitForFences(display.device,2,fences,VK_TRUE,1000000000ULL)==VK_SUCCESS);
 for(unsigned n=0;n<2;++n)SWAP_CHECK(vkGetFenceStatus(display.device,fences[n])==VK_SUCCESS);
 // Completed acquisition fences may be destroyed while the images remain held.
 vkDestroyFence(display.device,fences[0],nullptr);vkDestroyFence(display.device,fences[1],nullptr);
 SWAP_CHECK(vkAcquireNextImageKHR(display.device,display.swap,0,VK_NULL_HANDLE,fences[2],&unavailable)==VK_NOT_READY);
 SWAP_CHECK(unavailable==99&&vkGetFenceStatus(display.device,fences[2])==VK_NOT_READY);
 auto start=ps4glProfileClock();
 SWAP_CHECK(vkAcquireNextImageKHR(display.device,display.swap,1000000,VK_NULL_HANDLE,fences[2],&unavailable)==VK_TIMEOUT);
 auto waited=ps4glProfileClock()-start;
 SWAP_CHECK(unavailable==99&&vkGetFenceStatus(display.device,fences[2])==VK_NOT_READY);
 vkDestroyFence(display.device,fences[2],nullptr);vkDestroySemaphore(display.device,semaphore,nullptr);
 // No GPU commands used the acquired images; destroying this isolated display is valid.
 SWAP_CHECK(!ps4glDisplayDestroy(&display));
 std::fprintf(out,"PASS native swapchain: distinct held images %u/%u, destroyed acquisition fences, NOT_READY/TIMEOUT with unchanged output/signals, wait_us=%llu\n",first,second,(unsigned long long)waited);
 #undef SWAP_CHECK
 return 0;
}
#include "mrt_gpu_fixture.inc"
static int game_frame_modes(FILE* out){
 auto swap=[](float green){
  glClearColor(0,green,0,1);glClear(GL_COLOR_BUFFER_BIT);
  return glGetError()==GL_NO_ERROR && !cordial_gl_present();
 };
 cordial_gl_guarded_dispatch(1);
 CHECK(!cordial_gl_start(out));
 auto* ctx=ps4glCurrentContext();CHECK(ctx);
 CHECK(swap(0)&&cordial_gl_present_count()==1&&!cordial_gl_defer_flip_state());
 cordial_gl_game_frames(CORDIAL_FRAMES_FAST);
 CHECK(swap(1)&&cordial_gl_present_count()==2&&cordial_gl_defer_flip_state()==1);
 CHECK(swap(0)&&cordial_gl_present_count()==3&&!ctx->diagnostic_async_sync);
 cordial_gl_game_frames(CORDIAL_FRAMES_FAST_PLUS);
 CHECK(swap(0)&&cordial_gl_present_count()==4&&ctx->diagnostic_async_sync);
 CHECK(swap(1)&&cordial_gl_present_count()==4);
 std::vector<unsigned char> pixels(1280*720*4);
 CHECK(cordial_gl_read_frame(pixels.data(),pixels.size()));
 const auto* pixel=pixels.data()+(360*1280+640)*4;
 CHECK(pixel[0]==0&&pixel[1]==255&&pixel[2]==0&&pixel[3]==255);
 cordial_gl_game_frames(CORDIAL_FRAMES_STANDARD);
 CHECK(swap(0)&&cordial_gl_present_count()==6&&!cordial_gl_defer_flip_state());
 CHECK(!ctx->diagnostic_async_sync&&!ctx->detached_recordings);
 cordial_gl_game_frames(CORDIAL_FRAMES_FAST_PLUS);
 CHECK(swap(1)&&ctx->diagnostic_async_sync);
 CHECK(swap(0)&&!cordial_gl_reset()&&!cordial_gl_bind(1));
 CHECK(swap(1)&&ps4glCurrentContext()->diagnostic_async_sync);
 CHECK(!cordial_gl_stop()&&!cordial_gl_start(out));
 CHECK(swap(0)&&cordial_gl_defer_flip_state()==1&&ps4glCurrentContext()->diagnostic_async_sync);
 cordial_gl_guarded_dispatch(0);
 CHECK(swap(1)&&swap(0)&&!ps4glCurrentContext()->diagnostic_async_sync&&cordial_gl_defer_flip_state()==1);
 cordial_gl_game_frames(CORDIAL_FRAMES_STANDARD);
 CHECK(swap(0)&&!cordial_gl_defer_flip_state()&&!cordial_gl_stop());
 std::fprintf(out,"PASS game frames Standard, Fast, Fast+, pixels, exit drain, reset, rejoin and unguarded fallback\n");
 return 0;
}
int main(){
 FILE* out=std::fopen("/data/cordial-integer-vertex-probe.log","w");if(!out)return 1;std::setvbuf(out,nullptr,_IONBF,0);
 if(swapchain_ownership_probe(out))return 1;
 CHECK(!game_frame_modes(out));
 CHECK(!cordial_gl_start(out));auto* ctx=ps4glCurrentContext();CHECK(ctx);
 CHECK(!mrt_gpu_test(out));
 CHECK(ctx->descriptor_cache_limit==PS4GL_DESCRIPTOR_CACHE_SLOTS);
 CHECK(ctx->texture_cache_large==1);
 CHECK(ctx->upload_pages_transient==1);
 CHECK(ctx->pack_cache_enabled==1);
 CHECK(ctx->cpu_packed_recycle && ctx->cpu_packed_page_pool && !ctx->cpu_packed_large);
 CHECK(ctx->timing.detail_uniform==0);
 {PS4GLTiming t={};t.enabled=1;t.detail_pack=1;
  auto disabled=ps4glProfileStart(&t,PS4GL_TIME_UNIFORM_LAYOUT);CHECK(!disabled.timing);ps4glProfileEnd(&disabled);
  t.detail_pack=0;t.detail_uniform=1;
  auto enabled=ps4glProfileStart(&t,PS4GL_TIME_UNIFORM_LAYOUT);CHECK(enabled.timing==&t);ps4glProfileEnd(&enabled);
  auto pack=ps4glProfileStart(&t,PS4GL_TIME_PACK_EXECUTE);CHECK(!pack.timing);ps4glProfileEnd(&pack);
  CHECK(t.calls[PS4GL_TIME_UNIFORM_LAYOUT]==1&&t.calls[PS4GL_TIME_PACK_EXECUTE]==0);
 }
 ctx->timing.detail_uniform=1;
 CHECK(ctx->timing.detail_pack==0);ctx->timing.detail_pack=1;
 CHECK(ctx->texture_lookup_scan==1);ctx->texture_lookup_scan=0; /* Exercise the optional path throughout the graphics fixture. */
 CHECK(ctx->pack_typed==0);ctx->pack_typed=1;CHECK(!typed_pack_test(out));
 CHECK(ctx->pack_unorm8==1);CHECK(!unorm8_pack_test(out));
 CHECK(!exact_vertex_pack_test(out));
 CHECK(!packed_cache_test(out,0));CHECK(!packed_cache_test(out,1));CHECK(!packed_cache_test(out,0,1));
 CHECK(!texture_lookup_hint_test(out));
 CHECK(ctx->texture_frame_index==1);ctx->texture_frame_index=0;CHECK(!texture_cache_pressure_test(out,0));
 ctx->texture_frame_index=1;CHECK(!texture_cache_pressure_test(out,1));
 std::fprintf(out,"PASS texture frame index off/on pressure pixels; enabled throughout remaining GPU fixture\n");
 CHECK(!divergent_texture_coordinate_test(out));
 CHECK(!fragment_derivative_test(out));
 CHECK(!direct_vertex_upload_test(out));CHECK(!descriptor_replacement_test(out));
 CHECK(!upload_page_budget_test(out));
 CHECK(!thin_upload_test(out));
 CHECK(!cpu_texture_budget_test(out));
 CHECK(!upload_rollover_test(out));
 CHECK(!cull_test(out));
 CHECK(!etc2_texture_test(out));
 CHECK(ctx->volume_slice_major==1);ctx->volume_slice_major=0;CHECK(!volume_attachment_test(out));
 ctx->volume_slice_major=1;CHECK(!volume_attachment_test(out));
 CHECK(!cube_copy_test(out,false));
 CHECK(!cube_copy_test(out,true));
 CHECK(!projective_target_test(out));CHECK(!projective_target_test(out,1));CHECK(!projective_target_test(out,2));CHECK(!projective_target_test(out,3));
 CHECK(!framebuffer_blit_test(out));
 CHECK(!texture_gradient_test(out));
 CHECK(!texture_bias_test(out));
 CHECK(!fragment_output_width_test(out));
 CHECK(!bulk_texture_backing_test(out));
 CHECK(!shader_growth_test(out));
 CHECK(!target_inventory_test(out));CHECK(!target_recording_test(out));CHECK(!query_recording_test(out));CHECK(!overlap_recording_test(out));CHECK(!overlap_recording_test(out,true));CHECK(!cordial_gl_defer_flip(1));CHECK(!overlap_recording_test(out,true));CHECK(!cordial_gl_defer_flip(0));
 ctx->snapshot_pool_enabled=1;const auto overlap_pool_reuses=ctx->snapshot_record_reuses;
 CHECK(!overlap_recording_test(out,true));CHECK(ctx->snapshot_record_reuses>overlap_pool_reuses);
 ctx->snapshot_pool_enabled=0;ps4glClearSnapshotPool(ctx);
 std::fprintf(out,"PASS completed CPU snapshot metadata reuse with scheduled recording owners and pixel readback\n");
 ctx->texture_owned_transitions=1;auto owned_barriers_before=ctx->texture_owned_barriers;
 CHECK(!volume_attachment_test(out));CHECK(!cube_copy_test(out,false));CHECK(!cube_copy_test(out,true));
 CHECK(!sixteen_sampler_test(out,false));CHECK(!sixteen_sampler_test(out,true));CHECK(!sixteen_sampler_test(out,false,true));CHECK(!sixteen_sampler_test(out,false,false,true));CHECK(!sixteen_sampler_test(out,false,false,true,true));
 CHECK(!native_vertex_fetch_test(out));
 ctx->native_vertex_fetch=1;CHECK(!normalized_vertex_test(out));ctx->native_vertex_fetch=0;
 CHECK(!native_frame_capture_test(out));
 for(const char* name:{"glGetUniformIndices","glGetActiveUniformsiv","glGetActiveUniform","glVertexAttribIPointer","glVertexAttribI4i","glVertexAttribI4ui","glVertexAttribI4iv","glVertexAttribI4uiv","glVertexAttribDivisor","glDrawArraysInstanced","glDrawElementsInstanced"})CHECK(cordial_gl_proc(name));
 auto pointer=reinterpret_cast<void(*)(GLuint,GLint,GLenum,GLsizei,const void*)>(cordial_gl_proc("glVertexAttribIPointer"));
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(pointer&&read);
 GLuint target,framebuffer;glGenTextures(1,&target);glBindTexture(GL_TEXTURE_2D,target);
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glGenFramebuffers(1,&framebuffer);glBindFramebuffer(GL_FRAMEBUFFER,framebuffer);
 glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 const GLfloat positions[]={-1,-1,1,-1,0,1};GLuint buffers[2];glGenBuffers(2,buffers);
 glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);
 glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);
 const GLenum types[]={GL_BYTE,GL_UNSIGNED_BYTE,GL_SHORT,GL_UNSIGNED_SHORT,GL_INT,GL_UNSIGNED_INT};
 const uint32_t values[6][4]={{uint32_t(-7),uint32_t(-128),127,1},{7,255,128,1},{uint32_t(-7),uint32_t(-32768),32767,1},{7,65535,32768,1},{uint32_t(-7),0x80000000u,16777217,1},{7,0xffffffffu,16777217,1}};
 const unsigned widths[]={1,1,2,2,4,4};
 for(unsigned t=0;t<6;++t){
  char vertex[2048],expected[256];bool sign=!(t&1);
  if(sign)std::snprintf(expected,sizeof(expected),"ivec4(%d,(-%d-1),%u,1)",int32_t(values[t][0]),int32_t(~values[t][1]),values[t][2]);
  else std::snprintf(expected,sizeof(expected),"uvec4(%uu,%uu,%uu,1u)",values[t][0],values[t][1],values[t][2]);
  std::snprintf(vertex,sizeof(vertex),"#version 300 es\nprecision highp float;precision highp int;layout(location=0) in vec2 position;layout(location=1) in %svec4 value;out vec4 color;void main(){gl_Position=vec4(position,0,1);color=(gl_VertexID==0?position.x==-1.0:gl_VertexID==1?position.x==1.0:gl_VertexID==2&&position.y==1.0)&&all(equal(value,%s))?vec4(0,1,0,1):vec4(1,0,0,1);}",sign?"i":"u",expected);
  const char* fragment="#version 300 es\nprecision highp float;precision highp int;in vec4 color;layout(location=0) out vec4 result;void main(){result=color;}";
  GLuint program=compile_program(out,vertex,fragment);CHECK(program);CHECK(glGetAttribLocation(program,"position")==0&&glGetAttribLocation(program,"value")==1);
  glUseProgram(program);glBindBuffer(GL_ARRAY_BUFFER,buffers[1]);
  unsigned char source[64];std::memset(source,0xa5,sizeof(source));unsigned stride=widths[t]*3+1;
  for(unsigned v=0;v<3;++v)for(unsigned c=0;c<3;++c)std::memcpy(source+1+v*stride+c*widths[t],&values[t][c],widths[t]);
  glBufferData(GL_ARRAY_BUFFER,sizeof(source),source,GL_STATIC_DRAW);pointer(1,3,types[t],stride,(void*)1);glEnableVertexAttribArray(1);
  unsigned char packed[74];std::memset(packed,0xa5,sizeof(packed));CHECK(ps4glPackVertices(ctx,&ctx->programs[program-1],3,packed+1));
  CHECK(packed[0]==0xa5&&packed[73]==0xa5);
  for(unsigned v=0;v<3;++v)for(unsigned c=0;c<4;++c){uint32_t actual;std::memcpy(&actual,packed+1+v*24+8+c*4,4);CHECK(actual==values[t][c]);}
  pointer(1,4,types[t],stride,(void*)63);std::memset(packed,0xa5,sizeof(packed));CHECK(!ps4glPackVertices(ctx,&ctx->programs[program-1],3,packed+1));CHECK(glGetError()==GL_INVALID_OPERATION);
  for(auto value:packed)CHECK(value==0xa5);
  pointer(1,3,types[t],stride,(void*)1);
  for(int mode=0;mode<3;++mode){
   if(mode){glDisableVertexAttribArray(1);uint32_t constant[4];std::memcpy(constant,values[t],16);if(mode==2)constant[0]^=1;
    if(sign)glVertexAttribI4iv(1,reinterpret_cast<const GLint*>(constant));else glVertexAttribI4uiv(1,constant);}
   glViewport(0,0,16,16);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==GL_NO_ERROR);
   unsigned char pixel[6]={0xa5,0,0,0,0,0xa5};read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel+1);CHECK(glGetError()==GL_NO_ERROR);
   std::fprintf(out,"PIXEL type=%x mode=%d rgba=%u,%u,%u,%u\n",types[t],mode,pixel[1],pixel[2],pixel[3],pixel[4]);
   CHECK(pixel[0]==0xa5&&pixel[5]==0xa5&&pixel[1]==(mode==2?255:0)&&pixel[2]==(mode==2?0:255)&&pixel[3]==0&&pixel[4]==255);
   CHECK(!cordial_gl_present());
  }
  glDeleteProgram(program);
 }
 {
  const char* vertex="#version 300 es\nprecision highp float;precision highp int;layout(location=6) in ivec4 value;layout(location=3) in vec2 position;out vec4 color;void main(){gl_Position=vec4(position*vec2(0.20,1)+vec2(-0.75+float(gl_InstanceID)*0.5,0),0,1);color=(gl_VertexID==0?position.x==-1.0:gl_VertexID==1?position.x==1.0:gl_VertexID==2&&position.y==1.0)&&all(equal(value,ivec4(42+gl_InstanceID/2,0,0,1)))?vec4(0,1,0,1):vec4(1,0,0,1);}";
  const char* fragment="#version 300 es\nprecision highp float;precision highp int;in vec4 color;layout(location=0) out vec4 result;void main(){result=color;}";
  GLuint program=compile_program(out,vertex,fragment);CHECK(program);CHECK(glGetAttribLocation(program,"position")==3&&glGetAttribLocation(program,"value")==6);glUseProgram(program);
  glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);glVertexAttribPointer(3,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(3);
  const int values[]={42,43,44,45};glBindBuffer(GL_ARRAY_BUFFER,buffers[1]);glBufferData(GL_ARRAY_BUFFER,sizeof(values),values,GL_STATIC_DRAW);
  pointer(6,1,GL_INT,0,nullptr);glEnableVertexAttribArray(6);
  GLuint indices;glGenBuffers(1,&indices);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,indices);const uint16_t elements[]={0,1,2};glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(elements),elements,GL_STATIC_DRAW);
  for(int mode=0;mode<7;++mode){
   glVertexAttribDivisor(6,mode==4?1:2);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);
   if(mode==5){const uint32_t wide[]={99,0,1,2};glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(wide),wide,GL_STATIC_DRAW);glDrawElementsInstanced(GL_TRIANGLES,3,GL_UNSIGNED_INT,(void*)4,4);}
   else if(mode==6){const uint8_t narrow[]={99,0,1,2};glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(narrow),narrow,GL_STATIC_DRAW);glDrawElementsInstanced(GL_TRIANGLES,3,GL_UNSIGNED_BYTE,(void*)1,4);}
   else if(mode==1)glDrawElementsInstanced(GL_TRIANGLES,3,GL_UNSIGNED_SHORT,nullptr,4);
   else glDrawArraysInstanced(GL_TRIANGLES,0,3,mode==2?0:mode==3?-1:4);
   CHECK(glGetError()==(mode==3?GL_INVALID_VALUE:GL_NO_ERROR));
   unsigned char pixels[16*16*4];read(0,0,16,16,GL_RGBA,GL_UNSIGNED_BYTE,pixels);CHECK(glGetError()==GL_NO_ERROR);
   for(int i=0;i<4;++i){auto* pixel=pixels+(8*16+2+i*4)*4;bool blue=mode==2||mode==3,red=mode==4&&i>0;
    std::fprintf(out,"INSTANCE mode=%d index=%d rgba=%u,%u,%u,%u\n",mode,i,pixel[0],pixel[1],pixel[2],pixel[3]);
    CHECK(pixel[0]==(red?255:0)&&pixel[1]==(!red&&!blue?255:0)&&pixel[2]==(blue?255:0)&&pixel[3]==255);
   }
   CHECK(!cordial_gl_present());
  }
  glVertexAttribDivisor(6,0);glDeleteBuffers(1,&indices);glDeleteProgram(program);
  std::fprintf(out,"PASS instanced arrays/indexed/divisor/builtin/zero/negative/GPU pixels\n");
 }
 CHECK(!facing_depth_test(out));CHECK(!flat_varying_test(out));CHECK(!vao_test(out));CHECK(!vao_test(out,10,15));
 CHECK(!ubo_test(out));
 CHECK(!ubo_test(out,192));
 CHECK(!ubo_test(out,508)); // mat4 + 508 vec4s exercises the full 8 KiB buffer.
 CHECK(!ubo_types_test(out));
 CHECK(!six_ubo_test(out));
 CHECK(!sampler_test(out));CHECK(!sampler_test(out,true));
 CHECK(!integer_uniform_test(out));
 CHECK(!integer_abs_test(out));
 CHECK(!buffer_copy_test(out));
 CHECK(!map_staging_test(out));
 CHECK(!buffer_mapping_test(out,0));CHECK(!buffer_mapping_test(out,1));
 CHECK(!texture_storage_test(out));
 CHECK(ctx->texture_owned_barriers>owned_barriers_before);std::fprintf(out,"PASS owned texture barriers count=%llu\n",(unsigned long long)(ctx->texture_owned_barriers-owned_barriers_before));
 ps4glCurrentContext()->texture_owned_transitions=0;ps4glCurrentContext()->texture_upload_transient=1;CHECK(!texture_storage_test(out));ps4glCurrentContext()->texture_upload_transient=0;
 CHECK(!vertex_gap_test(out));
 CHECK(!sync_test(out));
 CHECK(!finish_test(out));
 CHECK(!continuation_test(out));
 CHECK(!async_sync_test(out));
 CHECK(!dispatch_cache_test(out));
 glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&framebuffer);glDeleteTextures(1,&target);
 glDeleteBuffers(2,buffers);
 CHECK(!cordial_gl_pipeline(1));CHECK(!cordial_gl_pipeline(0));CHECK(!cordial_gl_pipeline(1));
 ctx->snapshot_pool_enabled=1;
 glDisable(GL_SCISSOR_TEST);glColorMask(1,1,1,1);glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);CHECK(!cordial_gl_present());
 glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);CHECK(!cordial_gl_present());
 CHECK(!cordial_gl_reset());CHECK(!cordial_gl_bind(1));CHECK(!ps4glCurrentContext()->detached_recordings);CHECK(!ps4glCurrentContext()->snapshot_pool[0]&&!ps4glCurrentContext()->snapshot_pool[1]);
 CHECK(ps4glCurrentContext()->cpu_packed_recycle && ps4glCurrentContext()->cpu_packed_page_pool);
 CHECK(!cordial_gl_pipeline(1));CHECK(!cordial_gl_defer_flip(1));glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);CHECK(!cordial_gl_present());
 std::fprintf(out,"PASS pipeline empty toggles and reset with queued image; queued shutdown follows\n");
 // Retire a real GPU upload allocation, then reuse its address for a read-only
 // file. Buffer-cache invalidation must not upgrade this CPU-only mapping.
 void* retired_address=retired_upload_address;
 CHECK(retired_address&&!(reinterpret_cast<uintptr_t>(retired_address)&16383));
 CHECK(!cordial_gl_stop());
 const char* file_path="/data/cordial-retired-gpu-page.bin";
 int file=::open(file_path,O_CREAT|O_TRUNC|O_RDWR,0600);CHECK(file>=0);
 CHECK(!::ftruncate(file,16384));const unsigned char marker=0x5a;
 CHECK(::pwrite(file,&marker,1,0)==1);CHECK(!::close(file));
 file=::open(file_path,O_RDONLY);CHECK(file>=0);
 void* remapped=::mmap(retired_address,16384,PROT_READ,MAP_SHARED|MAP_FIXED,file,0);
 CHECK(remapped==retired_address);CHECK(*static_cast<volatile unsigned char*>(remapped)==marker);
 CHECK(!::close(file));
 std::fprintf(out,"BEGIN retired GPU address readonly file unmap\n");
 CHECK(!::munmap(remapped,16384));CHECK(!::unlink(file_path));
 std::fprintf(out,"PASS retired GPU address readonly file unmap\n");
 // A game join destroys the old EGL backend and creates another. The old
 // deferred mode must neither leak into reporting nor suppress reactivation.
 CHECK(cordial_gl_defer_flip_state()==-1);
 CHECK(!cordial_gl_start(out));CHECK(cordial_gl_defer_flip_state()==0);
 CHECK(!cordial_gl_pipeline(1));CHECK(!cordial_gl_defer_flip(1));
 CHECK(cordial_gl_defer_flip_state()==1);
 glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);CHECK(!cordial_gl_present());
 glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);CHECK(!cordial_gl_present());
 std::vector<unsigned char> restarted_pixels(1280*720*4);
 CHECK(cordial_gl_read_frame(restarted_pixels.data(),restarted_pixels.size()));
 const unsigned char* restarted_pixel=restarted_pixels.data()+(360*1280+640)*4;
 CHECK(restarted_pixel[0]==0&&restarted_pixel[1]==255&&restarted_pixel[2]==0&&restarted_pixel[3]==255);
 CHECK(!cordial_gl_defer_flip(0));CHECK(cordial_gl_defer_flip_state()==0);
 CHECK(!cordial_gl_stop());CHECK(cordial_gl_defer_flip_state()==-1);
 std::fprintf(out,"PASS recreated display deferred mode, two-owner pixels and shutdown\n");
 std::fprintf(out,"PASS ES300 shader-source compile/link integer inputs and vertex/instance IDs\n");
 std::fprintf(out,"PASS integer vertex and instancing formats/constants/ranges/GPU pixels\n");std::fclose(out);return 0;
}
