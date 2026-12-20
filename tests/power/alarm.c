// SPDX-License-Identifier: Apache-2.0
/* ARM32 Gingerbread ioctl probe. Run before system_server claims the queue. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include <linux/android_alarm.h>

#define CHECK(x) do { if (!(x)) { perror(#x); return 1; } } while (0)
static long long ns(struct timespec t)
{
    return (long long)t.tv_sec * 1000000000LL + t.tv_nsec;
}
int main(void)
{
    int fd = open("/dev/alarm", O_RDWR);
    int ro = open("/dev/alarm", O_RDONLY);
    struct timespec t, after;
    int i;
    CHECK(fd >= 0 && ro >= 0);
    errno = 0;
    CHECK(ioctl(ro, ANDROID_ALARM_CLEAR(0)) == -1 && errno == EPERM);
    for (i=0; i<ANDROID_ALARM_TYPE_COUNT; ++i) {
        CHECK(ioctl(ro, ANDROID_ALARM_GET_TIME(i), &t) == 0);
        t.tv_nsec += 150000000;
        if (t.tv_nsec >= 1000000000) { t.tv_sec++; t.tv_nsec -= 1000000000; }
        CHECK(ioctl(fd, ANDROID_ALARM_SET(i), &t) == 0);
        CHECK(ioctl(fd, ANDROID_ALARM_CLEAR(i)) == 0);
        CHECK(ioctl(fd, ANDROID_ALARM_SET_AND_WAIT(i), &t) == (1 << i));
        CHECK(ioctl(ro, ANDROID_ALARM_GET_TIME(i), &after) == 0);
        CHECK(ns(after) >= ns(t) && ns(after)-ns(t) < 1000000000LL);
        printf("PASS alarm type=%d delay_us=%lld\n", i, (ns(after)-ns(t))/1000);
    }
    t.tv_nsec = 1000000000;
    CHECK(ioctl(fd, ANDROID_ALARM_SET(0), &t) < 0 && errno == EINVAL);
    CHECK(ioctl(fd, ANDROID_ALARM_SET(5), &t) < 0 && errno == ENOTTY);
    close(fd);
    close(ro);
    puts("PASS ARM32 alarm masks, deadlines, invalid commands and read-only access");
    return 0;
}
