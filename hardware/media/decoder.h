// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
struct decoder;
struct decoder *venus_open(unsigned w, unsigned h);
void venus_close(struct decoder *d);
/* One Annex B access unit. Returns 1 on progress, 0 on backpressure. */
int venus_send(struct decoder *d, const void *data, size_t size, int64_t us, int config, int eos);
int venus_read(struct decoder *d, uint8_t *dst, size_t capacity, int64_t *us, int *eos);
int venus_wait(struct decoder *d, int input);
#ifdef __cplusplus
}
#endif
