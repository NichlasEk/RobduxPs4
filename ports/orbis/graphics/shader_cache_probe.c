/* Independent sources only. A fresh process must reuse complete compilation. */
#include "ps4gl/ps4gl-glsl.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <dirent.h>
#include <time.h>
static const char* vertex="#version 100\nattribute vec2 position;varying vec2 uv;void main(){uv=position;gl_Position=vec4(position,0,1);}";
static const char* fragment="#version 100\nprecision mediump float;varying vec2 uv;void main(){gl_FragColor=vec4(uv,0,1);}";
static double seconds(void){struct timespec t;assert(!clock_gettime(CLOCK_MONOTONIC,&t));return t.tv_sec+t.tv_nsec/1e9;}
static void same_bytes(const char* root,int warm,const char* name,const uint32_t* words,size_t bytes){
 char path[256];snprintf(path,sizeof(path),"%s/%s",root,name);
 FILE* file=fopen(path,warm?"rb":"wb");assert(file);
 if(warm){
  unsigned char* expected=malloc(bytes);assert(expected);
  assert(fread(expected,1,bytes,file)==bytes && fgetc(file)==EOF && !ferror(file));
  assert(!memcmp(expected,words,bytes));free(expected);
 }else assert(fwrite(words,1,bytes,file)==bytes);
 assert(!fclose(file));
}
static void exercise(const char* root,int warm){
 uint32_t *v=NULL,*f=NULL;size_t vb=0,fb=0;char log[4096];
 assert(ps4glCompileLegacyGLSL(0,vertex,&v,&vb,log,sizeof(log)));same_bytes(root,warm,"vertex.spv",v,vb);free(v);
 assert(ps4glCompileLegacyGLSL(1,fragment,&f,&fb,log,sizeof(log)));same_bytes(root,warm,"fragment.spv",f,fb);free(f);
 PS4GLAttributeBinding binding={"position",3};v=f=NULL;
 assert(ps4glLinkLegacyGLSL(vertex,fragment,&binding,1,&v,&vb,&f,&fb,log,sizeof(log)));
 assert(vb>=20 && fb>=20 && v[0]==0x07230203 && f[0]==0x07230203);
 same_bytes(root,warm,"linked-vertex.spv",v,vb);same_bytes(root,warm,"linked-fragment.spv",f,fb);free(v);free(f);
}
static void remove_references(const char* path){
 const char* references[]={"vertex.spv","fragment.spv","linked-vertex.spv","linked-fragment.spv"};
 for(unsigned i=0;i<4;++i){char file[256];snprintf(file,sizeof(file),"%s/%s",path,references[i]);assert(!unlink(file));}
}
static int run_session_cache(void){
 char root[]="/tmp/cordial-session-cache-XXXXXX";
 const char* path=mkdtemp(root);assert(path);
 assert(!setenv("CORDIAL_TEST_CACHE_ROOT",path,1)); // No disk cache marker.
 ps4glGLSLSetSessionCache(1);
 assert(ps4glGLSLInitialize());assert(ps4glGLSLStartWorker(NULL));
 double start=seconds();exercise(path,0);double cold=seconds()-start;
 PS4GLCompilerStats before,after;ps4glGLSLGetStats(&before);
 assert(before.compiles==2 && before.links==1 && before.writes==0);
 ps4glGLSLFinalize();
 assert(ps4glGLSLInitialize());assert(ps4glGLSLStartWorker(NULL));
 start=seconds();exercise(path,1);double warm=seconds()-start;
 ps4glGLSLGetStats(&after);
 assert(after.hits-before.hits==4);
 assert(after.preprocesses==before.preprocesses && after.compiles==before.compiles &&
        after.links==before.links && after.writes==0);
 printf("PASS in-memory restart: %.3f ms cold, %.3f ms retained\n",cold*1000,warm*1000);
 ps4glGLSLFinalize();ps4glGLSLSetSessionCache(0);
 remove_references(path);assert(!rmdir(path));
 return 0;
}
int main(int argc,char**argv){
 if(argc==2 && !strcmp(argv[1],"--session"))return run_session_cache();
 char root[]="/tmp/cordial-pipeline-cache-XXXXXX",dir[160],marker[160];
 int explicit_disk=argc>=2&&!strcmp(argv[1],"--disk");
 int warm=explicit_disk?argc==3:argc==2;const char* path=warm?argv[explicit_disk?2:1]:mkdtemp(root);assert(path);
 assert(!setenv("CORDIAL_TEST_CACHE_ROOT",path,1));
 snprintf(dir,sizeof(dir),"%s/cordial-shader-cache",path);snprintf(marker,sizeof(marker),"%s/cordial-shader-cache-enabled",path);
 if(explicit_disk){snprintf(dir,sizeof(dir),"%s/cordial-shader-cache-v4",path);assert(ps4glGLSLSetDiskCache(1));}
 else if(!warm){assert(!mkdir(dir,0700));FILE*f=fopen(marker,"w");assert(f);assert(!fclose(f));}
 assert(ps4glGLSLInitialize());assert(ps4glGLSLStartWorker(NULL));
 double start=seconds();exercise(path,warm);double elapsed=seconds()-start;
 PS4GLCompilerStats stats;ps4glGLSLGetStats(&stats);
 if(warm){
  assert(stats.hits==4 && stats.preprocesses==0 && stats.compiles==0 && stats.links==0 && !stats.write_errors);
  /* Binding changes must miss the pair even with identical shader text. */
  PS4GLAttributeBinding binding={"position",7};uint32_t*v=NULL,*f=NULL;size_t vb=0,fb=0;char log[4096];
  assert(ps4glLinkLegacyGLSL(vertex,fragment,&binding,1,&v,&vb,&f,&fb,log,sizeof(log)));free(v);free(f);
  PS4GLCompilerStats changed;ps4glGLSLGetStats(&changed);assert(changed.links==1 && changed.preprocesses==2);
  /* Compatibility mode may not reuse validation done in another mode. */
  ps4glLegacyIntegerCompatibility(1);
  assert(ps4glCompileLegacyGLSL(0,vertex,&v,&vb,log,sizeof(log)));free(v);
  ps4glGLSLGetStats(&changed);assert(changed.preprocesses==3);
  assert(!ps4glCompileLegacyGLSL(0,"#version 100\ninvalid source",&v,&vb,log,sizeof(log)) && !v && !vb && log[0]);
 }else{assert(stats.preprocesses==4 && stats.compiles==2 && stats.links==1 && !stats.write_errors);}
 printf("PASS %s process: %.3f ms, hits=%llu preprocesses=%llu compiles=%llu links=%llu\n",warm?"warm":"cold",elapsed*1000,(unsigned long long)stats.hits,(unsigned long long)stats.preprocesses,(unsigned long long)stats.compiles,(unsigned long long)stats.links);fflush(stdout);
 ps4glGLSLFinalize();
 if(!warm){
  pid_t child=fork();assert(child>=0);if(!child){if(explicit_disk)execl(argv[0],argv[0],"--disk",path,(char*)NULL);else execl(argv[0],argv[0],path,(char*)NULL);_exit(127);}
  int status;assert(waitpid(child,&status,0)==child && WIFEXITED(status) && WEXITSTATUS(status)==0);
  DIR*d=opendir(dir);assert(d);struct dirent*e;char file[256];
  while((e=readdir(d)))if(e->d_name[0]!='.'){snprintf(file,sizeof(file),"%s/%s",dir,e->d_name);assert(!unlink(file));}
  closedir(d);assert(!rmdir(dir));if(!explicit_disk)assert(!unlink(marker));
  remove_references(path);
  assert(!rmdir(path));
 }
 return 0;
}
