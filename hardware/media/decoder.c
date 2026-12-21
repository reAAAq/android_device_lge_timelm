// SPDX-License-Identifier: Apache-2.0
// KitKat ARM32 to Kona msm_vidc. The downstream driver takes DMA-BUF
// descriptors in the reserved plane fields, even in USERPTR mode.
#include "decoder.h"
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include "vidc-compat.h"

enum { MAX_SLOTS=24, EOS=0x02000000, CONFIG=0x00020000 };
struct ion_alloc { uint64_t size; uint32_t heap, flags, fd, unused; };
struct plane { uint8_t *ptr; int fd; };
struct queue {
    unsigned type, count, planes, length[2], stride, rows;
    struct plane map[MAX_SLOTS][2];
};
struct decoder {
    int video, ion;
    unsigned w, h, queued;
    int empty_eos;
    struct queue coded, decoded;
};

static int setup(struct decoder *d, struct queue *q, unsigned type, unsigned format, unsigned count)
{
    q->type = type;
    struct v4l2_format f = { .type=type };
    struct v4l2_pix_format_mplane *p = (void *)f.fmt.raw_data;
    unsigned coded = (d->h+15u)&~15u;
    p->width=d->w;
    p->height=coded;
    p->field=V4L2_FIELD_NONE;
    p->pixelformat=format;
    if (ioctl(d->video, VIDIOC_S_FMT, &f) || ioctl(d->video, VIDIOC_G_FMT, &f) ||
        p->width!=d->w || p->height!=coded || p->pixelformat!=format ||
        !p->num_planes || p->num_planes>2) return -1;
    q->planes=p->num_planes;
    // The newer UAPI has a 32-bit pitch and a downstream scanline field.
    uint16_t rows;
    memcpy(&q->stride, (uint8_t *)p->plane_fmt+4, 4);
    memcpy(&rows, (uint8_t *)p->plane_fmt+8, 2);
    q->rows=rows;
    struct v4l2_requestbuffers req = { .type=type, .count=count, .memory=V4L2_MEMORY_USERPTR };
    if (ioctl(d->video, VIDIOC_REQBUFS, &req) || !req.count || req.count>MAX_SLOTS) return -1;
    q->count=req.count;
    for (unsigned j=0; j<q->planes; j++) {
        unsigned len=p->plane_fmt[j].sizeimage;
        if ((!j && !len) || len>8u*1024*1024) return -1;
        q->length[j]=len;
        for (unsigned i=0; i<q->count; i++) {
            struct ion_alloc a = { .size=len ? (len+4095)&~4095u : 4096, .heap=1u<<25 };
            if (ioctl(d->ion, _IOWR('I', 0, struct ion_alloc), &a)) return -1;
            struct plane *b=&q->map[i][j];
            b->ptr=mmap(NULL, a.size, PROT_READ|PROT_WRITE, MAP_SHARED, a.fd, 0);
            if (b->ptr==MAP_FAILED) { close(a.fd); b->ptr=NULL; return -1; }
            b->fd=a.fd;
        }
    }
    return 0;
}

static int push(struct decoder *d, struct queue *q, unsigned i, unsigned used,
                int64_t us, unsigned flags)
{
    struct v4l2_plane p[2]={{0}};
    struct v4l2_buffer b={.type=q->type, .index=i, .memory=V4L2_MEMORY_USERPTR,
        .m.userptr=(uintptr_t)p, .length=q->planes, .flags=flags};
    for (unsigned j=0; j<q->planes; j++) {
        p[j].length=q->length[j];
        p[j].m.userptr=(uintptr_t)q->map[i][j].ptr;
        p[j].reserved[0]=q->map[i][j].fd;
    }
    p[0].bytesused=used;
    b.timestamp.tv_sec=us/1000000;
    b.timestamp.tv_usec=us%1000000;
    return ioctl(d->video, VIDIOC_QBUF, &b);
}

static void drop(struct queue *q)
{
    for (unsigned i=0; i<q->count; ++i) for (unsigned j=0; j<q->planes; ++j) {
        struct plane *b=&q->map[i][j];
        if (!b->ptr) continue;
        munmap(b->ptr, q->length[j] ? q->length[j] : 4096);
        close(b->fd);
    }
}

void venus_close(struct decoder *d)
{
    if (!d) return;
    if (d->video>=0) {
        if (d->coded.count) ioctl(d->video, VIDIOC_STREAMOFF, &d->coded.type);
        if (d->decoded.count) ioctl(d->video, VIDIOC_STREAMOFF, &d->decoded.type);
        close(d->video);
    }
    drop(&d->coded);
    drop(&d->decoded);
    if (d->ion>=0) close(d->ion);
    free(d);
}

