#include "providers.h"
#include "error.h"
#include <cerrno>
#include <cstdint>
#include <climits>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <atomic>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#else
#include <semaphore.h>
#endif
extern "C" int* cordial_guest_errno();
namespace {
struct Native {
#ifdef CORDIAL_ORBIS
    OrbisKernelSema semaphore;
#else
    sem_t semaphore;
#endif
};
struct Guest {Native* native;uint64_t magic;};
static_assert(sizeof(Guest)==16,"Android x86-64 sem_t size");
constexpr uint64_t magic=0x53454d434f524449ULL;
struct Error {int saved=errno;Error(){errno=0;}~Error(){errno=saved;}};
int fail(int error){*cordial_guest_errno()=error;return -1;}
Native* get(const void* address){
    if(!address)return nullptr;Guest guest{};std::memcpy(&guest,address,sizeof(guest));
    return guest.magic==magic?guest.native:nullptr;
}
int finish(int result){
#ifdef CORDIAL_ORBIS
    return result?fail(cordial::guest_error(result)):0;
#else
    return result?fail(cordial::guest_error(errno?errno:EIO,false)):0;
#endif
}
int bridge_sem_init(void* address,int shared,unsigned value){
    Error saved;if(!address||value>INT_MAX)return fail(22);
    if(shared)return fail(38); // Cross-process storage has no native adapter.
    auto* native=static_cast<Native*>(std::calloc(1,sizeof(Native)));
    if(!native)return fail(12);
#ifdef CORDIAL_ORBIS
    static std::atomic<unsigned> serial{0};char name[32];
    std::snprintf(name,sizeof(name),"cordial-sem-%u",serial.fetch_add(1));
    int result=sceKernelCreateSema(&native->semaphore,name,ORBIS_KERNEL_SEMA_ATTR_TH_FIFO,static_cast<int>(value),INT_MAX,nullptr);
#else
    int result=::sem_init(&native->semaphore,0,value);
#endif
    if(result){int failure=finish(result);std::free(native);return failure;}
    const Guest guest{native,magic};std::memcpy(address,&guest,sizeof(guest));return 0;
}
int bridge_sem_destroy(void* address){
    Error saved;Native* native=get(address);if(!native)return fail(22);
#ifdef CORDIAL_ORBIS
    int result=sceKernelDeleteSema(native->semaphore);
#else
    int result=::sem_destroy(&native->semaphore);
#endif
    if(result)return finish(result);
    const Guest empty{};std::memcpy(address,&empty,sizeof(empty));std::free(native);return 0;
}
int bridge_sem_wait(void* address){
    Error saved;Native* native=get(address);if(!native)return fail(22);
#ifdef CORDIAL_ORBIS
    return finish(sceKernelWaitSema(native->semaphore,1,nullptr));
#else
    return finish(::sem_wait(&native->semaphore));
#endif
}
int bridge_sem_trywait(void* address){
    Error saved;Native* native=get(address);if(!native)return fail(22);
#ifdef CORDIAL_ORBIS
    int result=sceKernelPollSema(native->semaphore,1);
    if(result&&cordial::guest_error(result)==16)return fail(11);
    return finish(result);
#else
    return finish(::sem_trywait(&native->semaphore));
#endif
}
int bridge_sem_post(void* address){
    Error saved;Native* native=get(address);if(!native)return fail(22);
#ifdef CORDIAL_ORBIS
    int result=sceKernelSignalSema(native->semaphore,1);
    // Count 1 is always valid. EINVAL with a valid live handle means exceeding
    // the semaphore maximum in this backend; expose Android EOVERFLOW.
    if(result&&cordial::guest_error(result)==22)return fail(75);
    return finish(result);
#else
    return finish(::sem_post(&native->semaphore));
#endif
}
}
namespace cordial {
Symbols semaphore_symbols(){return {
#define SEM(name) {#name,reinterpret_cast<void*>(&bridge_##name)},
    SEM(sem_init) SEM(sem_destroy) SEM(sem_wait) SEM(sem_trywait) SEM(sem_post)
#undef SEM
};}
}
