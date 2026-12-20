// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_TRANSPOSE_H
#define TIMELM_TRANSPOSE_H
#include <stdint.h>

namespace timelm {
#if defined(__arm__) && defined(__ARM_NEON__)
// Each read gathers a contiguous input row. Interleave lanes, then swap
// the high and low halves to store entire destination rows. Signed byte
// steps select clockwise or counter-clockwise without a second pass.
static inline void transpose(const uint32_t *src, int step, uint32_t *dst, int pitch) {
    __asm__ volatile(
        "vld1.32 {q0}, [%[src]], %[step]\n"
        "vld1.32 {q1}, [%[src]], %[step]\n"
        "vld1.32 {q2}, [%[src]], %[step]\n"
        "vld1.32 {q3}, [%[src]]\n"
        "vtrn.32 q0, q1\n"
        "vtrn.32 q2, q3\n"
        "vswp d1, d4\n"
        "vswp d3, d6\n"
        "vst1.32 {q0}, [%[dst]], %[pitch]\n"
        "vst1.32 {q1}, [%[dst]], %[pitch]\n"
        "vst1.32 {q2}, [%[dst]], %[pitch]\n"
        "vst1.32 {q3}, [%[dst]]\n"
        : [src] "+&r"(src), [dst] "+&r"(dst)
        : [step] "r"(step), [pitch] "r"(pitch)
        : "q0","q1","q2","q3","memory");
}

static inline void transpose(const uint16_t *src, int step, uint16_t *dst, int pitch) {
    __asm__ volatile(
        "vld1.16 {q0}, [%[src]], %[step]\n"
        "vld1.16 {q1}, [%[src]], %[step]\n"
        "vld1.16 {q2}, [%[src]], %[step]\n"
        "vld1.16 {q3}, [%[src]], %[step]\n"
        "vld1.16 {q8}, [%[src]], %[step]\n"
        "vld1.16 {q9}, [%[src]], %[step]\n"
        "vld1.16 {q10}, [%[src]], %[step]\n"
        "vld1.16 {q11}, [%[src]]\n"
        "vtrn.16 q0, q1\n"
        "vtrn.16 q2, q3\n"
        "vtrn.16 q8, q9\n"
        "vtrn.16 q10, q11\n"
        "vtrn.32 q0, q2\n"
        "vtrn.32 q1, q3\n"
        "vtrn.32 q8, q10\n"
        "vtrn.32 q9, q11\n"
        "vswp d1, d16\n"
        "vswp d3, d18\n"
        "vswp d5, d20\n"
        "vswp d7, d22\n"
        "vst1.16 {q0}, [%[dst]], %[pitch]\n"
        "vst1.16 {q1}, [%[dst]], %[pitch]\n"
        "vst1.16 {q2}, [%[dst]], %[pitch]\n"
        "vst1.16 {q3}, [%[dst]], %[pitch]\n"
        "vst1.16 {q8}, [%[dst]], %[pitch]\n"
        "vst1.16 {q9}, [%[dst]], %[pitch]\n"
        "vst1.16 {q10}, [%[dst]], %[pitch]\n"
        "vst1.16 {q11}, [%[dst]]\n"
        : [src] "+&r"(src), [dst] "+&r"(dst)
        : [step] "r"(step), [pitch] "r"(pitch)
        : "q0","q1","q2","q3","q8","q9","q10","q11","memory");
}
#endif
}
#endif
