# Android x86-64 ldiv

The numeric provider exports ldiv with the native 16-byte structure containing
64-bit quotient and remainder at offsets 0 and 8. Both SDK and NDK layouts are
asserted, and an independently compiled NDK caller verifies the actual return
ABI. Integer division truncates towards zero; the remainder follows the
numerator sign. No native library call or errno mutation is needed.

Fifteen explicit expected-result cases cover all sign combinations, zero
numerator, exact division, numerator smaller than denominator, LONG_MIN and
LONG_MAX, a LONG_MIN divisor and values above 32 bits. Guest errno and output
canaries are preserved. The NDK ELF retains an undefined ldiv import, so this
exercises the provider rather than a compiler-folded implementation.

Division by zero and LONG_MIN/-1 are outside the defined C domain; no invented
result or errno convention is provided for them. The implementation does not
add div/lldiv imports speculatively.

Host and native emulator numeric probes verify the adapter. A control swaps
quotient and remainder and fails fixture 47; the control was removed. The first emulator run had
passing guest results but a failing runner because its fixed final marker was
changed; the original marker was restored, with a separate ldiv PASS line.
The ledger records both the initial report and final verified runs.

MCP cannot attach before relocation, so the NDK fixture uses the real Bionic
loader. The client now stops at pthread_setschedparam, before constructors or
JNI_OnLoad. Physical PS4 and gameplay remain unverified.
