/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum { SIDE = 64, FRAME = SIDE * SIDE * 4 };

/* Clip vertices (-1,-1), (1,-1), (-1,1) emit red, green, blue.
 * Both the positive Vulkan viewport and glReadPixels start at NDC -1.
 * Exclude only the diagonal, where rasterization tie rules differ. */
static int verify_pixels(const char *api, const uint8_t *rgba)
{
    unsigned bad = 0, inside = 0, outside = 0, max_error = 0;
    for (int y = 0; y < SIDE; ++y) {
        for (int x = 0; x < SIDE; ++x) {
            if (x + y + 1 == SIDE) continue;
            int ref[] = {0, 0, 0, 255};
            if (x + y + 1 < SIDE) {
                int weights[] = {2 * (SIDE - x - y - 1), 2*x + 1, 2*y + 1};
                for (int c = 0; c < 3; ++c)
                    ref[c] = (weights[c] * 255 + SIDE) / (2 * SIDE);
                ++inside;
            } else {
                ++outside;
            }
            const uint8_t *pixel = rgba + 4 * (y * SIDE + x);
            for (int c = 0; c < 4; ++c) {
                unsigned error = abs(pixel[c] - ref[c]);
                if (error > max_error) max_error = error;
                if (error > 2 && ++bad <= 3)
                    fprintf(stderr, "%s (%d,%d) channel %d got %u expected %d\n",
                            api, x, y, c, pixel[c], ref[c]);
            }
        }
    }
    printf("%s triangle=%u background=%u max_error=%u bad_channels=%u\n",
           api, inside, outside, max_error, bad);
    return bad != 0;
}
