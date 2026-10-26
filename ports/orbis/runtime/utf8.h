#pragma once
#include <cstddef>
#include <cstdint>
namespace cordial::utf8 {
struct mbstate_t {unsigned char __seq[4];unsigned char __reserved[4];};
static_assert(sizeof(mbstate_t)==8&&alignof(mbstate_t)==1&&sizeof(wchar_t)==4,"Android UTF-8 ABI");
int mbsinit(const mbstate_t*);
size_t mbrtoc32(char32_t*,const char*,size_t,mbstate_t*);
size_t c32rtomb(char*,char32_t,mbstate_t*);
size_t mbrtowc(wchar_t*,const char*,size_t,mbstate_t*);
size_t mbsnrtowcs(wchar_t*,const char**,size_t,size_t,mbstate_t*);
size_t mbsrtowcs(wchar_t*,const char**,size_t,mbstate_t*);
size_t wcrtomb(char*,wchar_t,mbstate_t*);
size_t wcsnrtombs(char*,const wchar_t**,size_t,size_t,mbstate_t*);
size_t wcsrtombs(char*,const wchar_t**,size_t,mbstate_t*);
}
