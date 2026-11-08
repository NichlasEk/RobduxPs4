#undef NDEBUG
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "ps4gl/ps4gl.h"
#include "ps4gl/ps4gl-native-vertex.h"
static PS4GLContext ctx;static PS4GLProgram p;
int main(void){
 unsigned char source[25001];for(unsigned i=0;i<sizeof(source);++i)source[i]=(unsigned char)i;
 PS4GLBuffer b={.created=1,.data=source,.size=sizeof(source)};
 ctx.attribs[0]=(PS4GLAttrib){.enabled=1,.object=&b,.type=GL_UNSIGNED_BYTE,.normalized=1,.size=4,.stride=5,.offset=1};
 p.components[0]=4;p.input_types[0]=GL_FLOAT;p.vertex_stride=16;ps4glMakeCurrent(&ctx);
 ctx.native_vertex_fetch=1;assert(ps4glNativeVertexFormat(&ctx,&p,0)==VK_FORMAT_R8G8B8A8_UNORM);
 unsigned char out[50];memset(out,0xa5,sizeof(out));assert(ps4glPackVertices(&ctx,&p,3,out+1));
 assert(out[0]==0xa5&&out[49]==0xa5);
 for(unsigned v=0;v<3;++v){assert(!memcmp(out+1+v*16,source+1+v*5,4));for(unsigned j=4;j<16;++j)assert(out[1+v*16+j]==0);}
 ctx.attribs[0].offset=sizeof(source)-2;memset(out,0xa5,sizeof(out));assert(!ps4glPackVertices(&ctx,&p,3,out+1));
 for(unsigned i=0;i<sizeof(out);++i)assert(out[i]==0xa5);ctx.error=0;ctx.attribs[0].offset=1;
 ctx.pack_cache_enabled=1;unsigned char *large=malloc(80000);assert(large);
 assert(ps4glPackVertices(&ctx,&p,5000,large));assert(!memcmp(large,source+1,4));
 ctx.native_vertex_fetch=0;assert(ps4glPackVertices(&ctx,&p,5000,large));float f;memcpy(&f,large,4);assert(f==(float)(1.0/255.0));
 ctx.native_vertex_fetch=1;assert(ps4glPackVertices(&ctx,&p,5000,large));assert(!memcmp(large,source+1,4));
 ps4glClearPackedCache(&ctx);assert(!b.packed_references);free(large);
 p.components[0]=3;p.vertex_stride=12;
 assert(ps4glNativeVertexFormat(&ctx,&p,0)==VK_FORMAT_R8G8B8A8_UNORM);
 memset(out,0xa5,sizeof(out));assert(ps4glPackVertices(&ctx,&p,3,out+1));
 for(unsigned v=0;v<3;++v){assert(!memcmp(out+1+v*12,source+1+v*5,3));for(unsigned j=3;j<12;++j)assert(out[1+v*12+j]==0);}
 assert(out[0]==0xa5&&out[37]==0xa5);p.components[0]=4;p.vertex_stride=16;
 ctx.attribs[0].size=3;assert(ps4glNativeVertexFormat(&ctx,&p,0)==VK_FORMAT_UNDEFINED);
 ctx.attribs[0].size=4;ctx.attribs[0].divisor=1;assert(ps4glNativeVertexFormat(&ctx,&p,0)==VK_FORMAT_UNDEFINED);
 ctx.attribs[0].divisor=0;ctx.attribs[0].normalized=0;assert(ps4glNativeVertexFormat(&ctx,&p,0)==VK_FORMAT_UNDEFINED);
 p.input_types[0]=GL_UNSIGNED_INT;assert(ps4glNativeVertexFormat(&ctx,&p,0)==VK_FORMAT_R8G8B8A8_UINT);
 ctx.attribs[0].enabled=0;assert(ps4glNativeVertexFormat(&ctx,&p,0)==VK_FORMAT_UNDEFINED);
 ctx.attribs[0].enabled=1;ctx.attribs[0].integer=0;ctx.attribs[0].size=3;
 ctx.attribs[0].normalized=0;p.input_types[0]=GL_FLOAT;ctx.timing.enabled=1;
 assert(ps4glPackVertices(&ctx,&p,3,out+1));assert(!ctx.pack_conversion_bytes[2]);
 ctx.timing.detail_pack=1;assert(ps4glPackVertices(&ctx,&p,3,out+1));
 assert(ctx.pack_conversion_bytes[2]==48&&ctx.pack_conversion_missing_rows[2]==3);
 assert(ctx.timing.calls[PS4GL_TIME_PACK_NARROW_SCALED]==1);
 assert(ctx.timing.calls[PS4GL_TIME_PACK_CONVERT]==1);
 puts("PASS native vertex snapshots: raw bytes/padding, bounds/canaries, policy-separated cache and fallback");return 0;
}
