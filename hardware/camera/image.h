// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdint.h>
#include <stddef.h>
void draw_preview(const uint8_t *src, uint8_t *dst, int stride);
size_t encode_photo(const uint8_t *src, uint8_t *out, size_t cap, int quality, int rotation);
