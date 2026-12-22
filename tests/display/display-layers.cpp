// SPDX-License-Identifier: Apache-2.0
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../../hardware/display/layers.h"
#include "../../hardware/display/rotation.h"

static timelm::Source input;
bool timelm::lookupLayer(buffer_handle_t h, Source *out) {
    *out=input;
    return h!=NULL;
}

template<typename T>
static void check(int rotation) {
    enum { W=79, H=55, STRIDE=96, PITCH=100 };
    T src[H][STRIDE], dst[W][PITCH];
    for (int y=0;y<H;++y) for (int x=0;x<STRIDE;++x) src[y][x]=y*STRIDE+x+1;
    memset(dst,0,sizeof(dst));
    input.pixels=src;
    input.width=W; input.height=H; input.stride=STRIDE;
    input.format=sizeof(T)==2 ? HAL_PIXEL_FORMAT_RGB_565 : HAL_PIXEL_FORMAT_RGBA_8888;
    hwc_layer_t l={};
    l.handle=(buffer_handle_t)&src;
    l.transform=rotation;
    l.blending=HWC_BLENDING_NONE;
    hwc_rect_t crop={2,3,W-5,H-4};
    int w=crop.right-crop.left,h=crop.bottom-crop.top;
    bool swap=rotation & HWC_TRANSFORM_ROT_90;
    hwc_rect_t frame={-3,-4,(swap ? h : w)-3,(swap ? w : h)-4};
    hwc_rect_t visible={0,0,frame.right-3,frame.bottom-2};
    l.displayFrame=frame; l.sourceCrop=crop;
    l.visibleRegionScreen.numRects=1; l.visibleRegionScreen.rects=&visible;
    timelm::Slice s;
    assert(describe(l,&s));
    copySlice(s,dst,sizeof(dst[0]));
    for (int y=0;y<W;++y) for (int x=0;x<PITCH;++x) {
        if (x>=visible.right || y>=visible.bottom) { assert(!dst[y][x]); continue; }
        int u=x-frame.left,v=y-frame.top;
        if (swap) { int t=u; u=v; v=h-1-t; }
        if (rotation==HWC_TRANSFORM_ROT_180 || rotation==HWC_TRANSFORM_ROT_270) {
            u=w-1-u; v=h-1-v;
        }
        assert(dst[y][x]==src[crop.top+v][crop.left+u]);
    }
    l.flags=HWC_SKIP_LAYER; assert(!describe(l,&s)); l.flags=0;
    l.visibleRegionScreen.numRects=2; assert(!describe(l,&s)); l.visibleRegionScreen.numRects=1;
    ++l.displayFrame.right; assert(!describe(l,&s)); --l.displayFrame.right;
    if (!rotation) {
        l.displayFrame=visible;
        visible.right=l.displayFrame.right=w*3/2;
        visible.bottom=l.displayFrame.bottom=h/2;
        assert(describe(l,&s) && s.scaled() && s.bufferWidth()==w && s.bufferHeight()==h);
        memset(dst,0,sizeof(dst));
        copySlice(s,dst,sizeof(dst[0]));
        assert(dst[h-1][w-1]==src[crop.bottom-1][crop.right-1] && !dst[h-1][w]);
        visible.right=l.displayFrame.right=(w+3)/4;
        visible.bottom=l.displayFrame.bottom=(h+3)/4;
        assert(describe(l,&s) && s.scaled());
        --l.displayFrame.right;
        --visible.right;
        assert(!describe(l,&s));
        visible.right=l.displayFrame.right=2*w+1;
        assert(!describe(l,&s));
    }
    l.sourceCrop.left=-1; assert(!describe(l,&s));
}

static void checkSnapshot() {
    hwc_layer_t l[3]={};
    hwc_rect_t panel={0,0,WIDTH,HEIGHT};
    l[0].handle=(buffer_handle_t)&input;
    l[1].flags=HWC_SKIP_LAYER;
    l[1].blending=HWC_BLENDING_PREMULT;
    l[1].displayFrame=l[1].sourceCrop=panel;
    l[1].visibleRegionScreen.rects=&panel;
    l[1].visibleRegionScreen.numRects=1;
    assert(timelm::snapshotOnTop(l,2));
    l[1].transform=HWC_TRANSFORM_ROT_270;
    assert(timelm::snapshotOnTop(l,2));
    l[2]=l[0];
    assert(!timelm::snapshotOnTop(l,3));
    assert(!timelm::snapshotOnTop(l+1,1));
    l[1].handle=l[0].handle;
    assert(!timelm::snapshotOnTop(l,2));
    l[1].handle=NULL;
    --panel.bottom;
    assert(!timelm::snapshotOnTop(l,2));
    ++panel.bottom;
    l[1].visibleRegionScreen.numRects=0;
    assert(!timelm::snapshotOnTop(l,2));
}

