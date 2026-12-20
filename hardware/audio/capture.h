// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_CAPTURE_H
#define TIMELM_CAPTURE_H
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
struct timelm_input;
struct timelm_input *timelm_capture_open(void);
ssize_t timelm_capture_read(struct timelm_input *in, void *buffer, size_t length);
int timelm_capture_close(struct timelm_input *in);
#ifdef __cplusplus
}
#endif
#endif
