#include "gl_bridge.h"
extern "C" {
#include "ps4gl.h"
}
#include <cstdio>
#include <vector>
#include <cstring>
// Runtime inputs stay in the isolated test profile, never in the binary/source.
static bool read_source(const char* path,std::vector<char>& source){
 FILE* f=std::fopen(path,"rb");if(!f)return false;
 source.resize(256*1024+1);size_t n=std::fread(source.data(),1,source.size(),f);
 bool ok=n&&n<source.size()&&!std::ferror(f)&&!std::memchr(source.data(),0,n);
 std::fclose(f);if(!ok)return false;source.resize(n+1);source[n]=0;return true;
}
int main(){
 FILE* out=std::fopen("/data/cordial-shader-pair.log","w");if(!out)return 1;std::setvbuf(out,nullptr,_IONBF,0);
 if(cordial_gl_start(out))return 1;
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
