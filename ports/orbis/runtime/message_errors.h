#pragma once
#include <poll.h>
#include <cstddef>
namespace cordial::net {
int take_message_error(int fd);
bool has_message_error(int fd);
void forget_message_error(int fd);
// A subscription lives across the native poll call. Each waiter owns its pipe
// so unrelated sockets and competing waiters cannot steal each other's wakeup.
struct MessageWake {int read_fd=-1,write_fd=-1;const pollfd* descriptors=nullptr;size_t count=0;};
int register_message_wake(MessageWake&,const pollfd*,size_t);
void unregister_message_wake(MessageWake&);
// Internal fixture observation; never published in the Android symbol table.
unsigned message_waiters(int fd);
}
