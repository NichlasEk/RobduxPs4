#include <GLES2/gl2.h>
#include <stdint.h>
unsigned char cordial_gl_observed[16];
static const char* vs_source = "#version 100\nattribute vec2 position; uniform mat4 transform; void main(){gl_Position=transform*vec4(position,0.0,1.0);}";
static const char* fs_source = "#version 100\nprecision mediump float; uniform vec4 tint; uniform float weights[2]; void main(){gl_FragColor=tint*(weights[0]+weights[1]);}";
static int channel(unsigned char actual, int expected) { return actual >= expected-2 && actual <= expected+2; }
int cordial_gl_test(void) {
    glReleaseShaderCompiler();glReleaseShaderCompiler();if(glGetError()!=GL_NO_ERROR)return 29;
    GLfloat depth = -1;
    glClearDepthf(-2); glGetFloatv(GL_DEPTH_CLEAR_VALUE, &depth); if(depth != 0)return 12;
    glClearDepthf(2); glGetFloatv(GL_DEPTH_CLEAR_VALUE, &depth); if(depth != 1)return 13;
    glClearDepthf(.375f); glGetFloatv(GL_DEPTH_CLEAR_VALUE, &depth); if(depth != .375f)return 14;
    GLuint vs=glCreateShader(GL_VERTEX_SHADER),fs=glCreateShader(GL_FRAGMENT_SHADER);
    GLint status=0;
    glShaderSource(vs,1,&vs_source,0); glCompileShader(vs); glGetShaderiv(vs,GL_COMPILE_STATUS,&status);
    if (!status) return 1;
    glReleaseShaderCompiler();
    glShaderSource(fs,1,&fs_source,0); glCompileShader(fs); glGetShaderiv(fs,GL_COMPILE_STATUS,&status);
    if (!status) return 2;
    GLuint program=glCreateProgram(); glAttachShader(program,vs); glAttachShader(program,fs);
    glBindAttribLocation(program,3,"position"); glLinkProgram(program); glGetProgramiv(program,GL_LINK_STATUS,&status);
    if (!status) return 3;
    glReleaseShaderCompiler();
    glUseProgram(program); GLint tint=glGetUniformLocation(program,"tint"); if(tint<0)return 4;
    GLint count=-1, longest=-1;
    glGetProgramiv(program,GL_ACTIVE_UNIFORMS,&count);
    glGetProgramiv(program,GL_ACTIVE_UNIFORM_MAX_LENGTH,&longest);
    if(count!=3 || longest!=11)return 18;
    unsigned found=0;
    for(GLuint i=0;i<(GLuint)count;++i) {
        struct { char name[68]; uint32_t guard; } entry;
        entry.guard=0x12345678;
        GLsizei length=-1; GLint size=-1; GLenum type=0;
        glGetActiveUniform(program,i,sizeof(entry.name),&length,&size,&type,entry.name);
        if(entry.guard!=0x12345678 || length<1 || entry.name[length]!=0)return 19;
        if(type==GL_FLOAT_MAT4 && size==1 && length==9) found|=1;
        else if(type==GL_FLOAT_VEC4 && size==1 && length==4) found|=2;
        else if(type==GL_FLOAT && size==2 && length==10) found|=4;
        else return 21;
        if(glGetUniformLocation(program,entry.name)<0)return 22;
        char tiny[3]={'x','x','x'}; GLsizei short_length=-1;
        glGetActiveUniform(program,i,2,&short_length,&size,&type,tiny);
        if(short_length!=1 || tiny[0]!=entry.name[0] || tiny[1]!=0 || tiny[2]!='x')return 23;
        tiny[0]='q';
        glGetActiveUniform(program,i,0,&short_length,&size,&type,tiny);
        if(short_length!=0 || tiny[0]!='q' || tiny[2]!='x')return 24;
    }
    if(found!=7)return 25;
    GLsizei untouched_length=77; GLint untouched_size=88; GLenum untouched_type=99; char untouched_name='q';
    glGetActiveUniform(program,count,1,&untouched_length,&untouched_size,&untouched_type,&untouched_name);
    if(glGetError()!=GL_INVALID_VALUE || untouched_length!=77 || untouched_size!=88 || untouched_type!=99 || untouched_name!='q')return 26;
    glGetActiveUniform(program,0,-1,&untouched_length,&untouched_size,&untouched_type,&untouched_name);
    if(glGetError()!=GL_INVALID_VALUE || untouched_name!='q')return 27;
    glGetActiveUniform(0,0,1,&untouched_length,&untouched_size,&untouched_type,&untouched_name);
    if(glGetError()!=GL_INVALID_VALUE || untouched_name!='q')return 28;
    static const GLfloat identity[]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    const GLfloat weights[]={.25f,.75f};
    glUniformMatrix4fv(glGetUniformLocation(program,"transform"),1,GL_FALSE,identity);
    glUniform1fv(glGetUniformLocation(program,"weights[0]"),2,weights);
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
        if(round){
            glCompileShader(0);glReleaseShaderCompiler();
            if(glGetError()!=GL_INVALID_VALUE)return 30;
            glReleaseShaderCompiler();glCompileShader(fs);glGetShaderiv(fs,GL_COMPILE_STATUS,&status);
            if(!status)return 31;
            GLuint later=glCreateProgram();glAttachShader(later,vs);glAttachShader(later,fs);
            glLinkProgram(later);glGetProgramiv(later,GL_LINK_STATUS,&status);if(!status)return 32;
            glDeleteProgram(later);glReleaseShaderCompiler();
        }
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
