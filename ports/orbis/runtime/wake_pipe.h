#pragma once
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#include "native_network_trace.h"
namespace cordial {
/* Private wakeup pipe, never a guest-visible descriptor. Physical Orbis rejects
 * F_SETFD(FD_CLOEXEC) on these pipes. This port has no fork/exec provider, so
 * omit that irrelevant inheritance flag here; do not fake fcntl success for
 * guest descriptors. Every owner must close both ends when its waiter exits. */
inline int create_wake_pipe(int output[2]){
 int pair[2];int rc=::pipe(pair);NET_NOTE("wake_pipe",rc,rc<0?errno:0);if(rc)return -1;
 for(int fd:pair){
  int flags=::fcntl(fd,F_GETFL);NET_NOTE("wake_getfl",flags,flags<0?errno:0);
  rc=flags<0? -1 : ::fcntl(fd,F_SETFL,flags|O_NONBLOCK);NET_NOTE("wake_setfl",rc,rc<0?errno:0);
#ifndef CORDIAL_ORBIS
  if(!rc)rc=::fcntl(fd,F_SETFD,FD_CLOEXEC);
#endif
  if(rc){int saved=errno;::close(pair[0]);::close(pair[1]);errno=saved;return -1;}
 }
 output[0]=pair[0];output[1]=pair[1];return 0;
}
}
