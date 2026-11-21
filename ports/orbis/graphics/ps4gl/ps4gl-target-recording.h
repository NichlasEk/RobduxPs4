#ifndef PS4GL_TARGET_RECORDING_H
#define PS4GL_TARGET_RECORDING_H
#include "ps4gl.h"
/* Slots are stable until the last recording drops its pin. These helpers do
 * not wait; the frame owner must prove completion before releasing a bundle. */
static inline void pin_target_slot(uint32_t* bits,unsigned* refs,unsigned slot){
  uint32_t bit=UINT32_C(1)<<(slot%32);
  if(!(bits[slot/32]&bit)){bits[slot/32]|=bit;++refs[slot];}
}
static inline void pin_render_target(PS4GLContext* c,unsigned id){
  if(id && id<=PS4GL_MAX_TARGETS)pin_target_slot(c->recording.target_pins,c->target_refs,id-1);
}
static inline void pin_depth_store(PS4GLContext* c,unsigned id){
  if(id && id<=PS4GL_MAX_DEPTH_STORES)pin_target_slot(c->recording.depth_pins,c->depth_refs,id-1);
}
static inline void pin_attachment_target(PS4GLContext* c,unsigned slot){
  if(slot>=PS4GL_MAX_ATTACHMENT_TARGETS)return;
  pin_target_slot(c->recording.attachment_pins,c->attachment_refs,slot);
  pin_render_target(c,c->attachment_targets[slot].color);
  for(unsigned i=0;i<PS4GL_MAX_DRAW_BUFFERS-1;++i)pin_render_target(c,c->attachment_targets[slot].extra_colors[i]);
  pin_depth_store(c,c->attachment_targets[slot].depth);
}
static inline void release_target_slots(uint32_t* bits,unsigned* refs,unsigned words){
  for(unsigned word=0;word<words;++word){
    uint32_t pending=bits[word];
    while(pending){unsigned slot=word*32+(unsigned)__builtin_ctz(pending);
      if(refs[slot])--refs[slot];pending&=pending-1;
    }
    bits[word]=0;
  }
}
static inline void complete_target_recording(PS4GLContext* c,PS4GLRecordingResources* r){
  release_target_slots(r->attachment_pins,c->attachment_refs,PS4GL_MAX_ATTACHMENT_TARGETS/32);
  release_target_slots(r->depth_pins,c->depth_refs,PS4GL_MAX_DEPTH_STORES/32);
  release_target_slots(r->target_pins,c->target_refs,PS4GL_MAX_TARGETS/32);
}
#endif
