/* Exercise the public GL calls so the same workload also runs on the control build. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "ps4gl/ps4gl.h"

static PS4GLContext ctx;

static void buffer_lifetime(void) {
    GLuint name=UINT32_MAX, collision=name-PS4GL_MAX_BUFFERS, vao;
    glGenVertexArrays(1,&vao);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER,name);
    glBufferData(GL_ARRAY_BUFFER,16,NULL,GL_STATIC_DRAW);
    glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,NULL);
    PS4GLBuffer *old=ctx.attribs[0].object;
    glBindBuffer(GL_ARRAY_BUFFER,collision);
    glBufferData(GL_ARRAY_BUFFER,32,NULL,GL_STATIC_DRAW);
    assert(glIsBuffer(collision) && glIsBuffer(name));
    glBindVertexArray(0);
    glDeleteBuffers(1,&name);
    assert(!glIsBuffer(name) && old->deleted);
    glBindBuffer(GL_ARRAY_BUFFER,name);
    glBufferData(GL_ARRAY_BUFFER,64,NULL,GL_STATIC_DRAW);
    glBindVertexArray(vao);
    assert(ctx.attribs[0].object==old && old->size==16);
    GLint size=0;
    glGetBufferParameteriv(GL_ARRAY_BUFFER,GL_BUFFER_SIZE,&size);
    assert(size==64);
    glBindVertexArray(0);
    glDeleteVertexArrays(1,&vao);
    assert(!old->name && glIsBuffer(name));
    glDeleteBuffers(1,&name);
    assert(!glIsBuffer(name) && glIsBuffer(collision));
    glDeleteBuffers(1,&collision);
}

static void texture_lifetime(void) {
    GLuint name=UINT32_MAX, collision=name-PS4GL_MAX_TEXTURES, fb;
    glGenFramebuffers(1,&fb);
    glBindFramebuffer(GL_FRAMEBUFFER,fb);
    glBindTexture(GL_TEXTURE_2D,name);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,4,4,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,name,0);
    const PS4GLTexture *old=ps4glTextureAtUnit(&ctx,0);
    glBindTexture(GL_TEXTURE_2D,collision);
    assert(ps4glTextureAtUnit(&ctx,0)->name==collision && glIsTexture(name));
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glDeleteTextures(1,&name);
    assert(!glIsTexture(name) && old->deleted);
    glBindTexture(GL_TEXTURE_2D,name);
    const PS4GLTexture *fresh=ps4glTextureAtUnit(&ctx,0);
    assert(fresh && fresh!=old && fresh->name==name);
    glBindFramebuffer(GL_FRAMEBUFFER,fb);
    assert(ps4glFramebufferTextureObject(&ctx)==old);
    glDeleteFramebuffers(1,&fb);
    assert(!old->name && glIsTexture(name));
    glDeleteTextures(1,&name);
    assert(!glIsTexture(name) && glIsTexture(collision));
    glDeleteTextures(1,&collision);
}

static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return ts.tv_sec+ts.tv_nsec*1e-9;
}

/* Optional microbenchmark. Exclude generation, allocation and cleanup. */
static void measure(unsigned count) {
    GLuint buffers[512],textures[512],arrays[2];
    glGenBuffers(count,buffers);
    glGenTextures(count,textures);
    glGenVertexArrays(2,arrays);
    for(unsigned i=0;i<count;++i) {
        assert(!glIsBuffer(buffers[i]) && !glIsTexture(textures[i]));
        glBindBuffer(GL_ARRAY_BUFFER,buffers[i]);
        glBindTexture(GL_TEXTURE_2D,textures[i]);
    }
    unsigned sum=0;
    const unsigned loops=200000;
    double start=now();
    for(unsigned i=0;i<loops;++i) {
        GLuint b=buffers[(i*73)%count];
        glBindBuffer(GL_ARRAY_BUFFER,b);
        glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,NULL);
        sum+=ctx.attribs[0].object->name==b;
    }
    double buffer=now();
    for(unsigned i=0;i<loops;++i) {
        GLuint t=textures[(i*73)%count];
        glBindTexture(GL_TEXTURE_2D,t);
        sum+=ps4glTextureAtUnit(&ctx,0)->name==t;
    }
    double texture=now();
    for(unsigned i=0;i<loops/10;++i)glBindVertexArray(arrays[i%2]);
    double end=now();
    assert(sum==loops*2);
    printf("objects=%u buffer_ns=%.2f texture_ns=%.2f vao_ns=%.2f\n",count,
           (buffer-start)*1e9/loops,(texture-buffer)*1e9/loops,(end-texture)*1e10/loops);
    glDeleteVertexArrays(2,arrays);
    glDeleteBuffers(count,buffers);
    glDeleteTextures(count,textures);
}

int main(int argc,char **argv) {
    assert(ps4glInit(&ctx,16,16));
    ps4glMakeCurrent(&ctx);
    assert(!glIsTexture(0) && !glIsBuffer(0));
    buffer_lifetime();
    texture_lifetime();
    if(argc==2 && !strcmp(argv[1],"--bench")) {
        measure(8);
        measure(128);
        measure(512);
    }
    assert(glGetError()==GL_NO_ERROR);
    ps4glDestroyFramebuffers(&ctx);
    ps4glDestroyTextures(&ctx);
    ps4glDestroyBuffers(&ctx);
    ps4glMakeCurrent(NULL);
    puts("PASS GL object lookup: collisions, deleted names, VAO and FBO ownership, slot reuse");
}
