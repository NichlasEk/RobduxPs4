# Android error text and strerror ABIs

The base libc provider exports strerror, strerror_r, __gnu_strerror_r and the
historical strerror_l alias. It uses the pinned AOSP table in
[third_party/bionic](../third_party/bionic/README.md), expanded using Android
headers to preserve Android error numbers on Orbis. There are 132 known entries
from 0 through 133, with two gaps. Unknown integers use `Unknown error N`,
including negative values and INT_MIN. Locale arguments are ignored as in Bionic;
this is C/POSIX English error text, not arbitrary locale support.

The POSIX ABI returns zero if the full text fits, otherwise Android ERANGE as a
return value. Unknown numbers still return zero when the generated message fits.
The GNU ABI always returns the supplied buffer, even when truncated; it does not
borrow glibc's static-message return convention. Both variants NUL-terminate
when capacity is nonzero, preserve caller errno and perform no write at zero
capacity. A null buffer is accepted only at zero capacity. General invalid
non-null pointers are outside this C interface's contract.

Known strerror values return read-only constant messages. Unknown values use a
64-byte buffer added to the existing per-thread Android errno allocation. The
allocation remains owned by the existing native pthread-key destructor. No
native compiler TLS or shared fallback buffer is introduced. The returned
unknown text can be overwritten by a later unknown strerror on that thread;
known messages and caller-buffer strerror_r calls do not overwrite it.

The real NDK fixture imports both strerror_r spellings and strerror_l explicitly.
It verifies exact common/error-gap text, integer extremes, boundary capacities,
canaries, POSIX return codes, GNU buffer identity, guest/native errno isolation
and four distinct simultaneously-live thread buffers. A deliberately shared
unknown-message buffer fails the host fixture. A separate test regenerates the
entire table from its pinned source using Android headers. All relevant host and
native reports are recorded in verification.json. Cordial MCP cannot reach these
ABI calls before client relocation, so the standalone NDK loader fixture is used.
