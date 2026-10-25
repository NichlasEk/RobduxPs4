#include <EGL/egl.h>
#include <GLES2/gl2.h>
extern int cordial_gl_test(void);
static EGLint config_attrs[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RED_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE};
static EGLint context_attrs[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
int cordial_egl_test(void* native_window) {
    EGLDisplay display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if(display==EGL_NO_DISPLAY)return 101;
    EGLint major=-1,minor=-1,count=-1;
    if(!eglInitialize(display,&major,&minor)||major!=1||minor!=4)return 102;
    EGLConfig config=0;
    if(!eglChooseConfig(display,config_attrs,&config,1,&count)||count!=1||!config)return 103;
    EGLint by_id[]={EGL_CONFIG_ID,1,EGL_RED_SIZE,99,EGL_NONE};
    EGLConfig selected=0;
    if(!eglChooseConfig(display,by_id,&selected,1,&count)||count!=1||selected!=config)return 125;
    by_id[1]=2;
    if(!eglChooseConfig(display,by_id,&selected,1,&count)||count!=0)return 126;
    EGLint bits=-1;
    if(!eglGetConfigAttrib(display,config,EGL_SURFACE_TYPE,&bits)||bits!=EGL_WINDOW_BIT)return 104;
    EGLint pbuffer_attrs[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_NONE};
    if(!eglChooseConfig(display,pbuffer_attrs,&config,1,&count)||count!=0)return 105;
    if(eglCreatePbufferSurface(display,config,0)!=EGL_NO_SURFACE||eglGetError()!=EGL_BAD_MATCH||eglGetError()!=EGL_SUCCESS)return 106;
    if(eglCreateWindowSurface(display,config,(EGLNativeWindowType)0,0)!=EGL_NO_SURFACE||eglGetError()!=EGL_BAD_NATIVE_WINDOW)return 107;
    EGLSurface surface=eglCreateWindowSurface(display,config,(EGLNativeWindowType)native_window,0);
    if(surface==EGL_NO_SURFACE)return 108;
    EGLint w=0,h=0;
    if(!eglQuerySurface(display,surface,EGL_WIDTH,&w)||!eglQuerySurface(display,surface,EGL_HEIGHT,&h)||w!=1280||h!=720)return 109;
    EGLContext context=eglCreateContext(display,config,EGL_NO_CONTEXT,context_attrs);
    if(context==EGL_NO_CONTEXT||eglGetCurrentContext()!=EGL_NO_CONTEXT)return 110;
    if(!eglMakeCurrent(display,surface,surface,context)||eglGetCurrentContext()!=context)return 111;
    if(!eglSwapInterval(display,0))return 112;
    if(eglGetProcAddress("glClearDepthf")==0||eglGetProcAddress("glDefinitelyNotSupported")!=0)return 113;
    void (*set_depth)(GLfloat)=(void(*)(GLfloat))eglGetProcAddress("glClearDepthf");
    GLfloat resolved_depth=0; set_depth(.625f);glGetFloatv(GL_DEPTH_CLEAR_VALUE,&resolved_depth);
    if(resolved_depth!=.625f)return 124;
    int gl_result=cordial_gl_test();if(gl_result)return 200+gl_result;
    for(int frame=0;frame<2;++frame) {
        glBindFramebuffer(GL_FRAMEBUFFER,0);glViewport(0,0,w,h);
        glClearColor(frame?0:1,frame?1:0,0,1);glClear(GL_COLOR_BUFFER_BIT);
        if(glGetError()!=GL_NO_ERROR||!eglSwapBuffers(display,surface))return 114;
    }
    /* Deletion while current must preserve the binding until explicit release. */
    if(!eglDestroyContext(display,context)||!eglDestroySurface(display,surface)||eglGetCurrentContext()!=context)return 115;
    if(!eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT)||eglGetCurrentContext()!=EGL_NO_CONTEXT)return 116;
    if(eglMakeCurrent(display,surface,surface,context)||eglGetError()!=EGL_BAD_CONTEXT)return 117;
    EGLContext fresh=eglCreateContext(display,config,EGL_NO_CONTEXT,context_attrs);
    EGLSurface fresh_surface=eglCreateWindowSurface(display,config,(EGLNativeWindowType)native_window,0);
    if(!fresh||fresh==context||!fresh_surface||fresh_surface==surface)return 118;
    if(!eglMakeCurrent(display,fresh_surface,fresh_surface,fresh))return 119;
    GLfloat clear_depth=-1; glGetFloatv(GL_DEPTH_CLEAR_VALUE,&clear_depth);
    if(clear_depth!=1.f)return 120;
    if(!eglTerminate(display)||eglGetCurrentContext()!=fresh)return 121;
    if(!eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT)||eglGetCurrentContext()!=EGL_NO_CONTEXT)return 122;
    return eglGetError()==EGL_SUCCESS ? 0 : 123;
}
