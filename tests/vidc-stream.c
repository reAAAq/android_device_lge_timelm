// SPDX-License-Identifier: Apache-2.0
// Verify a continuous baseline stream, including reference pictures.
static unsigned frame_width, frame_height;
#define WIDTH frame_width
#define HEIGHT frame_height
#define FRAMES 120
#include "vidc-queue.h"
#include <zlib.h>

struct sample {
    uint32_t length, luma, chroma;
};
static struct sample expected[FRAMES];
static FILE *input;
static unsigned sent, received;

static void enqueue(struct queue *q, unsigned i)
{
    struct sample s;
    if (sent == FRAMES && fseek(input, 16, SEEK_SET)) exit(2);
    if (fread(&s, sizeof(s), 1, input) != 1 || !s.length ||
        s.length > q->len[0] ||
        fread(q->map[i][0].data, s.length, 1, input) != 1) {
        fprintf(stderr, "Bad input at access unit %u\n", sent);
        exit(2);
    }
    if (sent < FRAMES) expected[sent] = s;
    submit(q, i, s.length, sent++);
}

static uint32_t checksum(const unsigned char *ptr, unsigned stride, unsigned rows)
{
    uLong sum = crc32(0, Z_NULL, 0);
    for (unsigned row = 0; row < rows; row++)
        sum = crc32(sum, ptr + row * stride, WIDTH);
    return (uint32_t)sum;
}

static void dequeue(struct queue *q)
{
    struct v4l2_plane p[2] = {{0}};
    struct v4l2_buffer b = {
        .type = q->type, .memory = V4L2_MEMORY_USERPTR,
        .m.userptr = (uintptr_t)p, .length = q->planes
    };
    if (ioctl(video, VIDIOC_DQBUF, &b) < 0) {
        if (errno == EAGAIN) return;
        perror("VIDIOC_DQBUF");
        exit(1);
    }
    if (b.index >= q->count || (b.flags & V4L2_BUF_FLAG_ERROR)) {
        printf("queue=%u index=%u flags=%x\n", q->type, b.index, b.flags);
        exit(1);
    }
    if (q->type == OUTPUT) {
        enqueue(q, b.index);
        return;
    }
    unsigned bytes = q->stride * (q->rows + HEIGHT / 2);
    if (p[0].bytesused < bytes || p[0].bytesused > q->len[0] || received >= sent)
        exit(1);
    const unsigned char *y = q->map[b.index][0].data;
    uint32_t cy = checksum(y, q->stride, HEIGHT);
    uint32_t cc = checksum(y + q->stride * q->rows, q->stride, HEIGHT / 2);
    if (cy != expected[received].luma || cc != expected[received].chroma) {
        printf("Mismatch at frame %u Y=%08x/%08x UV=%08x/%08x\n", received,
               cy, expected[received].luma, cc, expected[received].chroma);
        exit(1);
    }
    if (++received % 30 == 0)
        printf("NV12 checked=%u Y=%08x UV=%08x\n", received, cy, cc);
    submit(q, b.index, 0, 0);
}

int main(int argc, char **argv)
{
    uint32_t header[4];
    struct queue coded = { .type = OUTPUT }, decoded = { .type = CAPTURE };
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc != 2 || !(input = fopen(argv[1], "rb")) ||
        fread(header, sizeof(header), 1, input) != 1 ||
        memcmp(header, "V60Y", 4) || header[3] != FRAMES) return 2;
    frame_width = header[1];
    frame_height = header[2];
    if (!(WIDTH == 1280 && HEIGHT == 720) &&
        !(WIDTH == 1920 && HEIGHT == 1080)) return 2;
    CHECK(ion = open("/dev/ion", O_RDWR));
    CHECK(video = open("/dev/video32", O_RDWR | O_NONBLOCK));
    configure(&coded, V4L2_PIX_FMT_H264);
    configure(&decoded, V4L2_PIX_FMT_NV12);
    printf("NV12 %ux%u stride=%u scanlines=%u\n", WIDTH, HEIGHT,
           decoded.stride, decoded.rows);
    if (decoded.stride < WIDTH || decoded.rows < HEIGHT ||
        decoded.rows + HEIGHT / 2 > decoded.len[0] / decoded.stride) return 1;
    allocate(&coded, 6);
    allocate(&decoded, 12);
    CHECK(ioctl(video, VIDIOC_STREAMON, &coded.type));
    CHECK(ioctl(video, VIDIOC_STREAMON, &decoded.type));
    for (unsigned i = 0; i < decoded.count; i++) submit(&decoded, i, 0, 0);
    for (unsigned i = 0; i < coded.count; i++) enqueue(&coded, i);
    /* Additional input starts with an IDR and drains delayed output. */
    for (unsigned tries = 0; received < FRAMES && tries < 2000; tries++) {
        struct pollfd fd = {video, POLLIN, 0};
        if (sent < FRAMES + coded.count) fd.events |= POLLOUT;
        if (poll(&fd, 1, 3000) <= 0 || (fd.revents & (POLLERR | POLLHUP | POLLNVAL))) {
            printf("Decoder stalled sent=%u received=%u events=%x\n", sent, received, fd.revents);
            break;
        }
        if (fd.revents & POLLIN) dequeue(&decoded);
        if (fd.revents & POLLOUT) dequeue(&coded);
    }
    CHECK(ioctl(video, VIDIOC_STREAMOFF, &coded.type));
    CHECK(ioctl(video, VIDIOC_STREAMOFF, &decoded.type));
    close(video);
    close(ion);
    fclose(input);
    if (received != FRAMES) return 1;
    printf("PASS ARM32 Venus H.264 %up 120 frames, 240 plane checks\n", HEIGHT);
    return 0;
}
