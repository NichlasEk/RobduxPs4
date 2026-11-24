#pragma once
#include <stdint.h>
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Platform-boundary observations only; no URLs, payloads or engine hooks. */
void cordial_menu_profile_start(FILE* output);
uint64_t cordial_menu_profile_clock(void);
uint64_t cordial_menu_profile_begin(void);
void cordial_menu_profile_network(int receive, uint64_t start, long result, int error);
unsigned cordial_menu_profile_wait_begin(void);
void cordial_menu_profile_wait_context(unsigned slot, uintptr_t key, unsigned operation, int timed, uint64_t timeout_ns);
void cordial_menu_profile_file_read(uint64_t start, long result);
uint64_t cordial_menu_profile_allocator_begin(void);
void cordial_menu_profile_allocator_end(uint64_t start, uint64_t acquired);
void cordial_menu_profile_wait_end(unsigned slot, int notified);
void cordial_menu_profile_wake(unsigned count);
void cordial_menu_profile_wake_target(unsigned slot);
/* Asset phases: 1 lock, 2 lookup, 3 allocation, 4 extraction, 5 CRC, 6 fd verification.
 * Kind: 0 open, 1 descriptor. IDs are local hashes, not names or payloads. */
uint64_t cordial_menu_profile_asset_id(const char* validated_name);
unsigned cordial_menu_profile_asset_begin(uint64_t key, unsigned kind);
void cordial_menu_profile_asset_size(unsigned slot, uint64_t bytes, uint64_t compressed);
void cordial_menu_profile_asset_phase(unsigned slot, unsigned phase);
void cordial_menu_profile_asset_end(unsigned slot, unsigned status);
void cordial_menu_profile_report(unsigned presentations, unsigned input_events);
#ifdef __cplusplus
}
#endif
