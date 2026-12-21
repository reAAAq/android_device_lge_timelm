// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_VIDC_QUEUE_H
#define TIMELM_VIDC_QUEUE_H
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
#include "../../hardware/media/vidc-compat.h"

#define OUTPUT V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE
#define CAPTURE V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE
#define MAX_ALLOC (8U * 1024 * 1024)
#define CHECK(call) do { if ((call) < 0) { perror(#call); exit(1); } } while (0)
struct ion_alloc { uint64_t size; uint32_t heap, flags, fd, unused; };
#define TL_ALLOC _IOWR('I', 0, struct ion_alloc)
struct plane { void *data; int fd; };
struct queue {
    unsigned type, count, planes, stride, rows, len[2];
    struct plane map[24][2];
};
static int ion, video;

static void configure(struct queue *q, unsigned format)
{
    struct v4l2_format f = { .type = q->type };
    struct v4l2_pix_format_mplane *p = (void *)f.fmt.raw_data;
    p->width = WIDTH;
    /* An H.264 coded picture spans whole macroblock rows. */
    const unsigned coded_rows = (HEIGHT + 15u) & ~15u;
    p->height = coded_rows;
    p->pixelformat = format;
    p->field = V4L2_FIELD_NONE;
    CHECK(ioctl(video, VIDIOC_S_FMT, &f));
    CHECK(ioctl(video, VIDIOC_G_FMT, &f));
    if (p->pixelformat != format || p->width != WIDTH || p->height != coded_rows ||
        p->num_planes > 2 || !p->num_planes) exit(1);
    q->planes = p->num_planes;
    /* API 17 uses a 16-bit bytesperline. The 4.19 UAPI uses 32 bits
     * and puts the downstream scanline count at byte offset eight. */
    typedef char check_plane_format[sizeof(p->plane_fmt[0]) == 20 ? 1 : -1];
    (void)sizeof(check_plane_format);
    uint16_t rows;
    memcpy(&q->stride, (const uint8_t *)&p->plane_fmt[0] + 4, 4);
    memcpy(&rows, (const uint8_t *)&p->plane_fmt[0] + 8, 2);
    q->rows = rows;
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

static void submit(struct queue *q, unsigned i, unsigned used, unsigned sequence)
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
    b.timestamp.tv_sec = sequence / 30;
    b.timestamp.tv_usec = (sequence % 30) * 1000000 / 30;
    CHECK(ioctl(video, VIDIOC_QBUF, &b));
}

#endif
