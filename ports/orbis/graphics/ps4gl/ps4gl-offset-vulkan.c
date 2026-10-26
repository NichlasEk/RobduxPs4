#include "ps4gl.h"
#include "vk_ps4_internal.h"
#include <pm4/sid.h>
#include <pm4/amdgfxregs.h>
/* The donor stores rasterisation state but does not emit polygon-offset enable.
 * Its bias command also expects GCN slope units (sixteenths of a pixel).
 * All current native depth attachments are D32 float. */
int ps4glNativePolygonOffset(PS4GLContext* ctx,int enable){
 VkPs4CommandBuffer* native=(VkPs4CommandBuffer*)ctx->command;
 GnmCommandBuffer* cmd=&native->gnm_cmd;
 if(cmd->endptr-cmd->cmdptr<24 && cmd->callback.func)cmd->callback.func(cmd,24,cmd->callback.userdata);
 if(cmd->endptr-cmd->cmdptr<24)return 0;
 GnmPrimitiveSetup setup={.cullmode=GNM_CULL_NONE,.frontmode=GNM_FILL_SOLID,.backmode=GNM_FILL_SOLID,
   .frontoffsetmode=enable,.backoffsetmode=enable,.vertexwindowoffsetenable=true};
 sceGnmDrawCmdSetPrimitiveSetup(cmd,&setup);
 if(enable){
  *cmd->cmdptr++=PKT3(PKT3_SET_CONTEXT_REG,1,0);
  *cmd->cmdptr++=(R_028B78_PA_SU_POLY_OFFSET_DB_FMT_CNTL-SI_CONTEXT_REG_OFFSET)/4;
  *cmd->cmdptr++=S_028B78_POLY_OFFSET_NEG_NUM_DB_BITS(-23)|S_028B78_POLY_OFFSET_DB_IS_FLOAT_FMT(1);
  vkCmdSetDepthBias(ctx->command,ctx->polygon_offset_units,0,ctx->polygon_offset_factor*16.f);
 }
 return 1;
}
