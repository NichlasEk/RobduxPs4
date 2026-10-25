# Bionic getopt_long

Source from platform/bionic revision
731631f300090436d7f5df80d50b6275c8c60a93,
libc/upstream-freebsd/lib/libc/stdlib/getopt_long.c.
https://android.googlesource.com/platform/bionic/+/731631f300090436d7f5df80d50b6275c8c60a93/libc/upstream-freebsd/lib/libc/stdlib/getopt_long.c

Only source edit: remove the sys/cdefs.h include and __FBSDID metadata,
which OpenOrbis does not supply. Parser logic is unchanged.

Copyright and BSD/ISC notices remain in the source and must accompany binary
redistribution. runtime/getopt.c renames symbols and supplies independent
Android parser globals. No proprietary client source is included.
