/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include "wire.h"
extern struct answer answer;
extern uint8_t *output;
int open_channel(void);
void close_channel(void);
int submit(void);
int export_sync_file(void);
int wait_sync_file(int fd);
int finish_window(unsigned id, unsigned slot, int *fence);
int import_texture(int fd, const uint32_t *args);
int import_buffer(int fd, const uint32_t *args);
int queue(uint32_t op, const uint32_t *args, const void *data, size_t bytes);
uint32_t call(uint32_t op, const uint32_t *args, const void *data, size_t bytes);
