#include "epoll_shim_ctx.h"
#include <stdlib.h>
// Monotonic timers never request wall-clock change monitoring. Fail loudly if
// a future change admits such a request without implementing the monitor.
void epoll_shim_ctx_update_realtime_change_monitoring(EpollShimCtx* ctx,int change) {
    (void)ctx;if(change)abort();
}
