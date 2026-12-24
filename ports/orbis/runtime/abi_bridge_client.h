#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include "diagnostic_report.h"

namespace cordial::abi_bridge {

struct MapsConfig {
    uint64_t engine_start;
    uint64_t engine_end;
    char engine_path[128];
} __attribute__((packed));

struct BridgeStats {
    uint64_t open_count;
    uint64_t fstatfs_count;
    uint64_t read_count;
    uint64_t read_bytes;
    uint64_t lseek_count;
    uint64_t close_count;
    uint64_t last_map_bytes;
} __attribute__((packed));

struct RawResult {
    uint64_t rax;
    uint8_t carry;
};

inline RawResult raw_control(uint64_t token, uint64_t action, const void* resource, uint64_t length) {
#if defined(CORDIAL_ORBIS) && defined(__x86_64__)
    uint64_t rax = 263;
    uint8_t carry = 0;
    register uint64_t r10 asm("r10") = length;
    asm volatile(
        "syscall\n\t"
        "setc %1\n\t"
        : "+a"(rax), "=qm"(carry)
        : "D"(token), "S"(action), "d"(reinterpret_cast<uint64_t>(resource)), "r"(r10)
        : "rcx", "r11", "memory");
    return {rax, carry};
#else
    (void)token; (void)action; (void)resource; (void)length;
    return {78, 1};
#endif
}

inline bool active = false;
inline uint64_t active_token = 0;
inline BridgeStats last_stats{};

inline uint64_t elf_load_span(const char* path) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return 0;
    unsigned char ehdr[64]{};
    if (std::fread(ehdr, 1, sizeof(ehdr), f) != sizeof(ehdr) ||
        ehdr[0] != 0x7f || ehdr[1] != 'E' || ehdr[2] != 'L' || ehdr[3] != 'F') {
        std::fclose(f);
        return 0;
    }
    uint64_t phoff = 0;
    uint16_t phentsize = 0, phnum = 0;
    std::memcpy(&phoff, ehdr + 32, sizeof(phoff));
    std::memcpy(&phentsize, ehdr + 54, sizeof(phentsize));
    std::memcpy(&phnum, ehdr + 56, sizeof(phnum));
    uint64_t max_end = 0;
    if (phentsize >= 56 && phnum <= 64 && std::fseek(f, static_cast<long>(phoff), SEEK_SET) == 0) {
        unsigned char phdr[64]{};
        for (uint16_t i = 0; i < phnum; ++i) {
            if (std::fread(phdr, 1, phentsize > sizeof(phdr) ? sizeof(phdr) : phentsize, f) < 56) break;
            if (phentsize > sizeof(phdr)) std::fseek(f, phentsize - sizeof(phdr), SEEK_CUR);
            uint32_t p_type = 0;
            uint64_t p_vaddr = 0, p_memsz = 0;
            std::memcpy(&p_type, phdr + 0, sizeof(p_type));
            std::memcpy(&p_vaddr, phdr + 16, sizeof(p_vaddr));
            std::memcpy(&p_memsz, phdr + 40, sizeof(p_memsz));
            if (p_type == 1 && p_vaddr + p_memsz > max_end) {
                max_end = p_vaddr + p_memsz;
            }
        }
    }
    std::fclose(f);
    return (max_end + 0x3fffULL) & ~0x3fffULL;
}

inline void register_maps(FILE* out, uint64_t engine_start, const char* engine_path) {
    const uint64_t span = elf_load_span(engine_path);
    const uint64_t engine_end = span ? (engine_start + span) : 0;
    MapsConfig cfg{};
    cfg.engine_start = engine_start;
    cfg.engine_end = engine_end;
    if (engine_path) {
        std::strncpy(cfg.engine_path, engine_path, sizeof(cfg.engine_path) - 1);
    }
    const uint64_t token = 0x5242445800000000ULL | static_cast<uint64_t>(::getpid());
    const RawResult res = raw_control(token, 4 /* ROBDUX_BRIDGE_REGISTER_MAPS */, &cfg, sizeof(cfg));
    if (res.carry == 0 && res.rax == 0) {
        active = true;
        active_token = token;
        std::memset(&last_stats, 0, sizeof(last_stats));
        cordial::diagnostic_report(
            out, "ABI_BRIDGE registered=1 engine_start=0x%llx engine_end=0x%llx path=%s\n",
            (unsigned long long)engine_start, (unsigned long long)engine_end, cfg.engine_path);
    } else {
        active = false;
        cordial::diagnostic_report(
            out, "ABI_BRIDGE registered=0 carry=%u rax=%llu\n",
            (unsigned)res.carry, (unsigned long long)res.rax);
    }
}

inline void log_stats_if_changed(FILE* out) {
    if (!active) return;
    BridgeStats stats{};
    const RawResult res = raw_control(active_token, 5 /* ROBDUX_BRIDGE_QUERY_STATS */, &stats, sizeof(stats));
    if (res.carry != 0 || res.rax != 0) return;
    if (stats.open_count != last_stats.open_count ||
        stats.fstatfs_count != last_stats.fstatfs_count ||
        stats.close_count != last_stats.close_count ||
        stats.read_bytes != last_stats.read_bytes) {
        last_stats = stats;
        cordial::diagnostic_report(
            out, "ABI_BRIDGE_STATS open=%llu fstatfs=%llu read=%llu bytes=%llu lseek=%llu close=%llu map_bytes=%llu\n",
            (unsigned long long)stats.open_count,
            (unsigned long long)stats.fstatfs_count,
            (unsigned long long)stats.read_count,
            (unsigned long long)stats.read_bytes,
            (unsigned long long)stats.lseek_count,
            (unsigned long long)stats.close_count,
            (unsigned long long)stats.last_map_bytes);
    }
}

inline void deactivate(FILE* out) {
    if (!active) return;
    log_stats_if_changed(out);
    raw_control(active_token, 2 /* ROBDUX_BRIDGE_DEACTIVATE */, nullptr, 0);
    active = false;
    active_token = 0;
}

} // namespace cordial::abi_bridge
