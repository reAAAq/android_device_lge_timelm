// SPDX-License-Identifier: Apache-2.0
// Exercise the downstream msm_vidc and ION interfaces. See tests/README.md.
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <linux/videodev2.h>
#include "vidc-compat.h"

#define WIDTH 384
#define HEIGHT 256
#define OUTPUT V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE
#define CAPTURE V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE
#define MAX_ALLOC (8U * 1024 * 1024)
#define CHECK(call) do { if ((call) < 0) { perror(#call); exit(1); } } while (0)
struct ion_alloc { uint64_t size; uint32_t heap, flags, fd, unused; };
#define TL_ALLOC _IOWR('I', 0, struct ion_alloc)
struct plane { void *data; int fd; };
struct queue {
    unsigned type, count, planes, stride, len[2];
    struct plane map[24][2];
};
static int ion, video;

static void configure(struct queue *q, unsigned format)
{
    struct v4l2_format f = { .type = q->type };
    struct v4l2_pix_format_mplane *p = (void *)f.fmt.raw_data;
    p->width = WIDTH;
    p->height = HEIGHT;
    p->pixelformat = format;
    p->field = V4L2_FIELD_NONE;
    CHECK(ioctl(video, VIDIOC_S_FMT, &f));
    CHECK(ioctl(video, VIDIOC_G_FMT, &f));
    if (p->pixelformat != format || p->width != WIDTH || p->height != HEIGHT ||
        p->num_planes > 2 || !p->num_planes) exit(1);
    q->planes = p->num_planes;
    q->stride = p->plane_fmt[0].bytesperline;
    for (unsigned j = 0; j < q->planes; j++) {
        q->len[j] = p->plane_fmt[j].sizeimage;
        printf("queue=%u plane=%u bytes=%u stride=%u\n", q->type, j, q->len[j], q->stride);
        if ((!j && !q->len[j]) || q->len[j] > MAX_ALLOC) exit(1);
    }
}

static void allocate(struct queue *q, unsigned count)
{
    struct v4l2_requestbuffers req = {
        .type = q->type, .count = count, .memory = V4L2_MEMORY_USERPTR
    };
    CHECK(ioctl(video, VIDIOC_REQBUFS, &req));
    q->count = req.count;
    printf("queue=%u buffers=%u\n", q->type, q->count);
    if (!q->count || q->count > 24) exit(1);
    for (unsigned i = 0; i < q->count; i++) {
        for (unsigned j = 0; j < q->planes; j++) {
            unsigned bytes = (q->len[j] + 4095) & ~4095u;
            if (!bytes) bytes = 4096;
            struct ion_alloc a = { .size = bytes, .heap = 1u << 25 };
            CHECK(ioctl(ion, TL_ALLOC, &a));
            struct plane *dest = &q->map[i][j];
            dest->fd = a.fd;
            dest->data = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, a.fd, 0);
            if (dest->data == MAP_FAILED) { perror("mmap"); exit(1); }
        }
    }
}

static void submit(struct queue *q, unsigned i, unsigned used)
{
    struct v4l2_plane planes[2] = {{0}};
    struct v4l2_buffer b = {
        .type = q->type, .memory = V4L2_MEMORY_USERPTR, .index = i,
        .m.userptr = (uintptr_t)planes, .length = q->planes
    };
    for (unsigned j = 0; j < q->planes; j++) {
        planes[j].length = q->len[j];
        planes[j].m.userptr = (uintptr_t)q->map[i][j].data;
        /* MSM_VIDC_BUFFER_FD and MSM_VIDC_DATA_OFFSET on downstream 4.19. */
        planes[j].reserved[0] = q->map[i][j].fd;
    }
    planes[0].bytesused = used;
    b.timestamp.tv_usec = 40000 * i;
    CHECK(ioctl(video, VIDIOC_QBUF, &b));
}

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
    for (unsigned i = 0; i < decoded.count; i++) submit(&decoded, i, 0);
    for (unsigned i = 0; i < coded.count; i++) {
        memcpy(coded.map[i][0].data, data, size);
        submit(&coded, i, (unsigned)size);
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
