// SPDX-License-Identifier: Apache-2.0
// This kernel has no Android logger. KitKat checks inherited descriptors
// before fork and permits character devices at the standard log paths.
// Bind a raw PTY slave at each missing endpoint. Drain its master into
// bounded root-only files. This is a write sink, not a logger ioctl API.
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

static int drain(int master, const char *name)
{
    char path[64], previous[64], block[4096];
    snprintf(path, sizeof(path), "/run/%s.log", name);
    snprintf(previous, sizeof(previous), "/run/%s.previous", name);
    for (;;) {
        int file = open(path, O_WRONLY | O_CREAT | O_NOFOLLOW | O_TRUNC, 0600);
        int left = 2 * 1024 * 1024;
        if (file < 0) return -1;
        while (left) {
            int used = 0;
            int n = TEMP_FAILURE_RETRY(read(master, block,
                    left < (int)sizeof(block) ? (size_t)left : sizeof(block)));
            if (n <= 0) return -1;
            while (used < n) {
                int w = TEMP_FAILURE_RETRY(write(file, block + used, n - used));
                if (w <= 0) return -1;
                used += w;
            }
            left -= n;
        }
        if (close(file) || rename(path, previous)) return -1;
    }
}

static int channel(const char *name)
{
    char path[64], pts[64];
    int index, unlocked = 0, master, slave, target;
    struct termios attr;
    pid_t pid;
    snprintf(path, sizeof(path), "/dev/log/%s", name);
    if (!access(path, F_OK)) return 0;
    master = open("/dev/ptmx", O_RDWR | O_NOCTTY);
    if (master < 0 || ioctl(master, TIOCGPTN, &index) ||
        ioctl(master, TIOCSPTLCK, &unlocked)) return -1;
    snprintf(pts, sizeof(pts), "/dev/pts/%d", index);
    slave = open(pts, O_RDWR | O_NOCTTY);
    if (slave < 0 || tcgetattr(slave, &attr)) return -1;
    cfmakeraw(&attr);
    if (tcsetattr(slave, TCSANOW, &attr) || fchmod(slave, 0622)) return -1;
    target = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (target < 0 || close(target) || mount(pts, path, NULL, MS_BIND, NULL))
        return -1;
    pid = fork();
    if (pid < 0) return -1;
    // Hold the slave open between clients to prevent EIO on the master.
    if (!pid) _exit(drain(master, name) ? 1 : 0);
    close(slave);
    close(master);
    return 0;
}

int main(void)
{
    umask(077);
    return channel("main") || channel("radio") || channel("events") || channel("system");
}
