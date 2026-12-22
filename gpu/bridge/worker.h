/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <sys/types.h>
#include "wire.h"
void shader_cache(pid_t peer);
extern int reply_fence;
int execute(const struct command *, const uint8_t *, uint8_t *, struct answer *);
int wait_render_fence(int fd);
int register_buffer(const uint32_t *args, int fd);
int texture_import(const uint32_t *, int);
void finish_session(void);
