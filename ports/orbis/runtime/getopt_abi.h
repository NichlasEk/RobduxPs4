#pragma once
#include <getopt.h>
extern "C" {
extern char* cordial_guest_optarg;
extern int cordial_guest_optind, cordial_guest_opterr, cordial_guest_optopt, cordial_guest_optreset;
int cordial_guest_getopt_long(int,char* const*,const char*,const struct option*,int*);
int cordial_guest_getopt_long_only(int,char* const*,const char*,const struct option*,int*);
}
