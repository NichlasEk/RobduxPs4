#pragma once
#include <cstdint>
#include <cstddef>
namespace cordial::terminal {
struct Android {uint32_t input,output,control,local;uint8_t line,characters[19];};
// Candidate public BSD ABI; physical Orbis validation is still required.
struct Bsd {uint32_t input,output,control,local;uint8_t characters[20];uint32_t input_speed,output_speed;};
static_assert(sizeof(Android)==36&&offsetof(Android,characters)==17);
static_assert(sizeof(Bsd)==44&&offsetof(Bsd,characters)==16&&offsetof(Bsd,input_speed)==36);
bool from_bsd(const Bsd&,Android&);
bool to_bsd(const Android&,Bsd&);
}
