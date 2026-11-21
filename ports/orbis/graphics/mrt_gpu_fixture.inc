/* Authored test shaders only. Check independent GPU outputs, not compile flags. */
static int mrt_gpu_test(FILE* out){
 auto read=reinterpret_cast<void(*)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)>(cordial_gl_proc("glReadPixels"));CHECK(read);
 CHECK(cordial_gl_proc("glReadBuffer"));
 GLint limit=0;glGetIntegerv(GL_MAX_DRAW_BUFFERS,&limit);CHECK(limit==4);
 glGetIntegerv(GL_MAX_COLOR_ATTACHMENTS,&limit);CHECK(limit==4);
 const char* vertex="#version 300 es\nlayout(location=0) in vec2 position;void main(){gl_Position=vec4(position,0,1);}";
 const char* fragment="#version 300 es\nprecision highp float;layout(location=0) out vec4 a;layout(location=1) out vec2 b;layout(location=2) out vec4 c;layout(location=3) out vec4 d;void main(){a=vec4(1,0,0,1);b=vec2(0,1);c=vec4(0,0,1,1);d=vec4(1);}";
 GLuint program=compile_program(out,vertex,fragment);CHECK(program);
 GLuint textures[4]={},fb=0,depth=0,buffer=0;glGenTextures(4,textures);
 for(unsigned i=0;i<4;++i){glBindTexture(GL_TEXTURE_2D,textures[i]);glTexStorage2D(GL_TEXTURE_2D,1,i==3?GL_RGB10_A2:GL_RGBA8,16,16);}
 glGenFramebuffers(1,&fb);glBindFramebuffer(GL_FRAMEBUFFER,fb);
 for(unsigned i=0;i<4;++i)glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0+i,GL_TEXTURE_2D,textures[i],0);
 glGenRenderbuffers(1,&depth);glBindRenderbuffer(GL_RENDERBUFFER,depth);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH24_STENCIL8,16,16);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,depth);
 CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 GLenum outputs[]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT0+1,GL_COLOR_ATTACHMENT0+2,GL_COLOR_ATTACHMENT0+3};glDrawBuffers(4,outputs);
 float vertices[]={-1,-1,3,-1,-1,3};glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);
 glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);glEnableVertexAttribArray(0);glUseProgram(program);glViewport(0,0,16,16);
 glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);glDisable(GL_STENCIL_TEST);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glDepthMask(GL_TRUE);
 glClearColor(0,0,0,0);glClearDepth(1);glClearStencil(0);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);
 glDrawArrays(GL_TRIANGLES,0,3);CHECK(glGetError()==GL_NO_ERROR);
 const unsigned char expected[4][4]={{255,0,0,255},{0,255,0,0},{0,0,255,255},{255,255,255,255}};
 for(unsigned i=0;i<4;++i){unsigned char pixel[4]={};glReadBuffer(GL_COLOR_ATTACHMENT0+i);read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
   std::fprintf(out,"MRT attachment=%u pixel=%u,%u,%u,%u\n",i,pixel[0],pixel[1],pixel[2],pixel[3]);
   CHECK(glGetError()==GL_NO_ERROR);CHECK(!std::memcmp(pixel,expected[i],i==1?2:4));}
 /* Only attachment 2 is cleared, respecting the scissor. Other outputs survive. */
 glEnable(GL_SCISSOR_TEST);glScissor(0,0,8,8);const GLfloat yellow[]={1,1,0,1};glClearBufferfv(0x1800,2,yellow);glDisable(GL_SCISSOR_TEST);
 unsigned char pixel[4]={};glReadBuffer(GL_COLOR_ATTACHMENT0+2);read(2,2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(pixel[0]==255&&pixel[1]==255&&pixel[2]==0);
 read(12,12,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(pixel[0]==0&&pixel[1]==0&&pixel[2]==255);
 glReadBuffer(GL_COLOR_ATTACHMENT0);read(2,2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(!std::memcmp(pixel,expected[0],4));
 /* Sparse draw-buffer selection: clear 1 and 3 only, with 0 and 2 disabled. */
 GLenum sparse[]={0,GL_COLOR_ATTACHMENT0+1,0,GL_COLOR_ATTACHMENT0+3};glDrawBuffers(4,sparse);glClearColor(0,1,1,1);glClear(GL_COLOR_BUFFER_BIT);
 glReadBuffer(GL_COLOR_ATTACHMENT0+3);read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(pixel[0]==0&&pixel[1]==255&&pixel[2]==255&&pixel[3]==255);
 glReadBuffer(GL_COLOR_ATTACHMENT0);read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(!std::memcmp(pixel,expected[0],4));
 /* The shared depth buffer must reject a repeated equal-depth draw on all MRTs. */
 glDrawBuffers(4,outputs);glDrawArrays(GL_TRIANGLES,0,3);
 glReadBuffer(GL_COLOR_ATTACHMENT0+3);read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(pixel[0]==0&&pixel[1]==255&&pixel[2]==255);
 /* Stencil rejects all outputs, and blending retains every destination. */
 glDisable(GL_DEPTH_TEST);glEnable(GL_STENCIL_TEST);glStencilFunc(GL_NEVER,1,255);glDrawArrays(GL_TRIANGLES,0,3);glDisable(GL_STENCIL_TEST);glStencilFunc(GL_ALWAYS,0,255);
 glReadBuffer(GL_COLOR_ATTACHMENT0+3);read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(pixel[0]==0&&pixel[1]==255&&pixel[2]==255);
 glEnable(GL_BLEND);glBlendFunc(GL_ZERO,GL_ONE);glDrawArrays(GL_TRIANGLES,0,3);glDisable(GL_BLEND);glBlendFunc(GL_ONE,GL_ZERO);
 glReadBuffer(GL_COLOR_ATTACHMENT0+3);read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);std::fprintf(out,"MRT blended pixel=%u,%u,%u,%u\n",pixel[0],pixel[1],pixel[2],pixel[3]);CHECK(pixel[0]==0&&pixel[1]==255&&pixel[2]==255);
 /* Read selection drives blits independently of the destination draw mask. */
 GLenum only_second[]={0,GL_COLOR_ATTACHMENT0+1};glDrawBuffers(2,only_second);glReadBuffer(GL_COLOR_ATTACHMENT0);
 glBlitFramebuffer(0,0,16,16,0,0,16,16,GL_COLOR_BUFFER_BIT,GL_NEAREST);
 glReadBuffer(GL_COLOR_ATTACHMENT0+1);read(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(!std::memcmp(pixel,expected[0],4));
 glReadBuffer(GL_COLOR_ATTACHMENT0+2);read(2,2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);CHECK(pixel[0]==255&&pixel[1]==255&&pixel[2]==0);
 CHECK(glGetError()==GL_NO_ERROR);
 glDisable(GL_DEPTH_TEST);glDisableVertexAttribArray(0);glUseProgram(0);glBindBuffer(GL_ARRAY_BUFFER,0);
 glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fb);glDeleteRenderbuffers(1,&depth);glDeleteTextures(4,textures);glDeleteBuffers(1,&buffer);glDeleteProgram(program);
 CHECK(!cordial_gl_present());CHECK(glGetError()==GL_NO_ERROR);
 std::fprintf(out,"PASS MRT four independent GPU targets, vec2 output, mixed formats, read selection, selective/scissored clear, sparse buffers, blit, blend and shared depth/stencil\n");return 0;
}
