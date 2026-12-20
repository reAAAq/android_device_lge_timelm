// SPDX-License-Identifier: Apache-2.0
// Host replay of the exact panel code. Test both pixels and 8-word KMS padding.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../../hardware/display/scanout.h"
#include "../../hardware/navigation/bar.h"
#include "../../hardware/input/navigation.h"

static uint16_t frame[HEIGHT][WIDTH];
enum { Stride = 4352 };
static uint32_t panel[H+2][Stride/4];
static nav::Bar bar;
static Buffer output={1,Stride,(uint8_t *)panel[1]};

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"check failed %s:%d %s\n",__FILE__,__LINE__,#x); exit(1); } } while (0)

static void checkInput() {
    using namespace nav;
    for (int x=0;x<=PanelWidth;++x) {
        int k=x<360 ? Back : (x<720 ? Home : Menu);
        CHECK(route(Pending,x,2315)==App);
        CHECK(route(Pending,x,2316)==k);
        CHECK(route(Pending,x,2460)==k);
        CHECK(route(App,x,2459)==App);
        CHECK(route(k,x,2315)==Canceled);
        CHECK(route(Canceled,x,2388)==Canceled);
    }
    CHECK(route(Back,540,2388)==Canceled);
    CHECK(route(Menu,540,2388)==Canceled);
    CHECK(clipY(2316)==2315 && clipY(2460)==2315);
    CHECK(hit(-1,2400)==None && hit(1081,2400)==None && hit(0,2461)==None);
    puts("PASS touch ownership, boundaries and slide cancellation");
}

static void replay(const char *name) {
    memset(panel,0xa5,sizeof(panel));
    scale(&frame[0][0],output);
    CHECK(checkScale(&frame[0][0],output));
    // Independent reference for 720x1544 to 1080x2316.
    for (int y=0;y<2316;y++) for (int x=0;x<1080;x++) {
        uint32_t v=panel[y+1][x];
        uint16_t p=((v>>19 & 31)<<11) | ((v>>10 & 63)<<5) | ((v>>3)&31);
        CHECK(p==frame[y*2/3][x*2/3]);
    }
    for (int k=nav::Hidden;k>=0;--k) {
        bar.draw(output.base,output.pitch,k);
        CHECK(bar.valid(output.base,output.pitch,k));
        for (int y=0;y<H+2;y++) {
            int width=(y==0 || y==H+1)?0:W;
            for (int x=width;x<Stride/4;x++) CHECK(panel[y][x]==0xa5a5a5a5);
        }
        CHECK(checkScale(&frame[0][0],output));
        for (int slot=0;slot<3;slot++) {
            int count=0,green=0;
            for (int y=2316;y<2460;++y) for(int x=360*slot;x<360*(slot+1);++x) {
                uint32_t pixel=panel[y+1][x];
                CHECK((pixel>>24)==255);
                if ((pixel&255)>180) count++;
                if (pixel==0xff99cc00) green++;
            }
            CHECK(green==(slot==k?1800:0));
            if (slot!=k && k!=nav::Hidden) CHECK(count>500 && count<2400);
            if (k==nav::Hidden) CHECK(!count);
        }
    }
    printf("PASS %s content=2501280 nav=155520 pitch=4352 padding intact\n",name);
}
int main(int argc,char **argv) {
    CHECK(W==1080 && H==2460 && WIDTH==720 && HEIGHT==1544);
    initializeColors();
    bar.init();
    checkInput();
    for (int y=0;y<HEIGHT;y++) for(int x=0;x<WIDTH;x++) frame[y][x]=y*977+x*13;
    replay("coordinate pattern");
    for (int i=1;i<argc;i++) {
        FILE *f=fopen(argv[i],"rb");
        CHECK(f && fread(frame,1,sizeof(frame),f)==sizeof(frame) && fgetc(f)==EOF && !ferror(f));
        fclose(f);
        replay(argv[i]);
        if (i==1 && getenv("TIMELM_PREVIEW")) {
            bar.draw(output.base,output.pitch,nav::None);
            f=fopen(getenv("TIMELM_PREVIEW"),"wb");
            CHECK(f);
            fprintf(f,"P6\n%d %d\n255\n",W,H);
            for(int y=1;y<=H;y++) for(int x=0;x<W;x++) {
                uint32_t px=panel[y][x];
                putc((px>>16)&255,f); putc((px>>8)&255,f); putc(px&255,f);
            }
            CHECK(!fclose(f));
        }
    }
    return 0;
}
