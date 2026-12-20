// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_PRIMARY_H
#define TIMELM_PRIMARY_H
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    TIMELM_RATE = 48000,
    TIMELM_FRAME = 4, /* stereo S16_LE */
    TIMELM_PERIOD = 960,
    TIMELM_PERIODS = 4
};

struct timelm_output {
    int control;
    int pcm;
    int afe;
    unsigned int route;
    unsigned int underruns;
};

/* Exclusive, single-writer interface. All errors return negative errno. */
int timelm_pcm_configure(int pcm, unsigned int channels);
int timelm_open(struct timelm_output *out);
ssize_t timelm_write(struct timelm_output *out, const void *data, size_t bytes);
int timelm_close(struct timelm_output *out, int drain);

#ifdef __cplusplus
}
#endif
#endif
