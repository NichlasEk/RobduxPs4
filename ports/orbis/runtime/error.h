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
