// SPDX-License-Identifier: Apache-2.0
// Early CM7 userspace on timelm. Only character devices and binderfs.
#include <errno.h>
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

static int misc_node(const char *path, const char *sysfs)
{
    int major_id, minor_id;
    FILE *f = fopen(sysfs, "r");
    if (!f)
        return -1;
    int n = fscanf(f, "%d:%d", &major_id, &minor_id);
    fclose(f);
    if (n != 2)
        return -1;
    return node(path, 0666, major_id, minor_id);
}

static int binder_node(void)
{
    if (mkdir("/dev/binderfs", 0755) != 0)
        return -1;
    if (mount("binder", "/dev/binderfs", "binder", 0, NULL) != 0)
        return misc_node("/dev/binder", "/sys/class/misc/binder/dev");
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
        misc_node("/dev/ashmem", "/sys/class/misc/ashmem/dev") ||
        binder_node())
        return 1;
    int fd = open("/dev/.coldboot_done", O_CREAT | O_WRONLY, 0600);
    if (fd < 0)
        return 1;
    return close(fd) != 0;
}
