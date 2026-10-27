/*	$NetBSD: random.c,v 1.5 2016/02/08 05:27:24 dholland Exp $	*/

/*
 * Copyright (c) 1983, 1993
 *	The Regents of the University of California.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

// Default Android/BSD 31-word generator. Unsigned addition defines wraparound;
// 64-bit seeding arithmetic avoids the reference C signed-overflow dependency.
#include "providers.h"
#include "error.h"
extern "C" int* cordial_guest_errno();
#include <atomic>
#include <cstdint>
#include <climits>
#include <cstdlib>
#include <cerrno>
#include <unistd.h>
#ifdef CORDIAL_ORBIS
extern "C" int native_secure_random(void*,size_t) __asm__("sceRandomGetRandomNumber");
#endif
static_assert(sizeof(int)==4&&sizeof(unsigned)==4,"Android seed ABI");
namespace {
std::atomic_flag gate=ATOMIC_FLAG_INIT;
struct Guard {Guard(){while(gate.test_and_set(std::memory_order_acquire)){}}~Guard(){gate.clear(std::memory_order_release);}};
uint32_t state[31];unsigned front=3,rear=0;bool initialized=false;
uint32_t step(){
    state[front]+=state[rear];uint32_t result=state[front]>>1;
    front=(front+1)%31;rear=(rear+1)%31;return result;
}
void seed(unsigned value){
    state[0]=value;
    for(unsigned i=1;i<31;++i){
        int64_t previous=state[i-1]<=INT32_MAX?state[i-1]:static_cast<int64_t>(state[i-1])-0x100000000LL;
        int64_t next=16807*(previous%127773)-2836*(previous/127773);
        if(next<=0)next+=INT32_MAX;
        state[i]=static_cast<uint32_t>(next);
    }
    front=3;rear=0;for(unsigned i=0;i<310;++i)step();initialized=true;
}
void guest_arc4random_buf(void* buffer,size_t length){
    const int saved=errno;
    auto* output=static_cast<unsigned char*>(buffer);
    while(length){
        const size_t count=length>64?64:length;
#ifdef CORDIAL_ORBIS
        int result=native_secure_random(output,count);
#else
        int result=::getentropy(output,count);
#endif
        // This void API cannot return a partial result or an entropy error.
        if(result)std::abort();
        output+=count;length-=count;
    }
    errno=saved;
}
long guest_random(){Guard guard;if(!initialized)seed(1);return step();}
int guest_rand(){return static_cast<int>(guest_random());}
void guest_srandom(unsigned value){Guard guard;seed(value);}
void guest_srand(unsigned value){guest_srandom(value);}
}
namespace cordial {
long secure_random(void* buffer,size_t length,unsigned flags){
    const int saved=errno;
    auto fail=[&](int error)->long{*cordial_guest_errno()=error;errno=saved;return -1;};
    if(flags&~3u)return fail(22);
    if(length&&!buffer)return fail(14);
    // Both supported flags use the system secure source. The native API has
    // no separate blocking pool. Bound the signed result as Linux does.
    if(length>0x7ffff000u)length=0x7ffff000u;
    size_t done=0;auto* output=static_cast<unsigned char*>(buffer);
    while(done<length){
        size_t count=length-done>64?64:length-done;
#ifdef CORDIAL_ORBIS
        int result=native_secure_random(output+done,count);
        int error=result?5:0;
#else
        int result=::getentropy(output+done,count);
        int error=result?guest_error(errno?errno:EIO,false):0;
#endif
        if(result){if(done){errno=saved;return static_cast<long>(done);}return fail(error);}
        done+=count;
    }
    errno=saved;return static_cast<long>(done);
}
Symbols random_symbols(){return {
    {"arc4random_buf",reinterpret_cast<void*>(&guest_arc4random_buf)},
    {"rand",reinterpret_cast<void*>(&guest_rand)},
    {"srand",reinterpret_cast<void*>(&guest_srand)},
    {"random",reinterpret_cast<void*>(&guest_random)},
    {"srandom",reinterpret_cast<void*>(&guest_srandom)}
};}
}
