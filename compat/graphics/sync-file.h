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
 * Android 4.2 expects the staging sync ABI. KGSL emits sync_file fds. */
struct timelm_merge_data {
    char name[32];
    int32_t fd2, fence;
    uint32_t flags, pad;
};

static int64_t timelm_clock_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

static int timelm_sync_ioctl(int fd, unsigned long op, void *arg)
{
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
