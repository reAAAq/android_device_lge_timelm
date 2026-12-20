// SPDX-License-Identifier: Apache-2.0
#include <fcntl.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/videodev2.h>

static int formats(int fd, int type)
{
    unsigned i;
    printf("V4L2 queue %d:", type);
    for (i = 0; i < 64; ++i) {
        struct v4l2_fmtdesc fmt = {0};
        fmt.type = type;
        fmt.index = i;
        if (ioctl(fd, VIDIOC_ENUM_FMT, &fmt)) break;
        printf(" %.4s", (char *)&fmt.pixelformat);
    }
    puts("");
    return i > 0 && i < 64;
}

int main(void)
{
    struct v4l2_capability caps = { .driver = {0} };
    int fd = open("/dev/video32", O_RDWR | O_NONBLOCK);
    if (fd < 0 || ioctl(fd, VIDIOC_QUERYCAP, &caps)) {
        perror("video32 query"); return 1;
    }
    printf("Video decoder %.16s %.32s\n", caps.driver, caps.card);
    /* V4L2_BUF_TYPE_{OUTPUT,CAPTURE}_MPLANE postdate the CM7 headers. */
    if (!formats(fd, 10) || !formats(fd, 9)) return 1;
    close(fd);
    puts("PASS ARM32 Venus decoder format enumeration");
    return 0;
}
