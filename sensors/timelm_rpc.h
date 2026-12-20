// SPDX-License-Identifier: GPL-3.0-or-later
/* LP64 sensor-service adapter for the LOS 4.19 adsprpc_shared.h ABI.
 * The mainline interface has larger argument entries and different commands.
 * Use only buffer arguments and the dedicated sensor process domain. */
#pragma once
#include <stdint.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <misc/fastrpc.h>

struct tl_rpc_init {
    uint32_t flags;
    uintptr_t file;
    uint32_t filelen;
    int32_t filefd;
    uintptr_t mem;
    uint32_t memlen;
    int32_t memfd;
};
struct tl_rpc_buffer { uint64_t ptr, length; };
_Static_assert(sizeof(struct tl_rpc_init) == 40, "requires LP64");
_Static_assert(sizeof(struct fastrpc_invoke) == 16, "invoke layout");
_Static_assert(sizeof(struct fastrpc_req_mmap) == 32, "mapping layout");

static inline int tl_attach_sensor(int fd)
{
    uint32_t domain = 2; /* SDSP */
    struct tl_rpc_init init = { .flags = 3 }; /* FASTRPC_INIT_ATTACH_SENSORS */
    if (ioctl(fd, _IOWR('R', 8, uint32_t), &domain) < 0) return -1;
    return ioctl(fd, _IOWR('R', 6, struct tl_rpc_init), &init);
}

static inline int tl_invoke(int fd, struct fastrpc_invoke *in)
{
    struct fastrpc_invoke request = *in;
    struct fastrpc_invoke_args *args = (void *)(uintptr_t)in->args;
    unsigned int count = ((in->sc >> 16) & 255) + ((in->sc >> 8) & 255);
    if ((in->sc & 255) || count > 64) {
        errno = EINVAL;
        return -1;
    }
    struct tl_rpc_buffer buf[64];
    for (unsigned i = 0; i < count; ++i) {
        buf[i].ptr = args[i].ptr;
        buf[i].length = args[i].length;
    }
    request.args = (uintptr_t)buf;
    return ioctl(fd, _IOWR('R', 1, struct fastrpc_invoke), &request);
}

static inline int tl_mmap(int fd, struct fastrpc_req_mmap *map)
{
    return ioctl(fd, _IOWR('R', 2, struct fastrpc_req_mmap), map);
}
