#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
struct CordialEpollEvent { uint32_t events; uint64_t data; } __attribute__((packed));
int cordial_shim_epoll_create(int);
int cordial_shim_epoll_create1(int);
int cordial_shim_epoll_ctl(int,int,int,struct CordialEpollEvent*);
int cordial_shim_epoll_wait(int,struct CordialEpollEvent*,int,int);
int epoll_shim_close(int);
// Callback runs exactly once after removing registrations, under ownership locks.
int cordial_epoll_close_with(int, int (*)(int, void*), void*);
#ifdef __cplusplus
}
#endif
