#pragma once
#include "../../../runtime/utf8.h"
#include <cstring>
#include <climits>
#include <cerrno>
extern "C" int* cordial_guest_errno();
#undef errno
#define errno (*cordial_guest_errno())
#undef EILSEQ
#define EILSEQ 84
#undef EINVAL
#define EINVAL 22
#define BIONIC_MULTIBYTE_RESULT_ILLEGAL_SEQUENCE (static_cast<size_t>(-1))
#define BIONIC_MULTIBYTE_RESULT_INCOMPLETE_SEQUENCE (static_cast<size_t>(-2))
#ifndef MIN
#define MIN(a,b) ((a)<(b)?(a):(b))
#endif
namespace cordial::utf8 {
// Byte operations preserve the NDK's alignment-1 mbstate_t and reserved bytes.
inline bool mbstate_is_initial(const mbstate_t* p){return !(p->__seq[0]|p->__seq[1]|p->__seq[2]|p->__seq[3]);}
inline size_t mbstate_bytes_so_far(const mbstate_t* p){return p->__seq[2]?3:p->__seq[1]?2:p->__seq[0]?1:0;}
inline void mbstate_set_byte(mbstate_t* p,int i,char c){p->__seq[i]=static_cast<uint8_t>(c);}
inline uint8_t mbstate_get_byte(const mbstate_t* p,int i){return p->__seq[i];}
inline void mbstate_reset(mbstate_t* p){std::memset(p->__seq,0,4);}
inline size_t mbstate_reset_and_return_illegal(int error,mbstate_t* p){errno=error;mbstate_reset(p);return static_cast<size_t>(-1);}
inline size_t mbstate_reset_and_return(size_t result,mbstate_t* p){mbstate_reset(p);return result;}
}
