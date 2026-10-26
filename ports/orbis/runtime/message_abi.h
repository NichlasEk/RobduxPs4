#pragma once
#include <cstddef>
#include <cstdint>
namespace cordial::net {
struct GuestMessage {
    void* name;uint32_t name_length,padding;void* vectors;size_t vector_count;
    void* control;size_t control_size;int flags;uint32_t tail;
};
struct GuestMultiMessage {GuestMessage message;uint32_t length,padding;};
struct OrbisMessage {
    void* name;uint32_t name_length;void* vectors;int vector_count;
    void* control;uint32_t control_size;int flags;
};
struct OrbisControl {uint32_t length;int level,type;};
static_assert(sizeof(GuestMessage)==56&&offsetof(GuestMessage,control)==32&&offsetof(GuestMessage,flags)==48,"Android msghdr ABI");
static_assert(sizeof(GuestMultiMessage)==64&&offsetof(GuestMultiMessage,length)==56,"Android mmsghdr ABI");
static_assert(sizeof(OrbisMessage)==48&&offsetof(OrbisMessage,control)==32&&offsetof(OrbisMessage,flags)==44,"Orbis msghdr ABI");
// INFERRED for physical PS4 from FreeBSD 9's public ABI. The aligned payload
// starts at 16 even though the control header itself occupies twelve bytes.
static_assert(sizeof(OrbisControl)==12&&offsetof(OrbisControl,level)==4,"BSD control header ABI");
}
