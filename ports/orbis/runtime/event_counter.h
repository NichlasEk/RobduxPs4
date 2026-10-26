#pragma once
#include "providers.h"
#include <sys/types.h>
namespace cordial::events {
Symbols symbols();
bool owns(int);
bool ioctl(int,unsigned,void*,int&);
bool read(int,void*,size_t,ssize_t&);
bool write(int,const void*,size_t,ssize_t&);
bool close(int,int&);
// Native errno boundary for epoll ownership; no guest errno writes.
bool close_native(int,int&);
bool fcntl(int,int,int,int&);
}
