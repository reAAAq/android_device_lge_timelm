// SPDX-License-Identifier: Apache-2.0
// Exercise the downstream msm_vidc and ION interfaces. See tests/README.md.
#define WIDTH 384
#define HEIGHT 256
#include "vidc-queue.h"

static int check_luma(struct queue *q)
{
    struct v4l2_plane p[2] = {{0}};
    struct v4l2_buffer b = {
        .type = q->type, .memory = V4L2_MEMORY_USERPTR,
        .m.userptr = (uintptr_t)p, .length = q->planes
    };
    CHECK(ioctl(video, VIDIOC_DQBUF, &b));
    printf("capture index=%u flags=%#x bytes=%u\n", b.index, b.flags, p[0].bytesused);
    if (b.index >= q->count || q->stride < WIDTH || q->stride > q->len[0] / HEIGHT ||
        p[0].bytesused < q->stride * HEIGHT || b.flags & V4L2_BUF_FLAG_ERROR) return 1;
    const unsigned char *y = q->map[b.index][0].data;
    unsigned bad = 0;
    for (unsigned row = 0; row < HEIGHT; row++) {
        for (unsigned x = 0; x < WIDTH; x++) {
            int expected = x < WIDTH / 2 ? 16 : 235;
            if (abs(y[row * q->stride + x] - expected) > 3) ++bad;
        }
    }
    printf("H.264 to NV12 luma samples=%u mismatches=%u\n", WIDTH * HEIGHT, bad);
    return bad != 0;
}

int main(int argc, char **argv)
{
    struct queue coded = { .type = OUTPUT }, decoded = { .type = CAPTURE };
    if (argc != 2) return 2;
    setvbuf(stdout, NULL, _IONBF, 0);
    int file;
    CHECK(file = open(argv[1], O_RDONLY));
    CHECK(ion = open("/dev/ion", O_RDWR));
    CHECK(video = open("/dev/video32", O_RDWR | O_NONBLOCK));
    configure(&coded, V4L2_PIX_FMT_H264);
    configure(&decoded, V4L2_PIX_FMT_NV12);
    allocate(&coded, 6);
    allocate(&decoded, 12);
    unsigned char data[16384];
    ssize_t size = read(file, data, sizeof(data));
    if (size <= 0 || size >= (ssize_t)sizeof(data) || (size_t)size > coded.len[0]) return 2;
    CHECK(ioctl(video, VIDIOC_STREAMON, &coded.type));
    CHECK(ioctl(video, VIDIOC_STREAMON, &decoded.type));
    for (unsigned i = 0; i < decoded.count; i++) submit(&decoded, i, 0, 0);
    for (unsigned i = 0; i < coded.count; i++) {
        memcpy(coded.map[i][0].data, data, size);
        submit(&coded, i, (unsigned)size, i);
    }
    struct pollfd fd = {video, POLLIN, 0};
    int rc = poll(&fd, 1, 3500);
    printf("capture poll=%d events=%x\n", rc, fd.revents);
    int failed = rc < 1 || !(fd.revents & POLLIN) || check_luma(&decoded);
    CHECK(ioctl(video, VIDIOC_STREAMOFF, &coded.type));
    CHECK(ioctl(video, VIDIOC_STREAMOFF, &decoded.type));
    close(video);
    close(ion);
    close(file);
    if (!failed) puts("PASS Venus hardware decode");
    return failed;
}
