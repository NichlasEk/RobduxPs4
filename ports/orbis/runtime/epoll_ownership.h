#pragma once
// Defaults to false when the epoll bridge is not linked.
extern "C" int cordial_epoll_owned(int fd);
extern "C" int cordial_epoll_status(int fd,int command,int argument,int* result);
