// SPDX-License-Identifier: Apache-2.0
#include "wire.h"
#include "image.h"
#include <stdlib.h>
#include <stdio.h>
#include <setjmp.h>
#include <jpeglib.h>

static uint8_t clip(int n) {
    return n < 0 ? 0 : n > 255 ? 255 : n;
}

// HAL3 stream uses BT.601 limited range. CM's gralloc accepts RGBA, while
// the legacy app callback receives the original NV21 plane order.
static void convert(const uint8_t *src, int w, int h, int y, uint8_t *out, int channels) {
    const uint8_t *uv = src + w * h + (y / 2) * w;
    const uint8_t *line = src + y * w;
    for (int x = 0; x < w; x += 2) {
        int v = uv[x] - 128, u = uv[x + 1] - 128;
        for (int i = 0; i < 2; i++) {
            int l = 298 * (line[x + i] - 16) + 128;
            *out++ = clip((l + 409 * v) >> 8);
            *out++ = clip((l - 100 * u - 208 * v) >> 8);
            *out++ = clip((l + 516 * u) >> 8);
            if (channels == 4)
                *out++ = 255;
        }
    }
}

void draw_preview(const uint8_t *src, uint8_t *dst, int stride) {
    for (int y = 0; y < PREVIEW_H; y++)
        convert(src, PREVIEW_W, PREVIEW_H, y, dst + y * stride * 4, 4);
}

struct encoder {
    struct jpeg_compress_struct jpeg;
    struct jpeg_error_mgr err;
    struct jpeg_destination_mgr dest;
    jmp_buf failure;
    uint8_t row[PHOTO_W * 3];
};
static void fail(j_common_ptr common) {
    struct encoder *e = (struct encoder *)common;
    longjmp(e->failure, 1);
}
static boolean overflow(j_compress_ptr jpeg) {
    fail((j_common_ptr)jpeg);
    return FALSE;
}
static void noop(j_compress_ptr jpeg) {}

size_t encode_photo(const uint8_t *src, uint8_t *out, size_t cap, int quality, int rotation) {
    struct encoder *e = calloc(1, sizeof(*e));
    if (!e)
        return 0;
    struct jpeg_compress_struct *c = &e->jpeg;
    c->err = jpeg_std_error(&e->err);
    e->err.error_exit = fail;
    if (setjmp(e->failure)) {
        jpeg_destroy_compress(c);
        free(e);
        return 0;
    }
    jpeg_create_compress(c);
    e->dest.init_destination = noop;
    e->dest.empty_output_buffer = overflow;
    e->dest.term_destination = noop;
    e->dest.next_output_byte = out;
    e->dest.free_in_buffer = cap;
    c->dest = &e->dest;
    c->image_width = PHOTO_W;
    c->image_height = PHOTO_H;
    c->input_components = 3;
    c->in_color_space = JCS_RGB;
    jpeg_set_defaults(c);
    jpeg_set_quality(c, quality, TRUE);
    jpeg_start_compress(c, TRUE);
    // TIFF IFD0 uses a single SHORT orientation. No GPS or device identifiers.
    const uint8_t orientation[] = {1, 6, 3, 8};
    uint8_t exif[] = {'E',  'x', 'i', 'f', 0, 0, 'I', 'I', 42, 0, 8, 0, 0, 0, 1, 0,
                      0x12, 1,   3,   0,   1, 0, 0,   0,   1,  0, 0, 0, 0, 0, 0, 0};
    exif[24] = orientation[(rotation / 90) & 3];
    jpeg_write_marker(c, JPEG_APP0 + 1, exif, sizeof(exif));
    while (c->next_scanline < c->image_height) {
        JSAMPROW row = e->row;
        convert(src, PHOTO_W, PHOTO_H, c->next_scanline, row, 3);
        jpeg_write_scanlines(c, &row, 1);
    }
    jpeg_finish_compress(c);
    size_t size = cap - e->dest.free_in_buffer;
    jpeg_destroy_compress(c);
    free(e);
    return size;
}
