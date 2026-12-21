// SPDX-License-Identifier: Apache-2.0
// KitKat adbd closes every FunctionFS descriptor on disconnect. The Kona
// kernel then unregisters the composite gadget. Reopening ep2 means the
// descriptors are ready again, but it does not rebind the controller.
#include <cutils/properties.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/inotify.h>
#include <unistd.h>

static void check_binding(void)
{
    // Leave all policy and writes to the init-owned configfs service.
    char first;
    int fd = open("/config/usb_gadget/timelm/UDC", O_RDONLY);
    if (fd < 0) return;
    ssize_t n = read(fd, &first, 1);
    close(fd);
    if (n == 1 && first == '\n' && !access("/dev/usb-ffs/adb/ep2", F_OK))
        property_set("ctl.start", "timelm_gadget");
}

int main(void)
{
    int fd = inotify_init();
    if (fd < 0 || inotify_add_watch(fd, "/dev/usb-ffs/adb", IN_OPEN) < 0)
        return 1;
    check_binding();
    for (;;) {
        union { struct inotify_event align; char bytes[1024]; } buf;
        ssize_t n = read(fd, buf.bytes, sizeof(buf.bytes));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return 1;
        int ready = 0;
        for (size_t offset = 0; offset < (size_t)n; ) {
            struct inotify_event *e = (struct inotify_event *)(buf.bytes + offset);
            if (e->mask & IN_IGNORED) return 1;
            if ((e->mask & IN_Q_OVERFLOW) ||
                    ((e->mask & IN_OPEN) && e->len && !strcmp(e->name, "ep2")))
                ready = 1;
            offset += sizeof(*e) + e->len;
        }
        if (ready) check_binding();
    }
}
