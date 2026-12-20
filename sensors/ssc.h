// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdint.h>
#include <stddef.h>
/* Names and ordering are shared with the Gingerbread sensor list. */
enum { ACCEL, GYRO, MAG, GRAVITY, LIGHT, PROXIMITY, N_SENSORS };
struct ssc {
    int fd;
    uint16_t tx;
    uint32_t node, port;
    struct {
        uint8_t uid[18];
        int period, present;
    } sensors[N_SENSORS];
    uint8_t buffer[65536];
};
typedef void (*ssc_report)(void *cookie, int index, const float *xyz);
int ssc_open(struct ssc *s);
void ssc_close(struct ssc *s);
int ssc_read(struct ssc *s, ssc_report cb, void *cookie);
int ssc_set(struct ssc *s, int index, int us);