static void checkOcclusion() {
    hwc_layer_t l={};
    hwc_rect_t panel={0,0,WIDTH,HEIGHT};
    l.displayFrame=panel;
    hwc_rect_t pieces[]={{0,0,WIDTH,75},{0,2316,WIDTH,HEIGHT}};
    l.visibleRegionScreen.numRects=2;
    l.visibleRegionScreen.rects=pieces;
    timelm::Slice s={};
    s.frame.right=WIDTH;
    s.frame.top=75;
    s.frame.bottom=2316;
    s.blend=HWC_BLENDING_NONE;
    s.alpha=255;
    assert(canFillPanel(l,&s,1));
    --s.frame.right;
    assert(!canFillPanel(l,&s,1));
    ++s.frame.right;
    s.alpha=254;
    assert(!canFillPanel(l,&s,1));
    s.alpha=255;
    s.blend=HWC_BLENDING_PREMULT;
    assert(!canFillPanel(l,&s,1));
    s.blend=HWC_BLENDING_NONE;
    l.flags=HWC_SKIP_LAYER;
    assert(!canFillPanel(l,&s,1));
    l.flags=0;
    pieces[1].top++;
    assert(!canFillPanel(l,&s,1));
}

static void checkMiuiZoom() {
    hwc_rect_t areas[]={{0,0,WIDTH,2316}, {0,0,WIDTH,2316}, {2,83,1040,2297},
                        {911,1341,1061,1491}, {0,0,WIDTH,60}, {0,2316,WIDTH,HEIGHT}};
    timelm::Slice s[6]={};
    for (int i=0;i<6;i++) {
        s[i].frame=areas[i];
        s[i].alpha=255;
        s[i].blend=(i==0 || i==2 || i==5) ? HWC_BLENDING_NONE : HWC_BLENDING_PREMULT;
    }
    assert(planStack(s,6));
    assert(s[1].blend==HWC_BLENDING_PREMULT);
    hwc_rect_t visible[]={{0,0,WIDTH,83},{0,83,2,2297},
                          {1040,83,WIDTH,2297},{0,2297,WIDTH,2316}};
    hwc_layer_t l={};
    l.displayFrame=areas[1];
    l.visibleRegionScreen.numRects=4;
    l.visibleRegionScreen.rects=visible;
    assert(canFillPanel(l,s+2,4));
    assert(canFillPanel(l,s+1,5));
    s[2].alpha=254;
    assert(!canFillPanel(l,s+2,4));
    s[2].alpha=255;
    ++s[5].frame.top;
    assert(!canFillPanel(l,s+2,4));
    --s[5].frame.top;
    ++visible[3].bottom;
    assert(!canFillPanel(l,s+2,4));
}

int main() {
    checkOcclusion();
    checkMiuiZoom();
    assert(timelm::panoramic(1920,HEIGHT));
    assert(timelm::panoramic(HEIGHT,1920));
    assert(!timelm::panoramic(WIDTH,HEIGHT));
    assert(!timelm::panoramic(4097,HEIGHT));
    checkSnapshot();
    int angles[]={0,HWC_TRANSFORM_ROT_90,HWC_TRANSFORM_ROT_180,HWC_TRANSFORM_ROT_270};
    for (int i=0;i<4;++i) { check<uint16_t>(angles[i]); check<uint32_t>(angles[i]); }
    timelm::Slice s[3]={};
    for (int i=0;i<3;++i) { s[i].alpha=255; s[i].blend=HWC_BLENDING_NONE; s[i].frame.right=WIDTH; }
    s[0].frame.bottom=s[1].frame.top=75;
    s[1].frame.bottom=s[2].frame.top=2316;
    s[2].frame.bottom=HEIGHT;
    assert(covered(s,3));
    s[1].alpha=127;
    assert(!planStack(s,3));
    s[1].alpha=255;
    s[1].blend=HWC_BLENDING_PREMULT; assert(!covered(s,3));
    s[1].blend=HWC_BLENDING_NONE; --s[1].frame.right; assert(!covered(s,3));
    ++s[1].frame.right;
    s[0].blend=HWC_BLENDING_PREMULT;
    assert(!covered(s,3) && planStack(s,3) && s[0].blend==HWC_BLENDING_NONE);
    s[1].blend=HWC_BLENDING_PREMULT;
    assert(planStack(s,3) && s[1].blend==HWC_BLENDING_NONE);
    s[1].blend=HWC_BLENDING_PREMULT;
    --s[1].frame.top;
    assert(!planStack(s,3) && s[1].blend==HWC_BLENDING_PREMULT);
    ++s[1].frame.top;
    timelm::Slice home[]={s[1],s[1],s[0],s[2]};
    home[0].blend=HWC_BLENDING_NONE;
    home[1].alpha=128;
    home[2].blend=HWC_BLENDING_PREMULT;
    assert(planStack(home,4) && home[1].blend==HWC_BLENDING_PREMULT &&
           home[2].blend==HWC_BLENDING_NONE);
    --home[2].frame.bottom;
    assert(!planStack(home,4));
    s[1].blend=HWC_BLENDING_NONE;
    s[0].bytes=s[1].bytes=2;
    s[0].rotation=HWC_TRANSFORM_ROT_90;
    assert(planStack(s,3));
    s[1].rotation=HWC_TRANSFORM_ROT_270;
    assert(!planStack(s,3));
    s[1].bytes=4;
    assert(planStack(s,3));
    puts("PASS RGB565/RGBA8888 crop, four rotations, padding, rejection and coverage");
}
