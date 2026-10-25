#pragma once
#include <cerrno>
namespace cordial {
inline int guest_error(int value, bool kernel = true) {
    if (!value) return 0;
#ifdef CORDIAL_ORBIS
    if (kernel) {
        const unsigned code = static_cast<unsigned>(value);
        if ((code & 0xffff0000u) != 0x80020000u) return 5; // Unknown kernel error: EIO.
        value = code & 0xffffu;
    }
#endif
    switch (value) {
        case ENOENT: return 2;
        case EIO: return 5;
        case EBADF: return 9;
        case EACCES: return 13;
        case EFAULT: return 14;
        case EXDEV: return 18;
        case ENOTEMPTY: return 39;
        case ELOOP: return 40;
        case ENOSYS: return 38;
        case ENOTSUP: return 95;
        case EEXIST: return 17;
        case ENOTDIR: return 20;
        case EISDIR: return 21;
        case EMFILE: return 24;
        case ENFILE: return 23;
        case EFBIG: return 27;
        case ENOSPC: return 28;
        case ESPIPE: return 29;
        case EROFS: return 30;
        case EINTR: return 4;
        case EOVERFLOW: return 75;
        case EPERM: return 1;
        case ESRCH: return 3;
        case ENOMEM: return 12;
        case EBUSY: return 16;
        case EINVAL: return 22;
        case EDEADLK: return 35;
        case EAGAIN: return 11;
        case ETIMEDOUT: return 110;
        case ERANGE: return 34;
        case ENAMETOOLONG: return 36;
        default: return 5;
    }
}
}
