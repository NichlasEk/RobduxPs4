#include "gl_bridge.h"
#include "ps4gl.h"
#include "ps4gl-glsl.h"
#include "ps4gl-display.h"
#include "ps4gl-frame.h"
#include "vk_ps4_log.h"
#include <stdlib.h>
#include <string.h>
static PS4GLDisplayOwner display;
static PS4GLFrameOwner frames;
static PS4GLContext* context;
#include "gl_reflection.inc"
static int begin_frame(PS4GLContext* ctx) {
    (void)ctx;
    if (frames.state == 2 && ps4glFramePresent(&frames)) return 0;
    return ps4glFrameBegin(&frames) == 0;
}
static int finish_commands(PS4GLContext* ctx){
    if(ctx!=context || frames.failed)return 0;
    if(frames.state==1){
        if(frames.context!=ctx || ps4glFrameSubmit(&frames))return 0;
    }
    /* State 2 has already passed the queue fence wait. Never replay its draws
       on repeated Finish/Flush calls, and leave presentation to the owner. */
    return !ctx->command;
}
static int sync_texture(PS4GLContext* ctx,PS4GLTexture* texture){
    if(!texture->render_target || texture->cpu_contents_defined)return 1;
    if(frames.state==1 && ps4glFrameSubmit(&frames))return 0;
    if(ctx->command || !ctx->capture_texture)return 0;
    size_t bytes=(size_t)texture->width*texture->height*4;
    unsigned char* pixels=bytes?malloc(bytes):NULL;
    if(!pixels)return 0;
    if(!ctx->capture_texture(ctx,texture,pixels)){free(pixels);return 0;}
    free(texture->pixels);texture->pixels=pixels;texture->cpu_contents_defined=GL_TRUE;
    return 1;
}
static void read_pixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void* out) {
    // GLES readback is synchronous: complete queued draws before the inherited
    // backend's completed-frame readback path. Keep snapshots until presentation.
    if (frames.state == 1 && ps4glFrameSubmit(&frames)) {
        if (context && !context->error) context->error = GL_INVALID_OPERATION;
        return;
    }
    glReadPixels(x, y, w, h, format, type, out);
}
static void clear_depth_float(GLfloat depth) {
    glClearDepth((double)depth);
}
static void get_float(GLenum pname, GLfloat* values) {
    /* The inherited desktop subset omits the GLES depth-clear query. */
    if (context && pname == 0x0B73 && values) *values = context->clear_depth;
    else glGetFloatv(pname, values);
}
static void texture_parameter_float(GLenum target, GLenum pname, GLfloat value) {
    /* GLES2 texture parameters are enums. Reject non-enums before a float-to-int
       conversion: NaN and out-of-range guest values must not cause C UB. */
    if (!(value >= 0 && value <= 65535) || value != (GLfloat)(GLint)value) {
        if (context && !context->error) context->error = GL_INVALID_ENUM;
        return;
    }
    glTexParameteri(target, pname, (GLint)value);
}
static void texture_parameter_vector(GLenum target, GLenum pname, const GLfloat* values) {
    texture_parameter_float(target, pname, values[0]);
}
int cordial_gl_start(FILE* log) {
    vk_ps4_log_open("/data/cordial-vulkan.log");
    fprintf(log,"BEGIN native Vulkan display\n");
    if (ps4glDisplayInit(&display)) { fprintf(log,"FAIL display %d\n",display.last_result); return 1; }
    fprintf(log,"PASS native Vulkan display %ux%u\n",display.width,display.height);
    if (ps4glFrameInit(&frames,display.device,display.queue,display.swap,display.pass,
                      display.images,display.targets,display.width,display.height)) return 2;
    memcpy(frames.depth_images,display.depth_images,sizeof(frames.depth_images));
    context=calloc(1,sizeof(*context));
    if (!context || !ps4glInit(context,display.width,display.height) || !ps4glGLSLInitialize()) return 3;
    context->default_depth_stencil=1;
    context->begin_frame=begin_frame; context->sync_texture=sync_texture; context->finish_commands=finish_commands;
    ps4glMakeCurrent(context);
    ps4glConfigureVertexDevice(display.physical,display.device);
    ps4glConfigureShaderCompiler(display.pass,ps4glCompileLegacyGLSL,ps4glLinkLegacyGLSL);
    return 0;
}
int cordial_gl_bind(int active) {
    if (!active && frames.state == 1 && ps4glFrameSubmit(&frames)) return 1;
    ps4glMakeCurrent(active ? context : NULL);
    return 0;
}
int cordial_gl_present(void) { return ps4glFramePresent(&frames); }
unsigned cordial_gl_present_count(void) { return frames.frames; }
int cordial_gl_reset(void) {
    if (ps4glFrameQuiesce(&frames)) return 1;
    ps4glReleaseVertexSnapshots(context);
    ps4glDestroyFramebuffers(context); ps4glDestroyRenderbuffers(context); ps4glDestroyTextures(context); ps4glDestroyBuffers(context);
    ps4glDestroyPrograms(display.device,context);
    if (!ps4glInit(context,display.width,display.height)) return 1;
    context->default_depth_stencil=1; context->begin_frame=begin_frame; context->sync_texture=sync_texture; context->finish_commands=finish_commands;
    ps4glMakeCurrent(context);
    ps4glConfigureVertexDevice(display.physical,display.device);
    ps4glConfigureShaderCompiler(display.pass,ps4glCompileLegacyGLSL,ps4glLinkLegacyGLSL);
    ps4glMakeCurrent(NULL);
    return 0;
}
int cordial_gl_geometry(int* width,int* height) {
    if(!context || !display.ready || !width || !height)return 1;
    *width=(int)display.width;*height=(int)display.height;return 0;
}
int cordial_gl_stop(void) {
    if (frames.state && ps4glFramePresent(&frames)) return 1;
    if (ps4glFrameDestroy(&frames)) return 2;
    ps4glReleaseVertexSnapshots(context);
    ps4glDestroyFramebuffers(context); ps4glDestroyRenderbuffers(context); ps4glDestroyTextures(context); ps4glDestroyBuffers(context);
    ps4glDestroyPrograms(display.device,context);
    ps4glMakeCurrent(NULL); ps4glGLSLFinalize(); free(context); context=NULL;
    if (ps4glDisplayDestroy(&display)) return 3;
    vk_ps4_log_close();
    return 0;
}
void* cordial_gl_proc(const char* name) {
    if (!strcmp(name,"glGetActiveUniform")) return (void*)&get_active_uniform;
    if (!strcmp(name,"glGetProgramiv")) return (void*)&get_program;
    if (!strcmp(name,"glClearDepthf")) return (void*)&clear_depth_float;
    if (!strcmp(name,"glGetFloatv")) return (void*)&get_float;
    if (!strcmp(name,"glTexParameterf")) return (void*)&texture_parameter_float;
    if (!strcmp(name,"glTexParameterfv")) return (void*)&texture_parameter_vector;
    if (!strcmp(name,"glReadPixels")) return (void*)&read_pixels;
    return (void*)ps4glGetProcAddress(name);
}
