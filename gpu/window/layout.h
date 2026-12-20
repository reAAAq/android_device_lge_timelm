/* SPDX-License-Identifier: Apache-2.0 */
#ifndef TIMELM_WINDOW_LAYOUT_H
#define TIMELM_WINDOW_LAYOUT_H

/* Mark only linear app buffers destined for A6xx imports. This bit also
 * makes Surface::BufferInfo reallocate any previously packed software slots. */
#define TIMELM_LINEAR_USAGE GRALLOC_USAGE_PRIVATE_0

/* Callers bound both dimensions to 4096 and pass two or four bytes/pixel. */
static inline int linear_stride(int width, int bpp)
{
    int mask = 64 / bpp - 1;
    return (width + mask) & ~mask;
}
static inline int linear_rows(int height)
{
    return (height + 3) & ~3;
}
#endif
