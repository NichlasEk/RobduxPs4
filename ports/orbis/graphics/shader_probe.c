#include "ps4gl-glsl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char* vertex =
    "#version 100\nattribute vec3 position; attribute vec2 texcoord;\n"
    "uniform mat4 transform; varying vec2 uv;\n"
    "void main(){uv=texcoord;gl_Position=transform*vec4(position,1.0);}\n";
static const char* fragment =
    "#version 100\nprecision mediump float; varying vec2 uv;\n"
    "uniform sampler2D image; uniform vec4 tint;\n"
    "void main(){gl_FragColor=texture2D(image,uv)*tint;}\n";
static int valid(uint32_t* words, size_t size) {
    return words && size >= 20 && !(size % 4) && words[0] == 0x07230203 && words[3] > 0;
}
static int bound_locations(const uint32_t* words, size_t bytes) {
    unsigned seen = 0;
    for (size_t i = 5; i < bytes / 4;) {
        unsigned count = words[i] >> 16, opcode = words[i] & 65535;
        if (!count || count > bytes / 4 - i) return 0;
        // OpDecorate / Location: retain the explicit API attribute bindings.
        if (opcode == 71 && count == 4 && words[i + 2] == 30) {
            if (words[i + 3] == 3) seen |= 1;
            if (words[i + 3] == 7) seen |= 2;
        }
        i += count;
    }
    return seen == 3;
}
int main(int argc, char** argv) {
    FILE* out = stdout;
#ifdef CORDIAL_ORBIS
    out = fopen("/data/cordial-shader-probe.log", "w");
    if (!out) return 1;
#endif
    setvbuf(out, NULL, _IONBF, 0);
    for (int round = 0; round < 2; ++round) {
        if (!ps4glGLSLInitialize()) return 1;
        uint32_t *vs = NULL, *fs = NULL; size_t vb = 0, fb = 0; char log[4096];
        PS4GLAttributeBinding bindings[2] = {{"position", 3}, {"texcoord", 7}};
        if (!ps4glLinkLegacyGLSL(vertex, fragment, bindings, 2, &vs, &vb, &fs, &fb, log, sizeof(log)) || !valid(vs, vb) || !valid(fs, fb) || !bound_locations(vs, vb)) {
            fprintf(out, "FAIL GLES100 shader pair: %s\n", log); return 1;
        }
        if (argc > 1 && round == 0) {
            char path[4096];
            snprintf(path, sizeof(path), "%s.vert.spv", argv[1]); FILE* f = fopen(path, "wb");
            if (!f || fwrite(vs, 1, vb, f) != vb || fclose(f)) return 1;
            snprintf(path, sizeof(path), "%s.frag.spv", argv[1]); f = fopen(path, "wb");
            if (!f || fwrite(fs, 1, fb, f) != fb || fclose(f)) return 1;
        }
        fprintf(out, "PASS GLES100 runtime compile/link round=%d vertex=%zu fragment=%zu\n", round, vb, fb);
        free(vs); free(fs); vs = fs = NULL; vb = fb = 0;
        if (ps4glCompileLegacyGLSL(1, "#version 100\nthis is invalid", &fs, &fb, log, sizeof(log)) || fs || fb || !log[0]) return 1;
        const char* incompatible = "#version 100\nprecision mediump float; varying vec3 uv; void main(){gl_FragColor=vec4(uv,1.0);}";
        if (ps4glLinkLegacyGLSL(vertex, incompatible, bindings, 2, &vs, &vb, &fs, &fb, log, sizeof(log)) || vs || fs || vb || fb || !log[0]) return 1;
        ps4glGLSLFinalize();
    }
    fprintf(out, "PASS reused PS4 GLSL compiler/GLES100/link errors/reinitialization; GPU not tested\n");
    if (out != stdout) fclose(out);
    return 0;
}
