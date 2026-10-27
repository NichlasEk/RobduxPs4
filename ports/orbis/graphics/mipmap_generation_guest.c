#include <GLES2/gl2.h>
#include <stddef.h>
#define CHECK(x) do{if(!(x)){unsigned error=glGetError();if(error)cordial_mip_error=error;return __LINE__;}}while(0)
unsigned char cordial_mip_observed[4];
unsigned cordial_mip_error;
static int pixel(int r,int g,int b){
 glReadPixels(7,7,1,1,GL_RGBA,GL_UNSIGNED_BYTE,cordial_mip_observed);
 cordial_mip_error=glGetError();int expected[]={r,g,b,255};
 for(unsigned c=0;c<4;++c){int d=(int)cordial_mip_observed[c]-expected[c];if(d < -1 || d > 1)return 0;}
 return !cordial_mip_error;
}
int cordial_mipmap_generation_test(void){
 GLuint tex[2],fb;glGenTextures(2,tex);glGenFramebuffers(1,&fb);
 glBindTexture(GL_TEXTURE_2D,tex[1]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
 glBindFramebuffer(GL_FRAMEBUFFER,fb);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex[1],0);
 glBindTexture(GL_TEXTURE_2D,tex[0]);
 unsigned char base[16*16*4];
 for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x){unsigned i=(y*16+x)*4;int blue=(x+y)&1;base[i]=blue?0:255;base[i+1]=0;base[i+2]=blue?255:0;base[i+3]=255;}
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,base);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
 glGenerateMipmap(GL_TEXTURE_2D);CHECK(!glGetError());
 const char* vertex="#version 100\nattribute vec2 position;varying vec2 uv;void main(){uv=(position+1.0)*0.5;gl_Position=vec4(position,0,1);}";
 const char* fragment="#version 100\nprecision mediump float;varying vec2 uv;uniform sampler2D image;uniform float scale;uniform vec2 offset;void main(){gl_FragColor=texture2D(image,uv*scale+offset);}";
 GLuint vs=glCreateShader(GL_VERTEX_SHADER),fs=glCreateShader(GL_FRAGMENT_SHADER);GLint ok;
 glShaderSource(vs,1,&vertex,NULL);glCompileShader(vs);glGetShaderiv(vs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 glShaderSource(fs,1,&fragment,NULL);glCompileShader(fs);glGetShaderiv(fs,GL_COMPILE_STATUS,&ok);CHECK(ok);
 GLuint program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glBindAttribLocation(program,0,"position");glLinkProgram(program);glGetProgramiv(program,GL_LINK_STATUS,&ok);CHECK(ok);glUseProgram(program);
 GLint scale=glGetUniformLocation(program,"scale");CHECK(scale>=0);glUniform1i(glGetUniformLocation(program,"image"),0);
 GLfloat vertices[]={-1,-1,3,-1,-1,3};GLuint vbo;glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,0);glEnableVertexAttribArray(0);glViewport(0,0,16,16);

 for(unsigned mip=1;mip<5;++mip){glUniform1f(scale,(float)(1u<<mip));glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(128,0,128));}
 // Updating the base does not implicitly regenerate lower levels.
 for(unsigned i=0;i<16*16;++i){base[i*4]=0;base[i*4+1]=255;base[i*4+2]=0;}
 glTexSubImage2D(GL_TEXTURE_2D,0,0,0,16,16,GL_RGBA,GL_UNSIGNED_BYTE,base);CHECK(!glGetError());
 glUniform1f(scale,16);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(128,0,128));
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glUniform1f(scale,1);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(0,255,0));
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_NEAREST);
 glGenerateMipmap(GL_TEXTURE_2D);CHECK(!glGetError());glUniform1f(scale,16);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(0,255,0));
 // Invalid target preserves the generated chain.
 glGenerateMipmap(0xffff);CHECK(glGetError()==GL_INVALID_ENUM);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(0,255,0));
 // A changed base format cannot reuse incompatible lower levels.
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,base);
 glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==GL_INVALID_OPERATION);
 glGenerateMipmap(GL_TEXTURE_2D);CHECK(!glGetError());glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(0,255,0));
 // The provider now generates NPOT 2D chains; compressed bases remain unsupported.
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,3,5,0,GL_RGBA,GL_UNSIGNED_BYTE,base);
 glGenerateMipmap(GL_TEXTURE_2D);CHECK(!glGetError());glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(0,255,0));
 const unsigned char block[8]={0,0xf8,0,0xf8,0,0,0,0};
 glCompressedTexImage2D(GL_TEXTURE_2D,0,0x83f1,4,4,0,sizeof(block),block);CHECK(!glGetError());
 glGenerateMipmap(GL_TEXTURE_2D);CHECK(glGetError()==GL_INVALID_OPERATION);
 // Narrow chains halve only the non-unit dimension; 1x1 needs no tail allocation.
 for(unsigned y=0;y<8;++y){base[y*4]=(y&1)?0:255;base[y*4+1]=0;base[y*4+2]=(y&1)?255:0;base[y*4+3]=255;}
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,1,8,0,GL_RGBA,GL_UNSIGNED_BYTE,base);
 glGenerateMipmap(GL_TEXTURE_2D);CHECK(!glGetError());glUniform1f(scale,32);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(128,0,128));
 const unsigned char single[4]={0,255,255,255};
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,single);
 glGenerateMipmap(GL_TEXTURE_2D);CHECK(!glGetError());glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(0,255,255));
 // Generate from pending GPU work, retaining framebuffer and pack state.
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,base);
 GLuint source_fb;glGenFramebuffers(1,&source_fb);glBindFramebuffer(GL_FRAMEBUFFER,source_fb);
 glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex[0],0);
 glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
 glEnable(GL_SCISSOR_TEST);glScissor(0,0,8,16);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glDisable(GL_SCISSOR_TEST);
 glPixelStorei(GL_PACK_ALIGNMENT,8);glGenerateMipmap(GL_TEXTURE_2D);CHECK(!glGetError());
 GLint state;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&state);CHECK(state==(GLint)source_fb);
 glGetIntegerv(GL_PACK_ALIGNMENT,&state);CHECK(state==8);glPixelStorei(GL_PACK_ALIGNMENT,4);
 glBindFramebuffer(GL_FRAMEBUFFER,fb);glUniform1f(scale,16);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(128,0,128));
 // New GPU writes update level zero, while generated lower levels stay purple.
 glBindFramebuffer(GL_FRAMEBUFFER,source_fb);glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);
 glBindFramebuffer(GL_FRAMEBUFFER,fb);glUniform1f(scale,1);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(0,255,0));
 glUniform1f(scale,16);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(128,0,128));
 // Capture the bound texture, not the currently bound output framebuffer.
 glGenerateMipmap(GL_TEXTURE_2D);CHECK(!glGetError());glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(0,255,0));
 // Shader-written base and GPU copy destinations need the same freshness tracking.
 glClearColor(1,1,0,1);glClear(GL_COLOR_BUFFER_BIT);
 glBindTexture(GL_TEXTURE_2D,tex[1]);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
 glBindFramebuffer(GL_FRAMEBUFFER,source_fb);glUniform1f(scale,1);glDrawArrays(GL_TRIANGLES,0,3);CHECK(!glGetError());
 glBindTexture(GL_TEXTURE_2D,tex[0]);glGenerateMipmap(GL_TEXTURE_2D);CHECK(!glGetError());
 glBindFramebuffer(GL_FRAMEBUFFER,fb);glUniform1f(scale,16);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(255,255,0));
 glClearColor(1,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,16,16);
 glGenerateMipmap(GL_TEXTURE_2D);CHECK(!glGetError());glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(255,0,255));
 glDeleteFramebuffers(1,&source_fb);
 // Exercise the advertised maximum with a full twelve-level chain.
 static unsigned char large[2048u*2048u*4u];
 for(unsigned y=0;y<2048;++y)for(unsigned x=0;x<2048;++x){unsigned i=(y*2048+x)*4;int blue=x>=1024;large[i]=blue?0:255;large[i+1]=0;large[i+2]=blue?255:0;large[i+3]=255;}
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,2048,2048,0,GL_RGBA,GL_UNSIGNED_BYTE,large);
 glGenerateMipmap(GL_TEXTURE_2D);CHECK(!glGetError());
 glUniform1f(scale,16);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(128,0,128));
 // Sample both halves at the previously failing 64x64 level, including y>8.
 GLint shift=glGetUniformLocation(program,"offset");CHECK(shift>=0);
 glUniform1f(scale,.25f);glUniform2f(shift,0,.25f);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(255,0,0));
 glUniform2f(shift,.5f,.25f);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(0,0,255));
 glUniform2f(shift,0,0);glUniform1f(scale,16);
 // Rejected oversize storage preserves the generated maximum-size image.
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,2049,2048,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
 CHECK(glGetError()==GL_INVALID_VALUE);glDrawArrays(GL_TRIANGLES,0,3);CHECK(pixel(128,0,128));
 glUseProgram(0);glDisableVertexAttribArray(0);glDeleteBuffers(1,&vbo);glDeleteProgram(program);glDeleteShader(vs);glDeleteShader(fs);
 glDeleteFramebuffers(1,&fb);glDeleteTextures(2,tex);CHECK(!glGetError());return 0;
}
