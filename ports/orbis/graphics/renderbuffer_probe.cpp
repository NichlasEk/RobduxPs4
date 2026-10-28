#include "gl_bridge.h"
#include "../runtime/providers.h"
extern "C" {
#include "ps4gl.h"
}
#include <mcpelauncher/linker.h>
#include <cstdio>
extern "C" int cordial_mipmap_upload_test(FILE*);
static unsigned clears;
static void skip_mipmap(unsigned){}
static int stale_capture(PS4GLContext*,PS4GLTexture* t){t->cpu_contents_defined=GL_TRUE;return 1;}
static void break_alpha(unsigned mask){
 auto color=ps4glFramebufferTextureObject(ps4glCurrentContext());
 GLboolean rgb=color?color->rgb_storage:GL_FALSE;
 if(color)color->rgb_storage=GL_FALSE;
 glClear(mask);
 if(color)color->rgb_storage=rgb;
}
static void always_depth(GLenum){glDepthFunc(GL_ALWAYS);}
static void always_stencil(GLenum,GLint ref,GLuint mask){glStencilFunc(GL_ALWAYS,ref,mask);}
static void skip_second_clear(unsigned mask){if(++clears!=2)glClear(mask);}
int main(){
 FILE* out=std::fopen("/data/cordial-renderbuffer-probe.log","w");if(!out)return 1;
 std::setvbuf(out,nullptr,_IONBF,0);
 if(cordial_gl_start(out))return 1;
 {
  GLuint names[PS4GL_MAX_FRAMEBUFFERS],extra=0xdeadbeef;
  glGenFramebuffers(PS4GL_MAX_FRAMEBUFFERS,names);if(glGetError())return 1;
  for(unsigned i=0;i<PS4GL_MAX_FRAMEBUFFERS;++i){glBindFramebuffer(GL_FRAMEBUFFER,names[i]);if(!glIsFramebuffer(names[i])||glGetError())return 1;}
  glGenFramebuffers(1,&extra);if(glGetError()!=GL_OUT_OF_MEMORY||extra!=0xdeadbeef)return 1;
  glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(PS4GL_MAX_FRAMEBUFFERS,names);glGenFramebuffers(1,&extra);if(glGetError()||!extra)return 1;glDeleteFramebuffers(1,&extra);
  std::fprintf(out,"PASS framebuffer capacity=%u exhaustion preserves output and released slot is reusable\n",PS4GL_MAX_FRAMEBUFFERS);
 }

 if(FILE* flag=std::fopen("/app0/mipmap-stale-capture","r")){std::fclose(flag);ps4glCurrentContext()->sync_texture=stale_capture;}
 linker::init();auto symbols=cordial::gl_symbols();
 // Exercise the same provider and proc lookup used by the real client.
 const char* required[]={"glPolygonOffset","glCompressedTexSubImage2D","glGenerateMipmap","glGenRenderbuffers","glBindRenderbuffer","glDeleteRenderbuffers","glIsRenderbuffer","glRenderbufferStorage","glGetRenderbufferParameteriv","glFramebufferRenderbuffer","glGetFramebufferAttachmentParameteriv"};
 for(auto name:required)if(!symbols.count(name) || !symbols.at(name) || !ps4glGetProcAddress(name)){
   std::fprintf(out,"FAIL shared renderbuffer export %s\n",name);return 1;
 }
 if(FILE* flag=std::fopen("/app0/renderbuffer-break-alpha","r")){std::fclose(flag);symbols["glClear"]=reinterpret_cast<void*>(&break_alpha);}
 if(FILE* flag=std::fopen("/app0/renderbuffer-skip-clear","r")){std::fclose(flag);symbols["glClear"]=reinterpret_cast<void*>(&skip_second_clear);}
 if(FILE* flag=std::fopen("/app0/renderbuffer-ignore-depth","r")){std::fclose(flag);symbols["glDepthFunc"]=reinterpret_cast<void*>(&always_depth);}
 if(FILE* flag=std::fopen("/app0/renderbuffer-ignore-stencil","r")){std::fclose(flag);symbols["glStencilFunc"]=reinterpret_cast<void*>(&always_stencil);}
 if(FILE* flag=std::fopen("/app0/mipmap-skip-generation","r")){std::fclose(flag);symbols["glGenerateMipmap"]=reinterpret_cast<void*>(&skip_mipmap);}
 linker::load_library("libc.so",cordial::libc_symbols());
 linker::load_library("libGLESv2.so",symbols);
 linker::load_library("libGLESv3.so",symbols);
 void* guest=linker::dlopen("/app0/libcordial_renderbuffer_guest.so",2);
 if(!guest){std::fprintf(out,"FAIL renderbuffer load %s\n",linker::dlerror());return 1;}
 auto run=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_renderbuffer_test"));
 int result=run?run():-1;std::fprintf(out,"%s NDK renderbuffer result=%d\n",result?"FAIL":"PASS",result);
 if(result)return 1;
 auto depth_test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_renderbuffer_depth_test"));
 result=depth_test?depth_test():-1;
 std::fprintf(out,"%s NDK renderbuffer depth/stencil result=%d\n",result?"FAIL":"PASS",result);
 if(result){
   auto pixels=static_cast<unsigned char*>(linker::dlsym(guest,"cordial_depth_observed"));
   auto error=static_cast<unsigned*>(linker::dlsym(guest,"cordial_depth_error"));
   if(pixels && error)std::fprintf(out,"PIXEL %u,%u,%u,%u GL_ERROR=%x\n",pixels[0],pixels[1],pixels[2],pixels[3],*error);
   return 1;
 }
 auto rgb_test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_renderbuffer_rgb_test"));
 result=rgb_test?rgb_test():-1;
 std::fprintf(out,"%s NDK renderbuffer RGB result=%d\n",result?"FAIL":"PASS",result);
 if(result){
   auto log=static_cast<char*>(linker::dlsym(guest,"cordial_rgb_log"));if(log)std::fprintf(out,"RGB LOG %s\n",log);
   auto packed=static_cast<unsigned*>(linker::dlsym(guest,"cordial_rgb_packed"));if(packed)std::fprintf(out,"PACKED RGB10 %08x\n",*packed);
   auto pixels=static_cast<unsigned char*>(linker::dlsym(guest,"cordial_rgb_observed"));
   auto error=static_cast<unsigned*>(linker::dlsym(guest,"cordial_rgb_error"));
   if(pixels && error)std::fprintf(out,"PIXEL %u,%u,%u,%u GL_ERROR=%x\n",pixels[0],pixels[1],pixels[2],pixels[3],*error);
   return 1;
 }
 auto generate=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_mipmap_generation_test"));
 result=generate?generate():-1;
 std::fprintf(out,"%s NDK mip generation result=%d\n",result?"FAIL":"PASS",result);
 if(result){
  auto pixel=static_cast<unsigned char*>(linker::dlsym(guest,"cordial_mip_observed"));
  auto err=static_cast<unsigned*>(linker::dlsym(guest,"cordial_mip_error"));
  if(pixel&&err)std::fprintf(out,"PIXEL %u,%u,%u,%u error=%x\n",pixel[0],pixel[1],pixel[2],pixel[3],*err);
  return 1;
 }
 auto compressed=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_compressed_subimage_test"));
 int compressed_result=compressed?compressed():-1;
 std::fprintf(out,"%s NDK compressed subimage result=%d\n",compressed_result?"FAIL":"PASS",compressed_result);
 if(compressed_result){
  auto pixel=static_cast<unsigned char*>(linker::dlsym(guest,"cordial_compressed_observed"));
  if(pixel)std::fprintf(out,"COMPRESSED PIXEL %u,%u,%u,%u\n",pixel[0],pixel[1],pixel[2],pixel[3]);
  return 1;
 }
 auto cube=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_mipmap_cube_test"));
 result=cube?cube():-1;std::fprintf(out,"%s NDK cube mip result=%d\n",result?"FAIL":"PASS",result);
 if(result){
  auto pixel=static_cast<unsigned char*>(linker::dlsym(guest,"cordial_cube_observed"));auto err=static_cast<unsigned*>(linker::dlsym(guest,"cordial_cube_error"));
  auto face=static_cast<unsigned*>(linker::dlsym(guest,"cordial_cube_face"));if(face)std::fprintf(out,"CUBE FACE %u\n",*face);
  if(pixel&&err)std::fprintf(out,"CUBE PIXEL %u,%u,%u,%u error=%x\n",pixel[0],pixel[1],pixel[2],pixel[3],*err);return 1;
 }
 auto cube_storage=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_cube_storage_test"));
 result=cube_storage?cube_storage():-1;std::fprintf(out,"%s NDK cube storage/subimage/explicit LOD result=%d\n",result?"FAIL":"PASS",result);
 if(result)return 1;
 auto volume=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_volume_test"));
 size_t volume_bytes_before=ps4glCurrentContext()->texture_bytes;
 result=volume?volume():-1;std::fprintf(out,"%s NDK volume storage/subimage/native 3D sampling result=%d\n",result?"FAIL":"PASS",result);
 if(result){auto pixel=static_cast<unsigned char*>(linker::dlsym(guest,"cordial_cube_observed"));if(pixel)std::fprintf(out,"VOLUME PIXEL %u,%u,%u,%u\n",pixel[0],pixel[1],pixel[2],pixel[3]);return 1;}
 if(ps4glCurrentContext()->texture_bytes!=volume_bytes_before){std::fprintf(out,"FAIL volume texture storage leak\n");return 1;}
 if(cordial_mipmap_upload_test(out))return 1;
 auto ctx=ps4glCurrentContext();if(ctx->renderbuffer_bytes){std::fprintf(out,"FAIL renderbuffer storage leak\n");return 1;}
 if(linker::dlclose(guest)||cordial_gl_present())return 1;
 GLuint rb,fb;glGenRenderbuffers(1,&rb);glBindRenderbuffer(GL_RENDERBUFFER,rb);
 glRenderbufferStorage(GL_RENDERBUFFER,GL_RGBA4,8,8);glGenFramebuffers(1,&fb);glBindFramebuffer(GL_FRAMEBUFFER,fb);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,rb);
 glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
 if(glGetError() || cordial_gl_present() || cordial_gl_reset() || cordial_gl_bind(1))return 1;
 ctx=ps4glCurrentContext();
 if(!ctx || ctx->renderbuffer_bytes || ctx->target_bytes || ctx->texture_cache_bytes || ctx->texture_bytes || ctx->renderbuffer || glIsRenderbuffer(rb)){
   std::fprintf(out,"FAIL renderbuffer context reset\n");return 1;
 }
 if(cordial_gl_stop())return 1;
 std::fprintf(out,"PASS shared renderbuffer color/depth/stencil GPU/sharing/lifetime/RGB/mip-upload/generation/GPU-base\n");
 std::fclose(out);return 0;
}
