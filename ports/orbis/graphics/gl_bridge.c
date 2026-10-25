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
static int begin_frame(PS4GLContext* ctx) {
    (void)ctx;
    if (frames.state == 2 && ps4glFramePresent(&frames)) return 0;
    return ps4glFrameBegin(&frames) == 0;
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
    context->begin_frame=begin_frame;
    ps4glMakeCurrent(context);
    ps4glConfigureVertexDevice(display.physical,display.device);
    ps4glConfigureShaderCompiler(display.pass,ps4glCompileLegacyGLSL,ps4glLinkLegacyGLSL);
    return 0;
}
int cordial_gl_stop(void) {
    if (frames.state && ps4glFramePresent(&frames)) return 1;
    if (ps4glFrameDestroy(&frames)) return 2;
    ps4glReleaseVertexSnapshots(context);
    ps4glDestroyFramebuffers(context); ps4glDestroyTextures(context); ps4glDestroyBuffers(context);
    ps4glDestroyPrograms(display.device,context);
    ps4glMakeCurrent(NULL); ps4glGLSLFinalize(); free(context); context=NULL;
    if (ps4glDisplayDestroy(&display)) return 3;
    vk_ps4_log_close();
    return 0;
}
void* cordial_gl_proc(const char* name) {
    if (!strcmp(name,"glReadPixels")) return (void*)&read_pixels;
    return (void*)ps4glGetProcAddress(name);
}
