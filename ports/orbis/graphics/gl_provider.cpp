#include "gl_bridge.h"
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
