#pragma once
#include <cstddef>
namespace cordial {
// Reader returns an Android errno number, or zero with a NUL-inclusive length.
using HostnameReader=int(*)(char*,size_t*);
int guest_hostname_from(char*,size_t,HostnameReader);
}
