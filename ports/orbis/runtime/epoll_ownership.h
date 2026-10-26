#pragma once
// Defaults to false when the epoll bridge is not linked.
extern "C" int cordial_epoll_owned(int fd);
extern "C" int cordial_epoll_status(int fd,int command,int argument,int* result);
extern "C" int cordial_timer_owned(int fd);
extern "C" long cordial_timer_read(int fd,void* buffer,unsigned long size);
