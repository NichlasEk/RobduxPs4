#pragma once
#include <cstddef>
namespace cordial {
struct AndroidUtsname { char fields[6][65]; };
struct UnameFields { char fields[6][1024]; size_t sizes[6]; };
// Readers return Android errno, or zero with NUL-inclusive sizes for all fields.
using UnameReader=int(*)(UnameFields*);
int guest_uname_from(AndroidUtsname*,UnameReader);
}
