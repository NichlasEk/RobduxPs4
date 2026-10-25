// Isolate Android parser globals and internal scanning state from native libc.
#define getopt_long cordial_guest_getopt_long
#define getopt_long_only cordial_guest_getopt_long_only
#define optarg cordial_guest_optarg
#define optind cordial_guest_optind
#define opterr cordial_guest_opterr
#define optopt cordial_guest_optopt
#define optreset cordial_guest_optreset
int optind=1, opterr=1, optopt='?', optreset=0;
char* optarg=0;
#include "../third_party/bionic-getopt/getopt_long.c"
#include <stddef.h>
_Static_assert(sizeof(struct option)==32,"Android option size");
_Static_assert(offsetof(struct option,name)==0,"Android option name");
_Static_assert(offsetof(struct option,has_arg)==8,"Android option has_arg");
_Static_assert(offsetof(struct option,flag)==16,"Android option flag");
_Static_assert(offsetof(struct option,val)==24,"Android option val");
