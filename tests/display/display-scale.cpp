// SPDX-License-Identifier: Apache-2.0
// Host test for layer boundaries and the fallback scanout buffer.
#include <assert.h>
#include <stdio.h>
#include <vector>
#include "../../hardware/display/expand.h"

static int sourcePixel(int output) {
    // Sample pixel centres. A tie belongs to the preceding source pixel.
    return ((2 * output + 1) * WIDTH - 1) / (2 * PANEL_W);
}

int main() {
    const int pitch = PANEL_W + 8;
    const uint32_t pad = 0xdeadbeef;
    std::vector<uint32_t> src(STRIDE * HEIGHT, pad);
    std::vector<uint32_t> dst(pitch * PANEL_H, pad);
    assert(WIDTH * PANEL_H == HEIGHT * PANEL_W);
    assert(timelm::panelEdge(0) == 0);
    assert(timelm::panelEdge(WIDTH) == PANEL_W);
    assert(timelm::panelEdge(HEIGHT) == PANEL_H);
    for (int i = 0; i < HEIGHT; ++i) {
        int first = timelm::panelEdge(i), end = timelm::panelEdge(i + 1);
        assert(end > first && end - first <= 2);
        assert(sourcePixel(first) == i && sourcePixel(end - 1) == i);
    }
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x)
            src[y * STRIDE + x] = y * WIDTH + x;
    timelm::expandFrame(&src[0], STRIDE, &dst[0], pitch);
    for (int y = 0; y < PANEL_H; ++y) {
        for (int x = 0; x < PANEL_W; ++x) {
            uint32_t expected = sourcePixel(y) * WIDTH + sourcePixel(x);
            assert(dst[y * pitch + x] == expected);
        }
        for (int x = PANEL_W; x < pitch; ++x)
            assert(dst[y * pitch + x] == pad);
    }
    printf("PASS %dx%d stride=%d -> %dx%d\n", WIDTH, HEIGHT, STRIDE, PANEL_W, PANEL_H);
}
