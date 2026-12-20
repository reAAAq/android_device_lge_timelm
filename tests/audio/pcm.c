// SPDX-License-Identifier: Apache-2.0
/* Check the CM7 compat ioctls and real hardware progress without audio content. */
#include <stdio.h>
#include <stdint.h>
#include <time.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sound/asound.h>
#include "../../hardware/audio/primary.h"

static int cycle(void)
{
    static const char zero[TIMELM_PERIOD * TIMELM_FRAME];
    struct sndrv_pcm_status status = {0};
    struct timelm_output out = {0};
    unsigned long previous = 0;
    unsigned int i;
    int rc = timelm_open(&out);
    if (rc < 0) {
        fprintf(stderr, "Open MultiMedia1: %s\n", strerror(-rc));
        return rc;
    }
    printf("PRI_MI2S_RX control=%u rate=%d channels=2 format=S16_LE\n",
           out.route, TIMELM_RATE);
    for (i = 1; i <= TIMELM_RATE / TIMELM_PERIOD; ++i) {
        rc = timelm_write(&out, zero, sizeof(zero));
        if (rc < 0)
            goto stop;
        if (i != 20 && i != 45)
            continue;
        if (ioctl(out.pcm, SNDRV_PCM_IOCTL_STATUS, &status) < 0) {
            rc = -errno;
            goto stop;
        }
        printf("period=%u state=%d hw_ptr=%lu appl_ptr=%lu\n",
               i, status.state, status.hw_ptr, status.appl_ptr);
        if (status.state != SNDRV_PCM_STATE_RUNNING ||
            status.hw_ptr <= previous || status.appl_ptr != i * TIMELM_PERIOD) {
            rc = -EIO;
            goto stop;
        }
        previous = status.hw_ptr;
    }
    rc = 0;
stop:
    {
        int close_rc = timelm_close(&out, rc == 0);
        return close_rc ? close_rc : rc;
    }
}

int main(void)
{
    int i;
    for (i = 0; i < 2; i++) {
        int rc = cycle();
        if (rc < 0) {
            fprintf(stderr, "PCM cycle %d: %s\n", i + 1, strerror(-rc));
            return 1;
        }
    }
    puts("PASS ARM32 primary PCM, two silent cycles with route release");
    return 0;
}
