#include "ps4gl-glsl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ps4gl/ps4gl-stage-interface.h"
static int mrt_compile_test(FILE* out){
 const char* source="#version 300 es\nprecision highp float;layout(location=0) out vec4 a;layout(location=1) out vec2 b;layout(location=3) out vec4 c;void main(){a=vec4(1,0,0,1);b=vec2(0,1);c=vec4(0,0,1,1);}";
 uint32_t* words=NULL;size_t bytes=0;char log[4096];unsigned locations[16]={0};
 if(!ps4glCompileLegacyGLSL(1,source,&words,&bytes,log,sizeof(log))){fprintf(out,"FAIL MRT compiler: %s\n",log);return 0;}
 int preserved=stage_locations(words,bytes,3,locations)&&locations[0]==4&&locations[1]==2&&!locations[2]&&locations[3]==4;
 free(words);if(!preserved)return 0;
 const char* bad[]={
  "#version 300 es\nprecision highp float;layout(location=0) out vec4 a;layout(location=0) out vec4 b;void main(){a=vec4(1);b=vec4(0);}",
  "#version 300 es\nprecision highp float;out vec4 a;layout(location=1) out vec4 b;void main(){a=vec4(1);b=vec4(0);}",
  "#version 300 es\nprecision highp float;layout(location=4) out vec4 a;void main(){a=vec4(1);}"
 };
 for(unsigned i=0;i<3;++i){words=NULL;bytes=0;if(ps4glCompileLegacyGLSL(1,bad[i],&words,&bytes,log,sizeof(log))||words||bytes||!log[0])return 0;}
 fprintf(out,"PASS MRT source translation: distinct locations, sparse output, vec2 width and invalid interfaces\n");return 1;
}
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
static int modern_test(FILE* out,const char* prefix){
 const char* v="#version 300 es\nprecision highp float;precision highp int;layout(location=3) in vec2 position;layout(location=7) in uvec4 value;out vec4 color;vec2 move(in vec2 p){return p;}void main(){gl_Position=vec4(move(position),0,1);color=vec4(float(value.x+uint(gl_InstanceID)+uint(gl_VertexID)));}";
 const char* f="#version 300 es\nprecision highp float;in vec4 color;layout(location=0) out vec4 result;void main(){result=color;}";
 const char* bad[]={
  "#version 300 es\nprecision highp float;in vec3 color;out vec4 result;void main(){result=vec4(color,1);}",
  "#version 300 es\nprecision highp float;in vec4 missing;out vec4 result;void main(){result=missing;}",
  "#version 300 es\nprecision highp float;in vec4 color;layout(location=4) out vec4 result;void main(){result=color;}",
  "#version 300 es\nprecision highp float;flat in vec4 color;out vec4 result;void main(){result=color;}",
  "#version 300 es\nprecision highp float;in vec4 color;uniform Block{vec4 x;} block;out vec4 result;void main(){result=color+block.x;}",
  "#version 100\nprecision mediump float;varying vec4 color;void main(){gl_FragColor=color;}"
 };
 PS4GLAttributeBinding bindings[2]={{"position",0},{"value",1}};
 uint32_t *vs=NULL,*fs=NULL;size_t vb=0,fb=0;char log[4096];
 if(!ps4glLinkLegacyGLSL(v,f,bindings,2,&vs,&vb,&fs,&fb,log,sizeof(log))||!bound_locations(vs,vb)){
  fprintf(out,"FAIL ES300 link/explicit locations: %s\n",log);return 0;
 }
 if(prefix){char path[4096];snprintf(path,sizeof(path),"%s.es300.vert.spv",prefix);FILE* file=fopen(path,"wb");if(!file||fwrite(vs,1,vb,file)!=vb||fclose(file))return 0;
  snprintf(path,sizeof(path),"%s.es300.frag.spv",prefix);file=fopen(path,"wb");if(!file||fwrite(fs,1,fb,file)!=fb||fclose(file))return 0;}
 free(vs);free(fs);
 for(unsigned i=0;i<sizeof(bad)/sizeof(bad[0]);++i){
  vs=fs=NULL;vb=fb=0;
  if(ps4glLinkLegacyGLSL(v,bad[i],bindings,2,&vs,&vb,&fs,&fb,log,sizeof(log))||vs||fs||vb||fb||!log[0]){
   fprintf(out,"FAIL ES300 rejection case=%u\n",i);return 0;
  }
 }
 fprintf(out,"PASS ES300 integer inputs/explicit locations/builtins/function parameters/link rejection\n");return 1;
}
static int block_test(FILE* out,const char* prefix){
 const char* vs="#version 300 es\nprecision highp float;layout(location=0) in vec2 position;layout(std140) uniform Params{mat4 transform;vec4 tint[2];} params;void main(){gl_Position=params.transform*vec4(position,0,1);}";
 const char* fs="#version 300 es\nprecision highp float;layout(std140) uniform Params{mat4 transform;vec4 tint[2];} params;out vec4 color;void main(){color=params.tint[1];}";
 const char* bad[]={
 "#version 300 es\nprecision highp float;layout(std140) uniform Params{mat4 transform;vec4 tint[3];} params;out vec4 color;void main(){color=params.tint[1];}",
 "#version 300 es\nprecision highp float;layout(std140) uniform Params{vec4 transform;vec4 tint[2];} params;out vec4 color;void main(){color=params.tint[1];}",
 "#version 300 es\nprecision highp float;layout(shared) uniform Params{mat4 transform;vec4 tint[2];} params;out vec4 color;void main(){color=params.tint[1];}",
 "#version 300 es\nprecision highp float;layout(std140) uniform Unsupported{mat3 tint;} params;out vec4 color;void main(){color=vec4(params.tint[0],1);}",
 "#version 300 es\nprecision highp float;layout(std140,row_major) uniform Params{mat4 transform;vec4 tint[2];} params;out vec4 color;void main(){color=params.tint[1];}"
 };
 uint32_t *v=NULL,*f=NULL;size_t vb=0,fb=0;char log[4096];
 if(!ps4glLinkLegacyGLSL(vs,fs,NULL,0,&v,&vb,&f,&fb,log,sizeof(log))){fprintf(out,"FAIL UBO pair: %s\n",log);return 0;}
 if(prefix){char path[4096];snprintf(path,sizeof(path),"%s.ubo.vert.spv",prefix);FILE* file=fopen(path,"wb");if(!file||fwrite(v,1,vb,file)!=vb||fclose(file))return 0;
  snprintf(path,sizeof(path),"%s.ubo.frag.spv",prefix);file=fopen(path,"wb");if(!file||fwrite(f,1,fb,file)!=fb||fclose(file))return 0;}
 free(v);free(f);
 for(unsigned i=0;i<sizeof(bad)/sizeof(bad[0]);++i){v=f=NULL;vb=fb=0;
  if(ps4glLinkLegacyGLSL(vs,bad[i],NULL,0,&v,&vb,&f,&fb,log,sizeof(log))||v||f||vb||fb||!log[0]){fprintf(out,"FAIL UBO rejection case=%u\n",i);return 0;}
 }
 const char* typed_v="#version 300 es\nprecision highp float;precision highp int;layout(std140) uniform Types{highp vec3 v;float f;ivec2 s;uvec2 u;uint a[2];} t;void main(){gl_Position=vec4(t.v*t.f,1);}";
 const char* typed_f="#version 300 es\nprecision highp float;precision highp int;layout(std140) uniform Types{highp vec3 v;float f;ivec2 s;uvec2 u;uint a[2];} t;out vec4 color;void main(){color=vec4(t.v*t.f,float(t.u.x+t.a[1]+uint(t.s.x)));}";
 v=f=NULL;vb=fb=0;
 if(!ps4glLinkLegacyGLSL(typed_v,typed_f,NULL,0,&v,&vb,&f,&fb,log,sizeof(log))){fprintf(out,"FAIL typed UBO pair: %s\n",log);return 0;}
 if(prefix){char path[4096];snprintf(path,sizeof(path),"%s.types.vert.spv",prefix);FILE* file=fopen(path,"wb");if(!file||fwrite(v,1,vb,file)!=vb||fclose(file))return 0;
  snprintf(path,sizeof(path),"%s.types.frag.spv",prefix);file=fopen(path,"wb");if(!file||fwrite(f,1,fb,file)!=fb||fclose(file))return 0;}
 free(v);free(f);v=f=NULL;vb=fb=0;
 char mismatch[1024];strcpy(mismatch,typed_f);char *kind=strstr(mismatch,"uvec2 u");if(!kind)return 0;*kind='i';
 if(ps4glLinkLegacyGLSL(typed_v,mismatch,NULL,0,&v,&vb,&f,&fb,log,sizeof(log))||v||f||vb||fb||!log[0]){fprintf(out,"FAIL typed UBO signedness mismatch\n");return 0;}
 fprintf(out,"PASS UBO std140 shared block/matrix/array/layout rejection\n");return 1;
}
static int high_attribute_test(FILE* out){
 const char* v="#version 300 es\nprecision highp float;layout(location=10) in vec2 position;layout(location=15) in vec4 tint;out vec4 color;void main(){gl_Position=vec4(position,0,1);color=tint;}";
 const char* f="#version 300 es\nprecision highp float;in vec4 color;out vec4 result;void main(){result=color;}";
 uint32_t *vs=NULL,*fs=NULL;size_t vb=0,fb=0;char log[4096];
 if(!ps4glLinkLegacyGLSL(v,f,NULL,0,&vs,&vb,&fs,&fb,log,sizeof(log))){fprintf(out,"FAIL high attributes: %s\n",log);return 0;}
 unsigned seen=0;
 for(size_t i=5;i<vb/4;i+=vs[i]>>16)if((vs[i]&65535)==71&&(vs[i]>>16)==4&&vs[i+2]==30){if(vs[i+3]==10)seen|=1;if(vs[i+3]==15)seen|=2;}
 free(vs);free(fs);if(seen!=3)return 0;
 char bad[512];strcpy(bad,v);char* last=strstr(bad,"location=15");last[10]='6';
 if(ps4glLinkLegacyGLSL(bad,f,NULL,0,&vs,&vb,&fs,&fb,log,sizeof(log))||vs||fs||vb||fb)return 0;
 fprintf(out,"PASS attributes 10/15 retained; location 16 rejected\n");return 1;
}
/* Independent fixtures: no captured client source belongs in the repository. */
static int unused_struct_test(FILE* out) {
    const char* sources[] = {
        "#version 300 es\nprecision highp float;struct Unused {mat4 a[2];vec4 b,c,d,e,f,g,h,i,j,k,l,m,n,o,p,q,r;};out vec4 color;void main(){color=vec4(1);}",
        "#version 300 es\nprecision highp float;struct Used {vec4 a[2];};uniform Used value;out vec4 color;void main(){color=value.a[0];}",
        "#version 300 es\nprecision highp float;struct Invalid {missing_type a;};out vec4 color;void main(){color=vec4(1);}",
        "#version 300 es\nprecision highp float;struct Used {vec4 a;};uniform Used value;out vec4 color;void main(){color=value.a;}",
        "#version 300 es\nprecision highp float;layout(std140) uniform Large {vec4 values[512];};out vec4 color;void main(){color=values[511];}",
        "#version 300 es\nprecision highp float;layout(std140) uniform TooLarge {vec4 values[513];};out vec4 color;void main(){color=values[512];}"
    };
    const int expected[] = {1,0,0,1,1,0};
    for (unsigned i=0;i<sizeof(expected)/sizeof(expected[0]);++i) {
        uint32_t* words=NULL;size_t bytes=0;char log[4096];
        int ok=ps4glCompileLegacyGLSL(1,sources[i],&words,&bytes,log,sizeof(log));
        int correct=ok==expected[i] && (ok?valid(words,bytes):!words&&!bytes&&log[0]);
        free(words);
        if(!correct){fprintf(out,"FAIL unused struct case=%u: %s\n",i,log);return 0;}
    }
    fprintf(out,"PASS unused struct elimination/original validation/used struct bounds\n");return 1;
}
static int compile_file(const char* stage,const char* path) {
    int fragment;
    if(!strcmp(stage,"fragment"))fragment=1;
    else if(!strcmp(stage,"vertex"))fragment=0;
    else return 2;
    FILE* input=fopen(path,"rb");if(!input)return 2;
    const size_t limit=256u*1024u;
    char* source=malloc(limit+1);if(!source){fclose(input);return 2;}
    size_t size=fread(source,1,limit+1,input);
    int invalid=ferror(input)||!size||size>limit||memchr(source,0,size);
    fclose(input);if(invalid){free(source);return 2;}source[size]=0;
    if(!ps4glGLSLInitialize()){free(source);return 2;}
    uint32_t* words=NULL;size_t bytes=0;char log[4096];
    int ok=ps4glCompileLegacyGLSL(fragment,source,&words,&bytes,log,sizeof(log));
    printf("%s compile-file stage=%s source_bytes=%zu spirv_bytes=%zu: %s\n",ok?"PASS":"FAIL",stage,size,bytes,ok?"compiled":log);
    int result=ok&&valid(words,bytes)?0:1;
    free(words);free(source);ps4glGLSLFinalize();return result;
}
int main(int argc, char** argv) {
    int background=argc==2 && !strcmp(argv[1],"--worker");
    if(background)argc=1;
    if(argc==4&&!strcmp(argv[1],"--compile-file"))return compile_file(argv[2],argv[3]);
    FILE* out = stdout;
#ifdef CORDIAL_ORBIS
    out = fopen("/data/cordial-shader-probe.log", "w");
    if (!out) return 1;
#endif
    setvbuf(out, NULL, _IONBF, 0);
    for (int round = 0; round < 2; ++round) {
        if (!ps4glGLSLInitialize()) return 1;
        if(background && !ps4glGLSLStartWorker(NULL))return 1;
        if(!mrt_compile_test(out))return 1;
        uint32_t *vs = NULL, *fs = NULL; size_t vb = 0, fb = 0; char log[4096];
        if(!ps4glCompileLegacyGLSL(0,vertex,&vs,&vb,log,sizeof(log))||!valid(vs,vb))return 1;
        free(vs);vs=NULL;vb=0;
        if(!ps4glCompileLegacyGLSL(1,fragment,&fs,&fb,log,sizeof(log))||!valid(fs,fb))return 1;
        free(fs);fs=NULL;fb=0;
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
        if(!unused_struct_test(out)||!high_attribute_test(out))return 1;
        if(!modern_test(out,argc>1&&round==0?argv[1]:NULL))return 1;
        if(!block_test(out,argc>1&&round==0?argv[1]:NULL))return 1;
        ps4glGLSLFinalize();
    }
    fprintf(out, "PASS reused PS4 GLSL compiler/GLES100/link errors/reinitialization; GPU not tested\n");
    if (out != stdout) fclose(out);
    return 0;
}
