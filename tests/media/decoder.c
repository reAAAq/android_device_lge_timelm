// SPDX-License-Identifier: Apache-2.0
// Exercise the very same decode session as the OMX plugin, including EOS.
#include "../../hardware/media/decoder.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

struct sample { uint32_t len, y, uv; };
int main(int argc, char **argv) {
    uint32_t hdr[4];
    FILE *in = argc == 2 ? fopen(argv[1], "rb") : NULL;
    if (!in || fread(hdr, sizeof(hdr), 1, in) != 1 || memcmp(hdr, "V60Y", 4) ||
        hdr[3] != 120 || !((hdr[1]==1280 && hdr[2]==720) ||
                            (hdr[1]==1920 && hdr[2]==1080))) return 2;
    struct decoder *d=venus_open(hdr[1],hdr[2]);
    if (!d) { perror("venus_open"); return 1; }
    struct sample frames[120];
    unsigned pixels=hdr[1]*hdr[2], sent=0, got=0;
    uint8_t *bits=malloc(1024*1024), *img=malloc(pixels*3/2), *uv=malloc(pixels/2);
    unsigned pending=0;
    int eos=0, mismatch=0;
    for (int k=0; k<600 && !eos; ++k) {
        int64_t ts;
        int r=venus_read(d,img,pixels*3/2,&ts,&eos);
        if (r<0) { perror("receive"); break; }
        if (r==2) break;
        if (r) {
            for (unsigned i=0;i<pixels/4;++i) {
                uv[2*i]=img[pixels+i];
                uv[2*i+1]=img[pixels+pixels/4+i];
            }
            if (got>=sent || got>=120 || crc32(0,img,pixels)!=frames[got].y ||
                crc32(0,uv,pixels/2)!=frames[got].uv || llabs(ts-got*1000000LL/30)>1) {
                mismatch=1;
                fprintf(stderr,"mismatch at %u pts=%lld\n",got,(long long)ts);
                break;
            }
            ++got;
            continue;
        }
        if (sent<=120) {
            if (sent<120 && !pending) {
                if (!fread(&frames[sent],sizeof(*frames),1,in)) break;
                pending=frames[sent].len;
                if (!pending || pending>1024*1024 || !fread(bits,pending,1,in)) break;
            }
            r=venus_send(d,bits,pending,sent*1000000LL/30,0,sent==120);
            if (r<0) { perror("submit"); break; }
            if (r) { ++sent; pending=0; continue; }
        }
        if (venus_wait(d,sent<=120)) { perror("wait"); break; }
    }
    venus_close(d);
    int ok=!mismatch && sent==121 && got==120 && eos;
    printf("%s Venus %up sent=%u decoded=%u EOS=%d\n",ok?"PASS":"FAIL",hdr[2],sent,got,eos);
    return !ok;
}
