#include "gl_bridge.h"
#include "egl_abi.h"
#include "../runtime/providers.h"
namespace cordial {
Symbols gl_symbols() {
    Symbols symbols;
#define GL_SYMBOL(name) if (void* p = cordial_gl_proc(#name)) symbols.emplace(#name,p);
#include "gl_exports.inc"
#undef GL_SYMBOL
    return symbols;
}
}
namespace cordial {
Symbols egl_symbols() {
    Symbols symbols;
#define EGL_SYMBOL(name) if(void* p=cordial_egl_proc(#name)) symbols.emplace(#name,p);
#include "egl_exports.inc"
#undef EGL_SYMBOL
    return symbols;
}
}
