#pragma once
// Defaults to false when the isolated epoll bridge is not linked.
extern "C" int cordial_epoll_owned(int fd);
