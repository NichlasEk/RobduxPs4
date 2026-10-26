#include "epoll_shim_ctx.h"
#include <errno.h>
// This build includes only epoll descriptors; eventfd is owned by our runtime.
int cordial_epoll_native_owned(int fd) {
    int saved=errno, owned=0;
    EpollShimCtx* context;
    if(fd>=0 && epoll_shim_ctx_global(&context)==0) {
        FileDescription* desc=epoll_shim_ctx_find_desc(context,fd);
        if(desc){owned=1;file_description_unref(&desc);}
    }
    errno=saved;return owned;
}
