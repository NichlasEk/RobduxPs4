#include "egl_abi.h"
#include "gl_bridge.h"
#include "../runtime/window.h"
#include <orbis/libkernel.h>
#include <string.h>
#include <errno.h>

_Static_assert(sizeof(EGLint)==4 && sizeof(EGLBoolean)==4 && sizeof(EGLContext)==8, "Android x86-64 EGL ABI");

/* PS4GL has a process-global current context and compiler. Enforce its owner
 * here; a second render thread must not silently corrupt the first context. */
static FILE* output;
static int trace_enabled;
static unsigned trace_events;
void cordial_egl_trace(int enabled) { trace_enabled=!!enabled; }
static OrbisPthread owner;
static OrbisPthreadKey error_key;
static int attached, initialized, backend, bound, dead_context, dead_surface;
static char display_token, config_token, window_token;
static void* native_window;
static EGLContext context_handle;
static EGLSurface surface_handle;
static unsigned presentations;
static uintptr_t serial = 0x10000;
static EGLBoolean fail(EGLint error) {
    if (attached) scePthreadSetspecific(error_key,(void*)(uintptr_t)error);
    return EGL_FALSE;
}
static int owned(void) {
    if (!attached || scePthreadSelf()!=__atomic_load_n(&owner,__ATOMIC_ACQUIRE)) return fail(EGL_BAD_ACCESS);
    return 1;
}
static int display_valid(EGLDisplay display, int need_init) {
    if (!owned()) return 0;
    if (display != &display_token) return fail(EGL_BAD_DISPLAY);
    if (need_init && !initialized) return fail(EGL_NOT_INITIALIZED);
    return 1;
}
static int config_valid(EGLDisplay display, EGLConfig config) {
    if (!display_valid(display,1)) return 0;
    if (config != &config_token) return fail(EGL_BAD_CONFIG);
    return 1;
}
static int collect(void) {
    if (bound) return 1;
    if (dead_context && context_handle) {
        if (cordial_gl_reset()) return fail(EGL_BAD_ALLOC);
        context_handle=NULL; dead_context=0;
    }
    if (dead_surface) {
        if(surface_handle)cordial_window_release(native_window);
        surface_handle=NULL; dead_surface=0;
    }
    if (!initialized && backend && !context_handle && !surface_handle) {
        if (cordial_gl_stop()) return fail(EGL_BAD_ALLOC);
        backend=0;
    }
    return 1;
}
int cordial_egl_attach(FILE* log) {
    if (attached || scePthreadKeyCreate(&error_key,NULL)) return 1;
    output=log; owner=scePthreadSelf(); attached=1; __atomic_store_n(&presentations,0,__ATOMIC_RELAXED); return 0;
}
/* Explicit one-time bootstrap handoff, before any EGL objects exist. The
 * native display may already exist for the Android window, but is unbound.
 * The first eglGetDisplay caller claims exclusive ownership atomically. */
int cordial_egl_release_owner(void) {
    if(!owned() || initialized || bound || context_handle || surface_handle)return 1;
    if(backend && cordial_gl_bind(0))return 1;
    __atomic_store_n(&owner,(OrbisPthread)0,__ATOMIC_RELEASE);
    return 0;
}
int cordial_egl_detach(void) {
    if (!owned() || bound || context_handle || surface_handle || backend) return 1;
    if(native_window && cordial_window_references(native_window)!=1)return 1;
    if (scePthreadKeyDelete(error_key)) return 1;
    cordial_window_release(native_window);native_window=NULL;
    attached=initialized=0; output=NULL; return 0;
}
/* Optional ALooper pulse. Only the current renderer owner may acquire a
 * loading image. The bridge also refuses active and submitted client frames. */
