#include <GLES2/gl2.h>
#include <stdint.h>
unsigned char cordial_gl_observed[16];
static const char* vs_source = "#version 100\nattribute vec2 position; void main(){gl_Position=vec4(position,0.0,1.0);}";
static const char* fs_source = "#version 100\nprecision mediump float; uniform vec4 tint; void main(){gl_FragColor=tint;}";
static int channel(unsigned char actual, int expected) { return actual >= expected-2 && actual <= expected+2; }
int cordial_gl_test(void) {
    GLfloat depth = -1;
    glClearDepthf(-2); glGetFloatv(GL_DEPTH_CLEAR_VALUE, &depth); if(depth != 0)return 12;
    glClearDepthf(2); glGetFloatv(GL_DEPTH_CLEAR_VALUE, &depth); if(depth != 1)return 13;
    glClearDepthf(.375f); glGetFloatv(GL_DEPTH_CLEAR_VALUE, &depth); if(depth != .375f)return 14;
    GLuint vs=glCreateShader(GL_VERTEX_SHADER),fs=glCreateShader(GL_FRAGMENT_SHADER);
    GLint status=0;
    glShaderSource(vs,1,&vs_source,0); glCompileShader(vs); glGetShaderiv(vs,GL_COMPILE_STATUS,&status);
    if (!status) return 1;
    glShaderSource(fs,1,&fs_source,0); glCompileShader(fs); glGetShaderiv(fs,GL_COMPILE_STATUS,&status);
    if (!status) return 2;
    GLuint program=glCreateProgram(); glAttachShader(program,vs); glAttachShader(program,fs);
    glBindAttribLocation(program,3,"position"); glLinkProgram(program); glGetProgramiv(program,GL_LINK_STATUS,&status);
    if (!status) return 3;
    glUseProgram(program); GLint tint=glGetUniformLocation(program,"tint"); if(tint<0)return 4;
    GLuint texture=0,fbo=0,vbo=0;
    glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
    glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,(GLfloat)GL_NEAREST);
    glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,(GLfloat)GL_CLAMP_TO_EDGE);
    const GLfloat mag_filter = GL_NEAREST;
    glTexParameterfv(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,&mag_filter);
    glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,-1.f);
    if(glGetError()!=GL_INVALID_ENUM)return 15;
    glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,__builtin_nanf(""));
    if(glGetError()!=GL_INVALID_ENUM)return 16;
    glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,1.e30f);
    if(glGetError()!=GL_INVALID_ENUM)return 17;
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,0);
    glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);
    if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return 5;
    const GLfloat positions[]={-.75f,-.75f,.75f,-.75f,0,.75f};
    glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferData(GL_ARRAY_BUFFER,sizeof(positions),positions,GL_STATIC_DRAW);
    glVertexAttribPointer(3,2,GL_FLOAT,GL_FALSE,0,0);glEnableVertexAttribArray(3);
    glViewport(0,0,16,16); glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);
    for(int round=0;round<2;++round) {
        glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);
        glUniform4f(tint,round?0:1,round?1:0,0,1);glDrawArrays(GL_TRIANGLES,0,3);
        struct { uint32_t before; unsigned char data[16*16*4]; uint32_t after; } pixels;
        pixels.before=0x12345678;pixels.after=0xabcdef01;
        for(unsigned i=0;i<sizeof(pixels.data);++i)pixels.data[i]=77;
        glReadPixels(0,0,16,16,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data);
        if(glGetError()!=GL_NO_ERROR)return 6;
        if(pixels.before!=0x12345678 || pixels.after!=0xabcdef01)return 7;
        const unsigned char* center=&pixels.data[(6*16+8)*4];
        for(int i=0;i<4;++i) { cordial_gl_observed[round*8+i]=center[i]; cordial_gl_observed[round*8+4+i]=pixels.data[i]; }
        if(!channel(center[0],round?0:255)||!channel(center[1],round?255:0)||!channel(center[2],0)||!channel(center[3],255))return 8+round;
        if(!channel(pixels.data[0],0)||!channel(pixels.data[1],0)||!channel(pixels.data[2],255)||!channel(pixels.data[3],255))return 10;
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fbo);/* Keep the texture for independent native state inspection and owner teardown. */glDeleteBuffers(1,&vbo);
    glUseProgram(0);glDeleteProgram(program);glDeleteShader(vs);glDeleteShader(fs);
    return glGetError()==GL_NO_ERROR ? 0 : 11;
}
