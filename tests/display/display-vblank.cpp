// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>
#include <stdlib.h>
#include "../../hardware/display/vblank.h"
int main(int argc,char **argv) {
    timelm::VBlank v;
    if (argc!=2 || !v.openPipe(atoi(argv[1]))) return 1;
    int64_t start=0,prev=0;
    int late=0;
    for (int i=0;i<=120;i++) {
        int64_t t=v.wait();
        if (t<=prev) { printf("event=%d time=%lld\n",i,(long long)t); return 2; }
        if (!i) start=t;
        else if (t-prev>25000000) ++late;
        prev=t;
    }
    printf("vblank ticks=120 mean_us=%lld late=%d\n",(long long)(prev-start)/120000,late);
    return late>6;
}
