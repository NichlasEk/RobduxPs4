#ifndef PS4GL_PROFILE_H
#define PS4GL_PROFILE_H
#include <stdint.h>
#if defined(__ORBIS__) || defined(CORDIAL_ORBIS)
#include <orbis/libkernel.h>
#else
#include <time.h>
#endif
enum { PS4GL_TIME_DRAW, PS4GL_TIME_PACK, PS4GL_TIME_UNIFORMS,
       PS4GL_TIME_BEGIN, PS4GL_TIME_SUBMIT, PS4GL_TIME_WAIT,
       PS4GL_TIME_PRESENT, PS4GL_TIME_RETIRE, PS4GL_TIME_READBACK, PS4GL_TIME_GL,
       PS4GL_TIME_TEXTURE_LOOKUP, PS4GL_TIME_TEXTURE, PS4GL_TIME_TEXTURE_WAIT,
       PS4GL_TIME_DESCRIPTOR_ALLOC, PS4GL_TIME_UNIFORM_UPLOAD,
       PS4GL_TIME_RETIRE_CACHE, PS4GL_TIME_RETIRE_DESCRIPTORS, PS4GL_TIME_RETIRE_TEXTURES,
       PS4GL_TIME_RETIRE_RECORDS, PS4GL_TIME_RETIRE_PAGES, PS4GL_TIME_RETIRE_TARGETS, PS4GL_TIME_UPLOAD_PROBE,
       PS4GL_TIME_ACQUIRE, PS4GL_TIME_ACQUIRE_WAIT, PS4GL_TIME_COMMAND_END,
       PS4GL_TIME_QUEUE_SUBMIT, PS4GL_TIME_QUERY_COMPLETE,
       PS4GL_TIME_PRESENT_SUBMIT, PS4GL_TIME_QUEUE_PRESENT, PS4GL_TIME_BUFFER_MAP, PS4GL_TIME_BUFFER_UNMAP, PS4GL_TIME_PACK_INVALIDATION, PS4GL_TIME_TEXTURE_PERSISTENT_LOOKUP, PS4GL_TIME_TEXTURE_FRAME_LOOKUP, PS4GL_TIME_FLIP_SUBMIT, PS4GL_TIME_FLIP_EVENT_WAIT, PS4GL_TIME_FLIP_STATUS, PS4GL_TIME_FLIP_TO_COMPLETE, PS4GL_TIME_FLIP_WAKEUP, PS4GL_TIME_API_DRAW, PS4GL_TIME_API_BUFFER, PS4GL_TIME_API_UNIFORM, PS4GL_TIME_API_TEXTURE, PS4GL_TIME_API_SYNC, PS4GL_TIME_API_OTHER, PS4GL_TIME_PACK_LOOKUP, PS4GL_TIME_PACK_ALLOCATE, PS4GL_TIME_PACK_EXECUTE, PS4GL_TIME_PACK_COPY, PS4GL_TIME_PACK_BIND, PS4GL_TIME_PACK_PREFIX, PS4GL_TIME_PACK_EXACT, PS4GL_TIME_PACK_CONSTANT, PS4GL_TIME_PACK_CONVERT, PS4GL_TIME_PACK_FLOAT, PS4GL_TIME_PACK_NARROW_NORM, PS4GL_TIME_PACK_NARROW_SCALED, PS4GL_TIME_PACK_NARROW_INTEGER, PS4GL_TIME_PACK_WIDE_NORM, PS4GL_TIME_PACK_WIDE_SCALED, PS4GL_TIME_PACK_WIDE_INTEGER, PS4GL_TIME_PACK_DIVISOR, PS4GL_TIME_UNIFORM_PREFLIGHT, PS4GL_TIME_UNIFORM_SOURCES, PS4GL_TIME_UNIFORM_LAYOUT, PS4GL_TIME_UNIFORM_PACK, PS4GL_TIME_DESCRIPTOR_WRITE, PS4GL_TIME_DESCRIPTOR_BIND, PS4GL_TIME_UNIFORM_RESERVE, PS4GL_TIME_UNIFORM_COPY, PS4GL_TIME_TEXTURE_DECODE, PS4GL_TIME_COUNT };
