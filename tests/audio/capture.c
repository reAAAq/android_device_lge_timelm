// SPDX-License-Identifier: Apache-2.0
/* One second, aggregate levels only. No PCM output or persistent capture. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include "../../hardware/audio/capture.h"
int main(void)
{
    int16_t frame[960];
    int peak = 0, count = 0, errors = 0;
    struct timelm_input *in = timelm_capture_open();
    if (!in) { perror("open capture"); return 1; }
    for (int i=0; i<50; i++) {
        int rc = timelm_capture_read(in, frame, sizeof(frame));
        if (rc != sizeof(frame)) { printf("read=%d\n",rc); errors++; break; }
        for (int j=0; j<960; j++) {
            int v = abs(frame[j]);
            if (v > peak) peak = v;
            if (v) count++;
        }
    }
    int rc = timelm_capture_close(in);
    printf("mono S16 48000 nonzero=%d peak=%d errors=%d restore=%d\n", count, peak, errors, rc);
    return rc || errors || !count;
}
