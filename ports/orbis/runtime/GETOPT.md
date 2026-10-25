# Android option parser

The official client imports optarg, optind and getopt_long. The provider also
exports the parser's opterr, optopt, optreset and getopt_long_only so all
supported entry points share the same Android state. optarg is a pointer slot;
optind/opterr/optopt/optreset are writable 32-bit integers, not copied values.

The BSD/ISC parser selected by Bionic's Android.bp is reused from revision
731631f300090436d7f5df80d50b6275c8c60a93. Source and redistribution notices are
under third_party/bionic-getopt. Only the unavailable sys/cdefs.h/__FBSDID
metadata is removed. A wrapper renames the symbols, supplies initialized
globals and owns the upstream static scanning state. No native getopt parser
is called. Both native and NDK builds check the 32-byte option structure;
native assertions also check all field offsets.

The NDK fixture resolves actual data and function imports through the loader.
It tests defaults, long/short clustered options, required and optional values,
unique and ambiguous abbreviations, flag/index pointer writes with canaries,
unknown options, forbidden arguments, missing values with leading colon,
argument permutation, -- termination, +/- ordering, optind=0 reset,
optreset=1 reset partway through a cluster, and long-only parsing. Guest errno
and native parser globals are checked for unintended changes. Deliberately
binding optind to native libc instead fails the native-global isolation check.

Like Android's parser, these globals and scanning state are process-wide and
not thread-safe. POSIXLY_CORRECT currently comes from the native environment;
a separate guest environment is not yet implemented. Tests use opterr=0:
printed diagnostics use native warnx and their exact prefix/bytes are untested.
The standalone short-only getopt entry point is not exported by this change.

Cordial MCP cannot exercise this pre-client Orbis boundary, so evidence comes
from the existing NDK/native probes. Host and shadPS4 results do not prove
physical PS4 operation. The client now reaches tzname during relocation;
constructors and JNI_OnLoad have not run.
