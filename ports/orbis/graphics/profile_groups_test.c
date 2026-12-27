/* A partition must preserve aggregate timing and the count-only control. */
#undef NDEBUG
#include <assert.h>
#include <time.h>
static unsigned clocks;
static int profile_test_clock(clockid_t id,struct timespec* out){
  (void)id;out->tv_sec=0;out->tv_nsec=++clocks*1000;return 0;
}
#define clock_gettime profile_test_clock
#include "ps4gl/ps4gl-profile.h"
#undef clock_gettime
int main(void){
  PS4GLTiming t={0};
  {PS4GL_PROFILE_API(&t,PS4GL_TIME_API_DRAW);}
  {PS4GL_PROFILE_API(NULL,PS4GL_TIME_API_OTHER);}
  assert(!clocks && !t.calls[PS4GL_TIME_GL]);
  t.enabled=1;
  for(unsigned g=PS4GL_TIME_API_DRAW;g<=PS4GL_TIME_API_OTHER;++g){
    PS4GL_PROFILE_API(&t,g);
  }
  assert(clocks==12 && t.calls[PS4GL_TIME_GL]==6 && t.us[PS4GL_TIME_GL]==6);
  for(unsigned g=PS4GL_TIME_API_DRAW;g<=PS4GL_TIME_API_OTHER;++g)
    assert(t.calls[g]==1 && t.us[g]==1);
  t.suppress_api_time=1;
  {PS4GL_PROFILE_API(&t,PS4GL_TIME_API_SYNC);}
  assert(clocks==12 && t.calls[PS4GL_TIME_GL]==7 && t.calls[PS4GL_TIME_API_SYNC]==2);
  assert(t.us[PS4GL_TIME_GL]==6 && t.us[PS4GL_TIME_API_SYNC]==1);
  {PS4GL_PROFILE(&t,PS4GL_TIME_PACK_LOOKUP);}
  assert(clocks==12);
  t.detail_pack=1;
  {PS4GL_PROFILE(&t,PS4GL_TIME_PACK_LOOKUP);}
  assert(clocks==14 && t.calls[PS4GL_TIME_PACK_LOOKUP]==1);
  assert(t.calls[PS4GL_TIME_GL]==7 && t.us[PS4GL_TIME_GL]==6);
  PS4GLTiming frame={.frame_boundaries=1};
  for(unsigned phase=0;phase<PS4GL_TIME_COUNT;++phase){
    PS4GL_PROFILE(&frame,phase);
  }
  {PS4GL_PROFILE_API(&frame,PS4GL_TIME_API_DRAW);}
  assert(clocks==34 && !frame.enabled);
  assert(frame.calls[PS4GL_TIME_WAIT]==1 && frame.us[PS4GL_TIME_QUEUE_PRESENT]==1);
  assert(!frame.calls[PS4GL_TIME_DRAW] && !frame.calls[PS4GL_TIME_TEXTURE_LOOKUP]);
  assert(!frame.calls[PS4GL_TIME_GL] && !frame.calls[PS4GL_TIME_API_DRAW]);
  assert(!frame.calls[PS4GL_TIME_UPLOAD_PROBE] && !frame.calls[PS4GL_TIME_PACK_LOOKUP]);
  frame.frame_boundaries=0;
  {PS4GL_PROFILE(&frame,PS4GL_TIME_WAIT);}
  assert(clocks==34 && frame.calls[PS4GL_TIME_WAIT]==1);
  return 0;
}
