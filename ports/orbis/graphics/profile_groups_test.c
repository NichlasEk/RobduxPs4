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
  return 0;
}
