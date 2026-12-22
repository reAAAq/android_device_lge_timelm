/* SPDX-License-Identifier: Apache-2.0 */
#ifndef TIMELM_SYNC_FILE_H
#define TIMELM_SYNC_FILE_H
#include <errno.h>
#include <unistd.h>
#include <poll.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <sys/ioctl.h>
#include <linux/sync.h>

/* Only force-included when building this product's libsync/sync.o.
 * KitKat expects the staging sync ABI. KGSL emits sync_file fds. */
struct timelm_merge_data {
    char name[32];
    int32_t fd2, fence;
    uint32_t flags, pad;
};

/* The modern file-info ioctl takes an array of points. KitKat's libsync
 * allocates a single 4096-byte record and iterates points by their length.
 * Keep the entire sync_file (including merged fences) in one snapshot. */
struct timelm_fence_info {
    char obj_name[32], driver_name[32];
    int32_t status;
    uint32_t flags;
    uint64_t timestamp_ns;
};

struct timelm_file_info {
    char name[32];
    int32_t status;
    uint32_t flags, num_fences, pad;
    uint64_t points;
};

static int timelm_fence_info_ioctl(int fd, struct sync_fence_info_data *old)
{
    typedef char same_stride[sizeof(struct timelm_fence_info) ==
                             sizeof(struct sync_pt_info) ? 1 : -1];
    struct timelm_file_info file = { 0 };
    uint32_t i, capacity;
    (void)sizeof(same_stride);
    if (old->len < sizeof(*old) + sizeof(struct sync_pt_info)) {
        errno = ENOSPC;
        return -1;
    }
    capacity = (old->len - sizeof(*old)) / sizeof(struct sync_pt_info);
    file.num_fences = capacity;
    file.points = (uintptr_t)old->pt_info;
    if (ioctl(fd, _IOWR('>', 4, struct timelm_file_info), &file) < 0)
        return -1;
    if (file.num_fences > capacity) {
        errno = EOVERFLOW;
        return -1;
    }
    old->len = sizeof(*old) + file.num_fences * sizeof(struct sync_pt_info);
    memcpy(old->name, file.name, sizeof(old->name));
    old->status = file.status;
    for (i = 0; i < file.num_fences; i++) {
        struct timelm_fence_info src;
        struct sync_pt_info *dst = (struct sync_pt_info *)old->pt_info + i;
        /* Both layouts occupy 80 bytes, but only the old one starts with
         * a length. Save this point before rewriting it in place. */
        memcpy(&src, dst, sizeof(src));
        dst->len = sizeof(*dst);
        memcpy(dst->obj_name, src.obj_name, sizeof(dst->obj_name));
        memcpy(dst->driver_name, src.driver_name, sizeof(dst->driver_name));
        dst->status = src.status;
        dst->timestamp_ns = src.timestamp_ns;
    }
    return 0;
}

static int64_t timelm_clock_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

static int timelm_sync_ioctl(int fd, unsigned long op, void *arg)
{
    if (op == SYNC_IOC_FENCE_INFO)
        return timelm_fence_info_ioctl(fd, arg);
    if (op == SYNC_IOC_WAIT) {
        struct pollfd p = {fd, POLLIN, 0};
        int ms = *(int32_t *)arg;
        int64_t end = ms < 0 ? 0 : timelm_clock_ms() + ms;
        if (fd < 0) { errno = EBADF; return -1; }
        for (;;) {
            int rc = poll(&p, 1, ms);
            if (rc > 0) {
                if ((p.revents & (POLLIN | POLLERR | POLLNVAL)) == POLLIN) return 0;
                errno = EINVAL;
                return -1;
            }
            if (rc < 0 && errno != EINTR) return -1;
            if (ms >= 0) ms = end - timelm_clock_ms();
            if (!rc || (end && ms <= 0)) { errno = ETIME; return -1; }
        }
    }
    if (op == SYNC_IOC_MERGE) {
        struct sync_merge_data *old = arg;
        struct timelm_merge_data m = { .fd2 = old->fd2, .fence = -1 };
        strlcpy(m.name, old->name, sizeof(m.name));
        int rc = ioctl(fd, _IOWR('>', 3, struct timelm_merge_data), &m);
        if (!rc) old->fence = m.fence;
        return rc;
    }
    return ioctl(fd, op, arg);
}
#define ioctl(fd, op, arg) timelm_sync_ioctl(fd, op, arg)
#endif
