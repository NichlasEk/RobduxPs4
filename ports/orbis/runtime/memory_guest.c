#define _GNU_SOURCE 1
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <stdint.h>
#include <errno.h>
#include <netinet/in.h>
_Static_assert(sizeof(struct in6_addr)==16 && _Alignof(struct in6_addr)==4,"NDK IPv6 address data ABI");
extern int cordial_probe_native_errno(int);
_Static_assert(sizeof(size_t) == 8 && sizeof(void*) == 8, "Android x86-64 memory ABI");

struct Item { int key; int payload; };
static int compare(const void* left, const void* right) {
    const struct Item* a = left;
    const struct Item* b = right;
    return (a->key > b->key) - (a->key < b->key);
}
int cordial_memory_test(void) {
    struct {uint32_t before;struct in6_addr address;uint32_t after;} ip={123,{{{0}}},456};
    if((uintptr_t)&in6addr_any%4)return 500;
    memcpy(&ip.address,&in6addr_any,sizeof(ip.address));
    for(int i=0;i<16;++i)if(ip.address.s6_addr[i])return 501;
    if(!IN6_IS_ADDR_UNSPECIFIED(&ip.address)||ip.before!=123||ip.after!=456)return 502;
    if((uintptr_t)&in6addr_loopback%4)return 503;
    memcpy(&ip.address,&in6addr_loopback,sizeof(ip.address));
    for(int i=0;i<16;++i)if(ip.address.s6_addr[i]!=(i==15))return 504;
    if(!IN6_IS_ADDR_LOOPBACK(&ip.address)||IN6_IS_ADDR_UNSPECIFIED(&ip.address)||ip.before!=123||ip.after!=456)return 505;
    struct { uint64_t before; unsigned char data[32]; uint64_t after; } b = {123, {0}, 456};
    int native_saved = cordial_probe_native_errno(987);
    errno = 789;
    if (memset(b.data, 0x180, sizeof(b.data)) != b.data || b.data[0] != 0x80 || b.data[31] != 0x80) return 1;
    if (memcpy(b.data + 1, "abcdef", 7) != b.data + 1 || memcmp(b.data + 1, "abcdef", 7)) return 2;
    if (memmove(b.data + 3, b.data + 1, 7) != b.data + 3 || memcmp(b.data + 3, "abcdef", 7)) return 3;
    if (memmove(b.data + 1, b.data + 3, 7) != b.data + 1 || memcmp(b.data + 1, "abcdef", 7)) return 4;
    unsigned char bytes[] = {0x80, 0xff, 0, 0xff};
    if (memcmp(bytes, "\x7f", 1) <= 0 || memchr(bytes, 0xff, 4) != bytes + 1 ||
        memrchr(bytes, 0xff, 4) != bytes + 3 || memchr(bytes, 1, 4) || memrchr(bytes, 1, 4)) return 5;
    if (memcpy(b.data, bytes, 0) != b.data || memmove(b.data, bytes, 0) != b.data ||
        memset(b.data, 0, 0) != b.data || memcmp(bytes, b.data, 0) ||
        memchr(bytes, 0, 0) || memrchr(bytes, 0, 0)) return 6;
    char* text = (char*)b.data;
    if (strcpy(text, "alpha") != text || strlen(text) != 5 || strnlen(text, 3) != 3 || strnlen(text, 20) != 5) return 7;
    if (strcat(text, "beta") != text || strncat(text, "XYZ", 2) != text || strcmp(text, "alphabetaXY")) return 8;
    if (strncmp(text, "alpha!", 5) || strcmp("\x80", "\x7f") <= 0 || strncmp("\xff", "\x80", 1) <= 0) return 9;
    if (strchr(text, 'a') != text || strrchr(text, 'a') != text + 8 || strchr(text, 0) != text + 11 ||
        strstr(text, "beta") != text + 5 || strstr(text, "") != text || strpbrk(text, "!X") != text + 9) return 10;
    if (strspn(text, "alph") != 5 || strcspn(text, "b") != 5 || strchr(text, '!') ||
        strrchr(text, '!') || strstr(text, "absent") || strpbrk(text, "!?")) return 11;
    memset(text, 0x55, 16);
    if (strncpy(text, "ab", 5) != text || memcmp(text, "ab\0\0\0", 5) || text[5] != 0x55) return 12;
    if (strncpy(text, "abcdef", 3) != text || memcmp(text, "abc", 3) || text[3] != 0) return 13;
    if (b.before != 123 || b.after != 456) return 14;
    struct Item items[] = {{4,40}, {1,10}, {3,30}, {2,20}};
    qsort(items, 4, sizeof(items[0]), compare);
    for (int i = 0; i < 4; ++i)
        if (items[i].key != i + 1 || items[i].payload != (i + 1) * 10) return 15;
    struct Item key = {3, 0};
    if (bsearch(&key, items, 4, sizeof(items[0]), compare) != items + 2) return 16;
    key.key = 9;
    if (bsearch(&key, items, 4, sizeof(items[0]), compare) || bsearch(&key, items, 0, sizeof(items[0]), compare)) return 17;
    // Exhaust byte signedness, ASCII folding and both argument orders.
    for (unsigned a=0; a<256; ++a) for (unsigned b=0; b<256; ++b) {
        char left[2]={(char)a,0}, right[2]={(char)b,0};
        int x=(a>=65 && a<=90)?a+32:a;
        int y=(b>=65 && b<=90)?b+32:b;
        if (strcasecmp(left,right)!=x-y || strncasecmp(left,right,1)!=x-y) return 510;
    }
    if (strcasecmp("RoBlOx/path", "roblox/PATH") ||
        strcasecmp("prefix", "PREFIX!")>=0 ||
        strcasecmp("PREFIX!", "prefix")<=0) return 511;
    char left[2]={'A','x'},right[2]={'a','y'};
    if (strncasecmp(left,right,1) || strncasecmp(left,right,2)>=0 ||
        strncasecmp(left,right,0) || strncasecmp("", "", SIZE_MAX) ||
        strncasecmp("A", "a", SIZE_MAX)) return 512;
    if (errno != 789 || cordial_probe_native_errno(-1) != 987) return 18;
    cordial_probe_native_errno(native_saved);
    return 0;
}
