#include "raw_syscall_probe.h"

#include "diagnostic_report.h"
#include <bits/syscall.h>
#include <cstdint>
#include <cstdio>
#include <unistd.h>

static_assert(SYS_utimes == 138, "Orbis syscall 138 must be utimes");
static_assert(SYS_lio_listio == 257, "Orbis syscall 257 must be lio_listio");
static_assert(SYS_close == 6, "Orbis native close number changed");
static_assert(SYS_fstatfs == 397, "Orbis native fstatfs number changed");
static_assert(SYS_openat == 499, "Orbis native openat number changed");

namespace {

struct RawResult {
    uint64_t rax;
    unsigned char carry;
};

RawResult raw_syscall(uint64_t number, uint64_t a0, uint64_t a1, uint64_t a2,
                      uint64_t a3, uint64_t a4, uint64_t a5) {
    register uint64_t r10 __asm__("r10") = a3;
    register uint64_t r8 __asm__("r8") = a4;
    register uint64_t r9 __asm__("r9") = a5;
    uint64_t rax = number;
    unsigned char carry = 0;
    __asm__ volatile(
        "syscall\n\t"
        "setc %1"
        : "+a"(rax), "=qm"(carry)
        : "D"(a0), "S"(a1), "d"(a2), "r"(r10), "r"(r8), "r"(r9)
        : "rcx", "r11", "cc", "memory");
    return {rax, carry};
}

bool linux_raw_error(uint64_t value) {
    return value >= UINT64_MAX - 4094;
}

void report(FILE* out, const char* step, uint64_t linux_number,
            const char* orbis_name, RawResult result) {
    cordial::diagnostic_report(
        out,
        "RAW_SYSCALL step=%s linux_nr=%llu orbis_name=%s rax_signed=%lld "
        "rax_hex=0x%llx carry=%u linux_error=%u\n",
        step, static_cast<unsigned long long>(linux_number), orbis_name,
        static_cast<long long>(result.rax),
        static_cast<unsigned long long>(result.rax), unsigned(result.carry),
        unsigned(linux_raw_error(result.rax)));
}

}

namespace cordial {

void raw_syscall_probe(FILE* out) {
    if (!out) return;
    constexpr char path[] = "/proc/self/maps";
    alignas(16) unsigned char statfs_output[4096]{};

    diagnostic_report(out,
        "RAW_SYSCALL begin mode=measure-only path=/proc/self/maps "
        "linux_257=openat orbis_257=lio_listio "
        "linux_138=fstatfs orbis_138=utimes\n");

    // Exact register shape of Linux openat(AT_FDCWD, path, O_RDONLY, 0).
    // Orbis interprets the same registers as lio_listio(-100, path, 0, 0).
    const RawResult openat_as_orbis = raw_syscall(
        257, static_cast<uint64_t>(static_cast<int64_t>(-100)),
        reinterpret_cast<uint64_t>(path), 0, 0, 0, 0);
    report(out, "linux-openat", 257, "lio_listio", openat_as_orbis);

    // If Linux code ignores FreeBSD's carry flag, a positive errno from the
    // first call looks like a valid fd. Reproduce only the next fstatfs-shaped
    // call; do not continue into read/lseek/close number collisions.
    const RawResult fstatfs_as_orbis = raw_syscall(
        138, openat_as_orbis.rax, reinterpret_cast<uint64_t>(statfs_output),
        0, 0, 0, 0);
    report(out, "linux-fstatfs-after-raw-rax", 138, "utimes",
           fstatfs_as_orbis);

    // Control: ask Orbis's actual openat for the same real path. This measures
    // whether procfs exists without inventing a file or changing client state.
    const RawResult native_openat = raw_syscall(
        SYS_openat, static_cast<uint64_t>(static_cast<int64_t>(-100)),
        reinterpret_cast<uint64_t>(path), 0, 0, 0, 0);
    report(out, "orbis-openat-control", SYS_openat, "openat", native_openat);
    if (!native_openat.carry && static_cast<int64_t>(native_openat.rax) >= 0)
        (void)raw_syscall(SYS_close, native_openat.rax, 0, 0, 0, 0, 0);

    diagnostic_report(out,
        "RAW_SYSCALL end translated=0 hooked=0 procfs_synthesized=0\n");
}

}
