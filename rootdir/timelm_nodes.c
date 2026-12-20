// SPDX-License-Identifier: Apache-2.0
// Early CM7 userspace on timelm. Character devices, binderfs and charger classification.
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

static int node(const char *path, mode_t mode, int major_id, int minor_id)
{
    if (mknod(path, S_IFCHR | mode, makedev(major_id, minor_id)) < 0)
        return -1;
    return chmod(path, mode);
}

static int misc_node(const char *path, const char *sysfs, mode_t mode)
{
    int major_id, minor_id;
    FILE *f = fopen(sysfs, "r");
    if (!f)
        return -1;
    int n = fscanf(f, "%d:%d", &major_id, &minor_id);
    fclose(f);
    if (n != 2)
        return -1;
    return node(path, mode, major_id, minor_id);
}

/* Device numbers are assigned dynamically. Keep raw peripherals private
 * until a HAL claims them. /dev/alarm checks write access in the driver. */
static void publish_peripherals(void)
{
    static const struct {
        const char *name;
        const char *sys;
        uid_t owner;
        gid_t group;
        mode_t mode;
    } devices[] = {
        {"kgsl-3d0", "kgsl/kgsl-3d0", 0, 1003, 0660},
        {"ion",      "misc/ion",      0, 1003, 0660},
        {"video32",  "video4linux/video32", 0, 1013, 0660},
        {"video33",  "video4linux/video33", 0, 1013, 0660},
        {"rtc0",     "rtc/rtc0",    0, 1000, 0640},
        {"pn547",    "misc/pn547",  0, 1027, 0660},
        {"alarm",    "misc/alarm",  0, 1000, 0664},
    };
    unsigned i;
    for (i = 0; i < sizeof(devices) / sizeof(devices[0]); ++i) {
        char path[64], sys[128];
        snprintf(path, sizeof(path), "/dev/%s", devices[i].name);
        snprintf(sys, sizeof(sys), "/sys/class/%s/dev", devices[i].sys);
        if (!misc_node(path, sys, 0600) &&
            !chown(path, devices[i].owner, devices[i].group))
            chmod(path, devices[i].mode);
    }
}

/* Reserve event0 for the type-A touch bridge. Linux event numbers vary. */
static void publish_keys(void)
{
    DIR *d = opendir("/sys/class/input");
    struct dirent *e;
    if (!d) return;
    mkdir("/dev/input", 0755);
    while ((e = readdir(d))) {
        char sys[128], name[64], path[32];
        int index, slot;
        if (sscanf(e->d_name, "event%d", &index) != 1 || index < 0) continue;
        snprintf(sys, sizeof(sys), "/sys/class/input/event%d/device/name", index);
        FILE *f = fopen(sys, "r");
        if (!f) continue;
        int ok = fscanf(f, "%63s", name);
        fclose(f);
        if (ok != 1) continue;
        if (!strcmp(name, "qpnp_pon")) slot = 1;
        else if (!strcmp(name, "gpio-keys")) slot = 2;
        else continue;
        snprintf(sys, sizeof(sys), "/sys/class/input/event%d/dev", index);
        snprintf(path, sizeof(path), "/dev/input/event%d", slot);
        if (!misc_node(path, sys, 0600)) {
            if (!chown(path, 1000, 1004)) chmod(path, 0660);
        }
    }
    closedir(d);
}

/* SMB5 reports a PC source through pc_port/online and negotiated power
 * through usb/online. CM7 ignores the modern USB_PD class. Let it track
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

static int binder_node(void)
{
    if (mkdir("/dev/binderfs", 0755) != 0)
        return -1;
    if (mount("binder", "/dev/binderfs", "binder", 0, NULL) != 0)
        return misc_node("/dev/binder", "/sys/class/misc/binder/dev", 0666);
    if (chmod("/dev/binderfs/binder", 0666) != 0)
        return -1;
    return symlink("binderfs/binder", "/dev/binder");
}

int main(void)
{
    umask(0);
    if (node("/dev/null", 0666, 1, 3) ||
        node("/dev/zero", 0666, 1, 5) ||
        node("/dev/random", 0666, 1, 8) ||
        node("/dev/urandom", 0666, 1, 9) ||
        node("/dev/tty", 0666, 5, 0) ||
        node("/dev/ptmx", 0666, 5, 2) ||
        misc_node("/dev/ashmem", "/sys/class/misc/ashmem/dev", 0666) ||
        binder_node())
        return 1;
    publish_peripherals();
    publish_keys();
    publish_charger();
    if (!misc_node("/dev/tspdrv", "/sys/class/misc/tspdrv/dev", 0600))
        chown("/dev/tspdrv", 1000, 1000);
    const char *bl = "/sys/class/backlight/panel0-backlight/brightness";
    if (!chown(bl, 1000, 1000)) chmod(bl, 0660);
    int fd = open("/dev/.coldboot_done", O_CREAT | O_WRONLY, 0600);
    if (fd < 0)
        return 1;
    return close(fd) != 0;
}