struct decoder *venus_open(unsigned w, unsigned h)
{
    if (!w || !h || (w|h)&1 || w>1920 || h>1080) return NULL;
    struct decoder *d=calloc(1,sizeof(*d));
    if (!d) return NULL;
    d->w=w;
    d->h=h;
    d->video=open("/dev/video32",O_RDWR|O_NONBLOCK|O_CLOEXEC);
    d->ion=open("/dev/ion",O_RDWR|O_CLOEXEC);
    struct queue *q=&d->decoded;
    if (d->ion<0 || d->video<0 ||
        setup(d,&d->coded,V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,V4L2_PIX_FMT_H264,6) ||
        setup(d,q,V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,V4L2_PIX_FMT_NV12,12) ||
        q->stride<w || q->rows<h || q->rows+h/2>q->length[0]/q->stride ||
        ioctl(d->video,VIDIOC_STREAMON,&d->coded.type) ||
        ioctl(d->video,VIDIOC_STREAMON,&q->type)) goto fail;
    for (unsigned i=0;i<q->count;i++) if (push(d,q,i,0,0,0)) goto fail;
    return d;
fail:
    venus_close(d);
    return NULL;
}

int venus_send(struct decoder *d, const void *src, size_t size, int64_t us, int config, int eos)
{
    struct queue *q=&d->coded;
    if (size>q->length[0] || (size && !src)) return -1;
    unsigned i;
    if (d->queued<q->count) i=d->queued++;
    else {
        struct v4l2_plane p[2]={{0}};
        struct v4l2_buffer b={.type=q->type,.length=q->planes,.m.userptr=(uintptr_t)p,
            .memory=V4L2_MEMORY_USERPTR};
        if (ioctl(d->video,VIDIOC_DQBUF,&b)) return errno==EAGAIN ? 0 : -1;
        if (b.index>=q->count || (b.flags&V4L2_BUF_FLAG_ERROR)) return -1;
        i=b.index;
    }
    if (size) memcpy(q->map[i][0].ptr,src,size);
    if (eos) d->empty_eos=!size;
    return push(d,q,i,size,us,(config?CONFIG:0)|(eos?EOS:0)) ? -1 : 1;
}

int venus_read(struct decoder *d, uint8_t *dst, size_t capacity, int64_t *us, int *eos)
{
    struct queue *q=&d->decoded;
    struct v4l2_plane p[2]={{0}};
    struct v4l2_buffer b={.type=q->type,.length=q->planes,.m.userptr=(uintptr_t)p,
        .memory=V4L2_MEMORY_USERPTR};
    if (ioctl(d->video,VIDIOC_DQBUF,&b)) return errno==EAGAIN ? 0 : -1;
    if (b.index>=q->count || (b.flags&V4L2_BUF_FLAG_ERROR)) return -1;
    *us=b.timestamp.tv_sec*1000000LL+b.timestamp.tv_usec;
    *eos=!!(b.flags&EOS);
    // Kona reports a full CAPTURE allocation even for an empty EOS packet.
    // Avoid exporting the preceding picture again as a new video frame.
    if (*eos && (d->empty_eos || !p[0].bytesused)) return 2;
    const unsigned w=d->w, h=d->h;
    if (p[0].data_offset || p[0].bytesused>q->length[0] ||
        p[0].bytesused<q->stride*(q->rows+h/2) || capacity<w*h*3/2) return -1;
    const uint8_t *src=q->map[b.index][0].ptr;
    for (unsigned y=0;y<h;y++) memcpy(dst+w*y,src+y*q->stride,w);
    const uint8_t *uv=src+q->rows*q->stride;
    uint8_t *u=dst+w*h, *v=u+w*h/4;
    for (unsigned y=0;y<h/2;y++) for (unsigned x=0;x<w;x+=2) {
        *u++=uv[y*q->stride+x];
        *v++=uv[y*q->stride+x+1];
    }
    if (!*eos && push(d,q,b.index,0,0,0)) return -1;
    return 1;
}

int venus_wait(struct decoder *d, int input)
{
    struct pollfd f={d->video,POLLIN | (input?POLLOUT:0),0};
    int n;
    do { n=poll(&f,1,1500); } while (n<0 && errno==EINTR);
    return n>0 && !(f.revents&(POLLERR|POLLHUP|POLLNVAL)) ? 0 : -1;
}
