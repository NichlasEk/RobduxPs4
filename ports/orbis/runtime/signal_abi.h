#pragma once
#include <cstdint>
#include <cstddef>
namespace cordial::signal_abi {
struct Action {uint32_t flags,padding;uintptr_t callback;uint64_t mask;uintptr_t restorer;};
struct Stack {uintptr_t pointer;int32_t flags;uint32_t padding;uint64_t size;};
struct alignas(8) Info {int32_t number,error,code,padding;unsigned char payload[112];};
struct Machine {uint64_t registers[23];uintptr_t fp;uint64_t reserved[8];};
struct alignas(16) Context {uint64_t flags;uintptr_t link;Stack stack;Machine machine;uint64_t mask;unsigned char fp[512];};
static_assert(sizeof(Action)==32&&offsetof(Action,callback)==8&&offsetof(Action,mask)==16&&offsetof(Action,restorer)==24);
static_assert(sizeof(Stack)==24&&offsetof(Stack,flags)==8&&offsetof(Stack,size)==16);
static_assert(alignof(Info)==8&&alignof(Context)==16);
static_assert(sizeof(Info)==128&&sizeof(Machine)==256&&offsetof(Machine,fp)==184);
static_assert(sizeof(Context)==816&&offsetof(Context,machine)==40&&offsetof(Context,mask)==296&&offsetof(Context,fp)==304);
}
