#pragma once
#include "providers.h"
#include <sys/types.h>
namespace cordial::events {
Symbols symbols();
bool read(int,void*,size_t,ssize_t&);
bool write(int,const void*,size_t,ssize_t&);
bool close(int,int&);
bool fcntl(int,int,int,int&);
}
