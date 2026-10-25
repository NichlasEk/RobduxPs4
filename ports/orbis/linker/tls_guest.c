// Compiled twice to distinguish emulated TLS from native ELF TLS.
static _Thread_local int initial = 17;
static _Thread_local int zero;
static _Thread_local _Alignas(64) unsigned char aligned[64];

int cordial_tls_step(int expected, int replacement) {
    if (initial != expected || zero != expected - 17 ||
        ((unsigned long)aligned & 63) || aligned[63] != expected - 17)
        return -1;
    initial = replacement;
    zero = replacement - 17;
    aligned[63] = (unsigned char)(replacement - 17);
    return 42;
}

void *cordial_tls_address(void) { return &initial; }
