#include "gl_bridge.h"
extern "C" {
#include "ps4gl.h"
#include "psbc_compile.h"
}
#include <cstdio>
#include <vector>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
// Runtime inputs stay in the isolated test profile, never in the binary/source.
static bool read_source(const char* path,std::vector<char>& source){
 FILE* f=std::fopen(path,"rb");if(!f)return false;
 source.resize(256*1024+1);size_t n=std::fread(source.data(),1,source.size(),f);
 bool ok=n&&n<source.size()&&!std::ferror(f)&&!std::memchr(source.data(),0,n);
 std::fclose(f);if(!ok)return false;source.resize(n+1);source[n]=0;return true;
}
// Optional standalone compiler-stage capture. No live client or engine hooks.
static PS4GLLinkSources original_link;
static bool save_compiler_output(const char* path,const void* data,size_t bytes){
 if(!data||!bytes||bytes>4u*1024u*1024u)return false;
 int fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0)return false;
 const auto* p=static_cast<const unsigned char*>(data);size_t n=0;
 while(n<bytes){ssize_t count=write(fd,p+n,bytes-n);if(count<=0){close(fd);unlink(path);return false;}n+=size_t(count);}
 return close(fd)==0;
}
static int capture_link(const char* vs,const char* fs,const PS4GLAttributeBinding* bindings,size_t count,uint32_t** v,size_t* vb,uint32_t** f,size_t* fb,char* log,size_t capacity){
 if(!original_link(vs,fs,bindings,count,v,vb,f,fb,log,capacity))return 0;
 const char* spv[]={"/data/replay-vertex.spv","/data/replay-fragment.spv"};
 const char* gcn[]={"/data/replay-vertex.psbc","/data/replay-fragment.psbc"};
 for(int stage=0;stage<2;++stage){
  const uint32_t* data=stage?*f:*v;size_t bytes=stage?*fb:*vb;
  PsbcCompileOptions opts={};opts.target=PSBC_TARGET_PS4_BASE;opts.stage=stage?PSBC_STAGE_FRAGMENT:PSBC_STAGE_VERTEX;opts.entrypoint="main";opts.optimise=true;
  // Same standalone table ABI; masks only guard accepted bindings, not lowering.
  PsbcShaderOutput output={};PsbcResult result=psbc_compile_shader(data,bytes,&opts,&output);
  bool ok=result==PSBC_RESULT_OK&&save_compiler_output(spv[stage],data,bytes)&&save_compiler_output(gcn[stage],output.data,output.size);
  psbc_free_output(&output);
  if(!ok){std::snprintf(log,capacity,"Compiler capture failed stage=%d result=%d",stage,int(result));return 0;}
 }
 return 1;
}
int main(){
 FILE* out=std::fopen("/data/cordial-shader-pair.log","w");if(!out)return 1;std::setvbuf(out,nullptr,_IONBF,0);
 if(cordial_gl_start(out))return 1;
 if(access("/app0/capture-compiler",F_OK)==0){auto* ctx=ps4glCurrentContext();original_link=ctx->link_sources;if(!original_link)return 1;ctx->link_sources=capture_link;}
 const char* paths[]={"/app0/replay.vert","/app0/replay.frag"};
 GLuint shaders[2]={glCreateShader(GL_VERTEX_SHADER),glCreateShader(GL_FRAGMENT_SHADER)};char log[2048];
 for(unsigned i=0;i<2;++i){
  std::vector<char> source;if(!read_source(paths[i],source)){std::fprintf(out,"FAIL replay input stage=%u\n",i);return 1;}
  const char* text=source.data();glShaderSource(shaders[i],1,&text,nullptr);glCompileShader(shaders[i]);
  GLint ok=0;glGetShaderiv(shaders[i],GL_COMPILE_STATUS,&ok);
  if(!ok){glGetShaderInfoLog(shaders[i],sizeof(log),nullptr,log);std::fprintf(out,"FAIL replay compile stage=%u: %s\n",i,log);return 1;}
 }
 GLuint program=glCreateProgram();glAttachShader(program,shaders[0]);glAttachShader(program,shaders[1]);glLinkProgram(program);
 GLint ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);
 if(!ok){glGetProgramInfoLog(program,sizeof(log),nullptr,log);std::fprintf(out,"FAIL replay link: %s\n",log);return 1;}
 glDeleteProgram(program);glDeleteShader(shaders[0]);glDeleteShader(shaders[1]);
 if(glGetError()){std::fprintf(out,"FAIL replay GL error\n");return 1;}
 std::fprintf(out,"PASS shader pair native compile/link; no draw verification\n");std::fclose(out);return 0;
}
