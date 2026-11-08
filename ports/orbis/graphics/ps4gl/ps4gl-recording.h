#ifndef PS4GL_RECORDING_H
#define PS4GL_RECORDING_H
#include "ps4gl.h"
#include <string.h>
/* Transfer handles, never clone ownership. Destination must be zero-initialized
 * or emptied by an earlier transfer. GPU completion is the frame owner's job;
 * this operation neither waits nor retires any resource or persistent cache. */
static inline int ps4glMoveRecordingResources(PS4GLRecordingResources *dst,
                                             PS4GLRecordingResources *src) {
  if(!dst || !src || dst==src || dst->snapshots || dst->snapshot_count ||
     dst->snapshot_capacity || dst->snapshot_bytes || dst->upload_page_count ||
     dst->texture_frame_indexed) return 0;
  for(unsigned i=0;i<PS4GL_GPU_PACKED_SLOTS/32;++i)
    if(dst->gpu_packed_pins[i])return 0;
  for(unsigned i=0;i<PS4GL_TEXTURE_CACHE_SLOTS/32;++i)
    if(dst->texture_cache_pins[i])return 0;
  for(unsigned i=0;i<PS4GL_MAX_TARGETS/32;++i)if(dst->target_pins[i])return 0;
  for(unsigned i=0;i<PS4GL_MAX_DEPTH_STORES/32;++i)if(dst->depth_pins[i])return 0;
  for(unsigned i=0;i<PS4GL_MAX_ATTACHMENT_TARGETS/32;++i)if(dst->attachment_pins[i])return 0;
  for(unsigned i=0;i<PS4GL_MAX_QUERIES/32;++i)if(dst->query_pins[i])return 0;
  *dst=*src;
  memset(src,0,sizeof(*src));
  return 1;
}
#endif
