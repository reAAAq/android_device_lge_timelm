// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_ION_H
#define TIMELM_ION_H
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <unistd.h>

// The target kernel uses the dma-buf ION ABI. CM9's headers predate it.
// Keep these definitions local to gralloc, with the same layout on ARM32.
namespace timelm {
struct IonAllocation {
    uint64_t length;
    uint32_t heapMask, flags, fd, reserved;
};
typedef char AssertIonABI[sizeof(IonAllocation)==24 ? 1 : -1];

static int allocateCached(size_t bytes) {
    int ion = open("/dev/ion", O_RDWR | O_CLOEXEC);
    if (ion < 0) return -errno;
    const unsigned systemHeap = 25, cached = 1;
    IonAllocation a = {bytes, 1u << systemHeap, cached, 0, 0};
    int result = ioctl(ion, _IOWR('I', 0, IonAllocation), &a) < 0 ? -errno : (int)a.fd;
    close(ion);
    return result;
}

// PixelFlinger reads the destination when blending. Keep it cached and
// hand ownership to the display only after the last CPU write.
static int cpuAccess(int fd, bool begin) {
    const uint64_t readWrite = 3, end = 4;
    uint64_t flags = readWrite | (begin ? 0 : end);
    int rc;
    do {
        rc = ioctl(fd, _IOW('b', 0, uint64_t), &flags);
    } while (rc < 0 && (errno == EINTR || errno == EAGAIN));
    return rc < 0 ? -errno : 0;
}
}
#endif