void cordial_egl_loading_idle(void){
    if(scePthreadSelf()!=__atomic_load_n(&owner,__ATOMIC_ACQUIRE))return;
    if(attached && bound && backend)cordial_gl_loading_bound();
}
unsigned cordial_egl_presentations(void) { return __atomic_load_n(&presentations,__ATOMIC_RELAXED); }
static int start_backend(void) {
    if(!backend){
        if(cordial_gl_start(output))return fail(EGL_NOT_INITIALIZED);
        backend=1;
        if(cordial_gl_bind(0))return fail(EGL_NOT_INITIALIZED);
    }
    int width,height;
    if(cordial_gl_geometry(&width,&height))return fail(EGL_NOT_INITIALIZED);
    if(!native_window)native_window=cordial_window_create(width,height,&window_token);
    if(!native_window)return fail(EGL_BAD_ALLOC);
    if(cordial_window_width(native_window)!=width||cordial_window_height(native_window)!=height)return fail(EGL_BAD_MATCH);
    return 1;
}
void* cordial_egl_native_window(void) {
    return owned()&&start_backend()?native_window:NULL;
}
static EGLint egl_error(void) {
    if (!attached) return EGL_SUCCESS;
    uintptr_t value=(uintptr_t)scePthreadGetspecific(error_key);
    scePthreadSetspecific(error_key,NULL);
    return value ? (EGLint)value : EGL_SUCCESS;
}
static EGLDisplay egl_display(void* native) {
    if (native) { fail(EGL_BAD_PARAMETER); return NULL; }
    if(attached){
        OrbisPthread empty=(OrbisPthread)0;
        __atomic_compare_exchange_n(&owner,&empty,scePthreadSelf(),0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
    }
    if (!owned()) return NULL;
    return &display_token;
}
static EGLBoolean egl_initialize(EGLDisplay display, EGLint* major, EGLint* minor) {
    if (!display_valid(display,0)) return EGL_FALSE;
    if(!start_backend())return EGL_FALSE;
    initialized=1;
    if (major) *major=1;
    if (minor) *minor=4;
    return EGL_TRUE;
}
static int attribute(EGLint key, EGLint* value) {
    switch(key) {
    case EGL_CONFIG_ID: *value=1; break;
    case EGL_RED_SIZE: case EGL_GREEN_SIZE: case EGL_BLUE_SIZE: case EGL_ALPHA_SIZE: *value=8; break;
    case EGL_BUFFER_SIZE: case EGL_DEPTH_SIZE: *value=32; break;
    case EGL_STENCIL_SIZE: *value=8; break;
    case EGL_SURFACE_TYPE: *value=EGL_WINDOW_BIT; break;
    case EGL_RENDERABLE_TYPE: *value=EGL_OPENGL_ES2_BIT; break;
    case EGL_CONFORMANT: *value=0; break;
    case EGL_CONFIG_CAVEAT: *value=EGL_NON_CONFORMANT_CONFIG; break;
    case EGL_COLOR_BUFFER_TYPE: *value=EGL_RGB_BUFFER; break;
    case EGL_NATIVE_RENDERABLE: *value=EGL_FALSE; break;
    case EGL_TRANSPARENT_TYPE: *value=EGL_NONE; break;
    case EGL_MIN_SWAP_INTERVAL: case EGL_MAX_SWAP_INTERVAL: *value=1; break;
    case EGL_BIND_TO_TEXTURE_RGB: case EGL_BIND_TO_TEXTURE_RGBA:
    case EGL_LEVEL: case EGL_SAMPLE_BUFFERS: case EGL_SAMPLES:
    case EGL_LUMINANCE_SIZE: case EGL_ALPHA_MASK_SIZE: case EGL_NATIVE_VISUAL_ID:
    case EGL_NATIVE_VISUAL_TYPE: case EGL_MAX_PBUFFER_WIDTH: case EGL_MAX_PBUFFER_HEIGHT:
    case EGL_MAX_PBUFFER_PIXELS: *value=0; break;
    default: return 0;
    }
    return 1;
}
static EGLBoolean egl_config_attribute(EGLDisplay display, EGLConfig config, EGLint key, EGLint* value) {
    if (!config_valid(display,config)) return EGL_FALSE;
    if (!value) return fail(EGL_BAD_PARAMETER);
    EGLint found;
    if (!attribute(key,&found)) return fail(EGL_BAD_ATTRIBUTE);
    *value=found; return EGL_TRUE;
}
static EGLBoolean egl_choose(EGLDisplay display, const EGLint* list, EGLConfig* configs, EGLint capacity, EGLint* count) {
    if (!display_valid(display,1)) return EGL_FALSE;
    if (!count || capacity<0) return fail(EGL_BAD_PARAMETER);
    int match=1, explicit_api=0;
    EGLint requested_id=EGL_DONT_CARE;
    if (list) for (unsigned i=0;list[i]!=EGL_NONE;i+=2) {
        if (i>=128) return fail(EGL_BAD_ATTRIBUTE);
        EGLint actual, key=list[i], requested=list[i+1];
        if (!attribute(key,&actual)) return fail(EGL_BAD_ATTRIBUTE);
        if (key==EGL_RENDERABLE_TYPE) explicit_api=1;
        if (key==EGL_CONFIG_ID) requested_id=requested;
        if (requested==EGL_DONT_CARE) continue;
        if (key==EGL_SURFACE_TYPE || key==EGL_RENDERABLE_TYPE || key==EGL_CONFORMANT) {
            if ((actual & requested)!=requested) match=0;
        } else if (key==EGL_RED_SIZE || key==EGL_GREEN_SIZE || key==EGL_BLUE_SIZE ||
                   key==EGL_ALPHA_SIZE || key==EGL_BUFFER_SIZE || key==EGL_DEPTH_SIZE ||
                   key==EGL_STENCIL_SIZE || key==EGL_SAMPLE_BUFFERS || key==EGL_SAMPLES ||
                   key==EGL_LUMINANCE_SIZE || key==EGL_ALPHA_MASK_SIZE) {
            if (requested<0) return fail(EGL_BAD_ATTRIBUTE);
            if (actual<requested) match=0;
        } else if (actual!=requested) match=0;
    }
    /* EGL defaults to ES1; this backend only has the bounded ES2 translator. */
    if (!explicit_api) match=0;
    if (requested_id!=EGL_DONT_CARE) match=requested_id==1;
    *count = configs && !capacity ? 0 : match;
    if (configs && capacity && match) configs[0]=&config_token;
    return EGL_TRUE;
}
static EGLContext egl_create_context(EGLDisplay display, EGLConfig config, EGLContext share, const EGLint* list) {
    if (!config_valid(display,config)) return NULL;
    if (share) { fail(EGL_BAD_MATCH); return NULL; }
    EGLint version=1;
    if (list) for(unsigned i=0;list[i]!=EGL_NONE;i+=2) {
        if (i>=128 || list[i]!=EGL_CONTEXT_CLIENT_VERSION) { fail(EGL_BAD_ATTRIBUTE); return NULL; }
        version=list[i+1];
    }
    if (version!=2) { fail(EGL_BAD_MATCH); return NULL; }
    if (context_handle) { fail(EGL_BAD_ALLOC); return NULL; }
    context_handle=(void*)(++serial); return context_handle;
}
static EGLSurface egl_window(EGLDisplay display, EGLConfig config, void* native, const EGLint* list) {
    if (!config_valid(display,config)) return NULL;
    if (native!=native_window || !native || cordial_window_owner(native)!=&window_token) { fail(EGL_BAD_NATIVE_WINDOW); return NULL; }
    if (list) for(unsigned i=0;list[i]!=EGL_NONE;i+=2) {
        if(i>=128 || list[i]!=EGL_RENDER_BUFFER) { fail(EGL_BAD_ATTRIBUTE); return NULL; }
        if(list[i+1]!=EGL_BACK_BUFFER) { fail(EGL_BAD_MATCH); return NULL; }
    }
    if(surface_handle) { fail(EGL_BAD_ALLOC); return NULL; }
    if(!cordial_window_acquire(native_window)){fail(EGL_BAD_NATIVE_WINDOW);return NULL;}
    surface_handle=(void*)(++serial); return surface_handle;
}
static EGLSurface egl_pbuffer(EGLDisplay display, EGLConfig config, const EGLint* list) {
    (void)list;
    if(config_valid(display,config)) fail(EGL_BAD_MATCH);
    return NULL;
}
static EGLBoolean egl_make_current(EGLDisplay display, EGLSurface draw, EGLSurface read, EGLContext context) {
    if(!display_valid(display,0)) return EGL_FALSE;
    if(!context && !draw && !read) {
        if(backend && cordial_gl_bind(0)) return fail(EGL_BAD_ACCESS);
        bound=0; return collect() ? EGL_TRUE : EGL_FALSE;
    }
    if(!initialized) return fail(EGL_NOT_INITIALIZED);
    if(!context || context!=context_handle || dead_context) return fail(EGL_BAD_CONTEXT);
    if(!draw || draw!=surface_handle || read!=draw || dead_surface) return fail(EGL_BAD_SURFACE);
    if(cordial_gl_bind(1)) return fail(EGL_BAD_ACCESS);
    bound=1;
    cordial_gl_loading_bound();
    return EGL_TRUE;
}
static EGLContext egl_current(void) {
    return attached && scePthreadSelf()==__atomic_load_n(&owner,__ATOMIC_ACQUIRE) && bound ? context_handle : NULL;
}
static EGLBoolean egl_destroy_context(EGLDisplay display, EGLContext context) {
    if(!display_valid(display,1)) return EGL_FALSE;
    if(!context || context!=context_handle || dead_context) return fail(EGL_BAD_CONTEXT);
    dead_context=1; return collect() ? EGL_TRUE : EGL_FALSE;
}
static EGLBoolean egl_destroy_surface(EGLDisplay display, EGLSurface surface) {
    if(!display_valid(display,1)) return EGL_FALSE;
    if(!surface || surface!=surface_handle || dead_surface) return fail(EGL_BAD_SURFACE);
    dead_surface=1; return collect() ? EGL_TRUE : EGL_FALSE;
}
static EGLBoolean egl_surface_query(EGLDisplay display, EGLSurface surface, EGLint key, EGLint* value) {
    if(!display_valid(display,1)) return EGL_FALSE;
    if(!surface || surface!=surface_handle || dead_surface) return fail(EGL_BAD_SURFACE);
    if(!value) return fail(EGL_BAD_PARAMETER);
    switch(key) {
    case EGL_WIDTH: *value=cordial_window_width(native_window); break;
    case EGL_HEIGHT: *value=cordial_window_height(native_window); break;
    case EGL_CONFIG_ID: *value=1; break;
    case EGL_RENDER_BUFFER: *value=EGL_BACK_BUFFER; break;
    case EGL_SWAP_BEHAVIOR: *value=EGL_BUFFER_DESTROYED; break;
    default: return fail(EGL_BAD_ATTRIBUTE);
    }
    return EGL_TRUE;
}
static EGLBoolean egl_swap(EGLDisplay display, EGLSurface surface) {
    if(!display_valid(display,1)) return EGL_FALSE;
    if(!surface || surface!=surface_handle) return fail(EGL_BAD_SURFACE);
    if(!bound) return fail(EGL_BAD_SURFACE);
    cordial_gl_loading_bound();
    unsigned before=cordial_gl_present_count();
    if(cordial_gl_present()) return fail(EGL_BAD_SURFACE);
    __atomic_fetch_add(&presentations,cordial_gl_present_count()-before,__ATOMIC_RELAXED);
    return EGL_TRUE;
}
static EGLBoolean egl_interval(EGLDisplay display, EGLint interval) {
    (void)interval; /* FIFO clamps every requested interval to config's [1,1]. */
    if(!display_valid(display,1)) return EGL_FALSE;
    if(!bound) return fail(EGL_BAD_CONTEXT);
    return EGL_TRUE;
}
static EGLBoolean egl_terminate(EGLDisplay display) {
    if(!display_valid(display,0)) return EGL_FALSE;
    initialized=0; dead_context=!!context_handle; dead_surface=!!surface_handle;
    return collect() ? EGL_TRUE : EGL_FALSE;
}
/* Opt-in ABI observations only. Peek at the thread error without consuming it.
 * Never read another thread's backend state on a rejected ownership call. */
extern int* cordial_guest_errno(void) __attribute__((weak));
static void trace_egl(const char* operation, uintptr_t result, void* caller) {
    int saved=errno;int* guest=cordial_guest_errno?cordial_guest_errno():NULL;int guest_saved=guest?*guest:0;
    unsigned sequence=__atomic_fetch_add(&trace_events,1,__ATOMIC_RELAXED);
    if(sequence<4096) {
        int is_owner=attached && scePthreadSelf()==__atomic_load_n(&owner,__ATOMIC_ACQUIRE);
        uintptr_t error=attached?(uintptr_t)scePthreadGetspecific(error_key):EGL_SUCCESS;
        fprintf(stderr,"EGL_EVENT seq=%u op=%s result=0x%llx error=0x%llx owner=%d bound=%d context=%p surface=%p caller=%p\n",
                sequence,operation,(unsigned long long)result,(unsigned long long)(error?error:EGL_SUCCESS),
                is_owner,is_owner?bound:-1,is_owner?context_handle:NULL,is_owner?surface_handle:NULL,caller);
    } else if(sequence==4096)fprintf(stderr,"EGL_EVENT limit reached\n");
    if(guest)*guest=guest_saved;errno=saved;
}
#define TRACE_EGL(type, function, args, call) \
    static type traced_##function args { type result=function call; \
        trace_egl(#function,(uintptr_t)result,__builtin_return_address(0));return result; }
TRACE_EGL(EGLDisplay,egl_display,(void* n),(n))
TRACE_EGL(EGLBoolean,egl_initialize,(EGLDisplay d,EGLint* a,EGLint* b),(d,a,b))
TRACE_EGL(EGLContext,egl_create_context,(EGLDisplay d,EGLConfig c,EGLContext s,const EGLint* a),(d,c,s,a))
TRACE_EGL(EGLSurface,egl_window,(EGLDisplay d,EGLConfig c,void* w,const EGLint* a),(d,c,w,a))
TRACE_EGL(EGLBoolean,egl_make_current,(EGLDisplay d,EGLSurface a,EGLSurface b,EGLContext c),(d,a,b,c))
TRACE_EGL(EGLBoolean,egl_destroy_context,(EGLDisplay d,EGLContext c),(d,c))
TRACE_EGL(EGLBoolean,egl_destroy_surface,(EGLDisplay d,EGLSurface s),(d,s))
TRACE_EGL(EGLBoolean,egl_terminate,(EGLDisplay d),(d))
#undef TRACE_EGL
void* cordial_egl_proc(const char* name) {
    if(!name) return NULL;
#define ENTRY(symbol, function) if(!strcmp(name,#symbol)) return (void*)(function)
    ENTRY(eglGetDisplay,trace_enabled?traced_egl_display:egl_display); ENTRY(eglGetError,egl_error);
    ENTRY(eglInitialize,trace_enabled?traced_egl_initialize:egl_initialize); ENTRY(eglChooseConfig,egl_choose);
    ENTRY(eglGetConfigAttrib,egl_config_attribute); ENTRY(eglCreateContext,trace_enabled?traced_egl_create_context:egl_create_context);
    ENTRY(eglCreateWindowSurface,trace_enabled?traced_egl_window:egl_window); ENTRY(eglCreatePbufferSurface,egl_pbuffer);
    ENTRY(eglMakeCurrent,trace_enabled?traced_egl_make_current:egl_make_current); ENTRY(eglGetCurrentContext,egl_current);
    ENTRY(eglDestroyContext,trace_enabled?traced_egl_destroy_context:egl_destroy_context); ENTRY(eglDestroySurface,trace_enabled?traced_egl_destroy_surface:egl_destroy_surface);
    ENTRY(eglQuerySurface,egl_surface_query); ENTRY(eglSwapBuffers,egl_swap);
    ENTRY(eglSwapInterval,egl_interval); ENTRY(eglTerminate,trace_enabled?traced_egl_terminate:egl_terminate);
    ENTRY(eglGetProcAddress,cordial_egl_proc);
#undef ENTRY
    return cordial_gl_proc(name);
}
