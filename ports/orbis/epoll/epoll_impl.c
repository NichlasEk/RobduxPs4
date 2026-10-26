// Include the pinned implementation to compare its private vtable exactly.
#include "../third_party/epoll-shim/src/epoll.c"
int cordial_epoll_description_is_queue(const FileDescription* desc) {
    return desc->vtable==&epollfd_vtable;
}
