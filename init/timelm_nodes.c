// SPDX-License-Identifier: Apache-2.0
// Complete board setup after ueventd coldplug.
#include <dirent.h>
#include <errno.h>
#include <string.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

/* SMB5 reports a PC source through pc_port/online and negotiated power
 * through usb/online. BatteryService ignores the modern USB_PD class. Let it track
 * the second path as a charger without replacing either live online bit.
 * usb/real_type continues to report the negotiated protocol.
 */
static void publish_charger(void)
{
    const char *target = "/sys/class/power_supply/usb/type";
    const char *label = "/dev/.timelm-mains";
    char type[24];
    int fd, ok;
    FILE *f;
    if (access("/sys/class/power_supply/pc_port/online", R_OK) ||
        access("/sys/class/power_supply/usb/online", R_OK))
        return;
    f = fopen(target, "r");
    if (!f) return;
    ok = fscanf(f, "%23s", type);
    fclose(f);
    if (ok != 1 || strcmp(type, "USB_PD")) return;

    fd = open(label, O_WRONLY | O_CREAT | O_EXCL, 0444);
    if (fd < 0) return;
    ok = write(fd, "Mains\n", 6) == 6;
    if (close(fd) || !ok || mount(label, target, NULL, MS_BIND, NULL))
        unlink(label);
}

/* CM9 ueventd handles misc nodes. binderfs additionally requires a mount. */
static int binder_node(void)
{
    if (!access("/dev/binder", F_OK)) return 0;
    if (mkdir("/dev/binderfs", 0755) && errno != EEXIST) return -1;
    if (mount("binder", "/dev/binderfs", "binder", 0, NULL) && errno != EBUSY)
        return -1;
    if (chmod("/dev/binderfs/binder", 0666)) return -1;
    return symlink("binderfs/binder", "/dev/binder");
}

int main(void)
{
    umask(0);
    publish_charger();
    const char *bl = "/sys/class/backlight/panel0-backlight/brightness";
    if (!chown(bl, 1000, 1000)) chmod(bl, 0660);
    return binder_node() ? 1 : 0;
}
