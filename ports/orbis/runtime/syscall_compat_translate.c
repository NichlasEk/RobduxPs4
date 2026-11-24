#include "syscall_compat_translate.h"

#include <errno.h>
#include <string.h>

static int translated_error(CordialSyscallCompatReply *reply, int error) {
    reply->value = -(int64_t)(error > 0 ? error : EIO);
    reply->error_number = 0;
    return 1;
}

static int translated_value(CordialSyscallCompatReply *reply, int64_t value) {
    reply->value = value;
    reply->error_number = 0;
    return 1;
}

static CordialSyscallCompatDescriptor *find_descriptor(
    CordialSyscallCompatTranslator *translator,
    const CordialSyscallCompatRequest *request,
    int linux_fd) {
    for (size_t index = 0; index < sizeof(translator->descriptors) /
                                      sizeof(translator->descriptors[0]);
         ++index) {
        CordialSyscallCompatDescriptor *descriptor =
            &translator->descriptors[index];
        if (descriptor->active && descriptor->process_id == request->process_id &&
            descriptor->process_token == request->process_token &&
            descriptor->linux_fd == linux_fd) {
            return descriptor;
        }
    }
    return NULL;
}

void cordial_syscall_compat_translator_init(
    CordialSyscallCompatTranslator *translator,
    const CordialSyscallCompatResourceOps *operations,
    void *operation_context) {
    if (translator == NULL) {
        return;
    }
    memset(translator, 0, sizeof(*translator));
    if (operations != NULL) {
        translator->operations = *operations;
    }
    translator->operation_context = operation_context;
    translator->next_fd = 1000;
}

void cordial_syscall_compat_translator_remove_process(
    CordialSyscallCompatTranslator *translator,
    int process_id,
    uint64_t process_token) {
    if (translator == NULL) {
        return;
    }
    for (size_t index = 0; index < sizeof(translator->descriptors) /
                                      sizeof(translator->descriptors[0]);
         ++index) {
        CordialSyscallCompatDescriptor *descriptor =
            &translator->descriptors[index];
        if (descriptor->active && descriptor->process_id == process_id &&
            descriptor->process_token == process_token) {
            if (translator->operations.close != NULL) {
                (void)translator->operations.close(
                    translator->operation_context, descriptor->resource);
            }
            memset(descriptor, 0, sizeof(*descriptor));
        }
    }
}

int cordial_syscall_compat_translate(
    void *context,
    const CordialSyscallCompatRequest *request,
    CordialSyscallCompatReply *reply) {
    CordialSyscallCompatTranslator *translator = context;
    if (translator == NULL || request == NULL || reply == NULL) {
        return 0;
    }

    if (request->number == CORDIAL_LINUX_SYS_OPENAT) {
        if (translator->operations.openat == NULL) {
            return translated_error(reply, ENOSYS);
        }
        CordialSyscallCompatDescriptor *free_descriptor = NULL;
        for (size_t index = 0; index < sizeof(translator->descriptors) /
                                          sizeof(translator->descriptors[0]);
             ++index) {
            if (!translator->descriptors[index].active) {
                free_descriptor = &translator->descriptors[index];
                break;
            }
        }
        if (free_descriptor == NULL) {
            return translated_error(reply, EMFILE);
        }
        uint64_t resource = 0;
        int error = translator->operations.openat(
            translator->operation_context, request->process_id,
            (int64_t)request->arguments[0],
            (uintptr_t)request->arguments[1], (int)request->arguments[2],
            (uint32_t)request->arguments[3], &resource);
        if (error != 0) {
            return translated_error(reply, error);
        }
        free_descriptor->active = 1;
        free_descriptor->process_id = request->process_id;
        free_descriptor->process_token = request->process_token;
        free_descriptor->linux_fd = translator->next_fd++;
        free_descriptor->resource = resource;
        return translated_value(reply, free_descriptor->linux_fd);
    }

    if (request->number != CORDIAL_LINUX_SYS_READ &&
        request->number != CORDIAL_LINUX_SYS_CLOSE &&
        request->number != CORDIAL_LINUX_SYS_LSEEK &&
        request->number != CORDIAL_LINUX_SYS_FSTATFS) {
        return 0;
    }

    CordialSyscallCompatDescriptor *descriptor = find_descriptor(
        translator, request, (int)request->arguments[0]);
    if (descriptor == NULL) {
        return translated_error(reply, EBADF);
    }

    int error = 0;
    int64_t result = 0;
    switch (request->number) {
        case CORDIAL_LINUX_SYS_READ:
            if (translator->operations.read == NULL) {
                return translated_error(reply, ENOSYS);
            }
            error = translator->operations.read(
                translator->operation_context, descriptor->resource,
                (uintptr_t)request->arguments[1],
                (size_t)request->arguments[2], &result);
            break;
        case CORDIAL_LINUX_SYS_FSTATFS:
            if (translator->operations.fstatfs == NULL) {
                return translated_error(reply, ENOSYS);
            }
            error = translator->operations.fstatfs(
                translator->operation_context, descriptor->resource,
                (uintptr_t)request->arguments[1]);
            break;
        case CORDIAL_LINUX_SYS_LSEEK:
            if (translator->operations.lseek == NULL) {
                return translated_error(reply, ENOSYS);
            }
            error = translator->operations.lseek(
                translator->operation_context, descriptor->resource,
                (int64_t)request->arguments[1], (int)request->arguments[2],
                &result);
            break;
        case CORDIAL_LINUX_SYS_CLOSE:
            if (translator->operations.close == NULL) {
                return translated_error(reply, ENOSYS);
            }
            error = translator->operations.close(
                translator->operation_context, descriptor->resource);
            if (error == 0) {
                memset(descriptor, 0, sizeof(*descriptor));
            }
            break;
        default:
            return 0;
    }
    return error == 0 ? translated_value(reply, result)
                      : translated_error(reply, error);
}