typedef struct { unsigned enabled,suppress_api_time,detail_pack,detail_uniform,frame_boundaries; uint64_t us[PS4GL_TIME_COUNT],calls[PS4GL_TIME_COUNT]; } PS4GLTiming;
static inline uint64_t ps4glProfileClock(void){
#if defined(__ORBIS__) || defined(CORDIAL_ORBIS)
  return sceKernelGetProcessTime();
#else
  struct timespec now;clock_gettime(CLOCK_MONOTONIC,&now);
  return (uint64_t)now.tv_sec*1000000u+now.tv_nsec/1000u;
#endif
}
typedef struct { PS4GLTiming* timing; unsigned phase; uint64_t start; unsigned group; } PS4GLTimingScope;
/* Keep the runtime sampler independent of per-draw clocks and upload probes.
 * All of these scopes belong to the frame owner. Some include other scopes. */
static inline int ps4glFrameBoundaryPhase(unsigned phase){
  switch(phase){
  case PS4GL_TIME_BEGIN: case PS4GL_TIME_ACQUIRE: case PS4GL_TIME_ACQUIRE_WAIT:
  case PS4GL_TIME_SUBMIT: case PS4GL_TIME_COMMAND_END: case PS4GL_TIME_QUEUE_SUBMIT:
  case PS4GL_TIME_WAIT: case PS4GL_TIME_PRESENT: case PS4GL_TIME_QUEUE_PRESENT:
  case PS4GL_TIME_RETIRE: return 1;
  default: return 0;
  }
}
/* Detailed clocks are independently opt-in so their own cost can be controlled. */
static inline PS4GLTimingScope ps4glProfileStart(PS4GLTiming* t,unsigned phase){
  int enabled=t && ((ps4glFrameBoundaryPhase(phase) && t->frame_boundaries) ||
      (t->enabled && (phase==PS4GL_TIME_TEXTURE_DECODE || phase<PS4GL_TIME_PACK_LOOKUP ||
         (phase<PS4GL_TIME_UNIFORM_PREFLIGHT?t->detail_pack:t->detail_uniform))));
  PS4GLTimingScope s={enabled?t:0,phase,0,PS4GL_TIME_COUNT};
  /* API wrappers may dominate a syscall-heavy diagnostic run. Keep call
   * counts while allowing the two per-call clock reads to be measured away. */
  if(s.timing && phase==PS4GL_TIME_GL && t->suppress_api_time){++t->calls[phase];s.timing=0;}
  if(s.timing)s.start=ps4glProfileClock();return s;
}
/* Attribute the same API interval twice; no extra clock reads. Groups partition
 * the inclusive GL total, not CPU time: sync and draw can contain waits. */
static inline PS4GLTimingScope ps4glProfileApiStart(PS4GLTiming* t,unsigned group){
  PS4GLTimingScope s=ps4glProfileStart(t,PS4GL_TIME_GL);
  if(s.timing)s.group=group;
  else if(t && t->enabled && t->suppress_api_time)++t->calls[group];
  return s;
}
static inline void ps4glProfileEnd(PS4GLTimingScope* s){
  if(s->timing){uint64_t elapsed=ps4glProfileClock()-s->start;s->timing->us[s->phase]+=elapsed;++s->timing->calls[s->phase];
    if(s->group<PS4GL_TIME_COUNT){s->timing->us[s->group]+=elapsed;++s->timing->calls[s->group];}}
}
// Context owner only. Inclusive wall times; nested phases must not be summed.
#define PS4GL_PROFILE_API(t,g) PS4GLTimingScope ps4gl_timing_scope __attribute__((cleanup(ps4glProfileEnd)))=ps4glProfileApiStart((t),(g))
#define PS4GL_PROFILE(t,p) PS4GLTimingScope ps4gl_timing_scope __attribute__((cleanup(ps4glProfileEnd)))=ps4glProfileStart((t),(p))
#endif
