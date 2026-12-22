// SPDX-License-Identifier: Apache-2.0
#include <stdint.h>
#include <string.h>
#include "layers.h"
#include "transpose.h"

namespace timelm {
static bool inside(const hwc_rect_t &r, int width, int height) {
    return r.left>=0 && r.top>=0 && r.right<=width && r.bottom<=height &&
           r.right>r.left && r.bottom>r.top;
}

// Only rectangular layers can be promoted. Never consume a
// transparent hole or coordinates beyond the actual gralloc allocation.
bool describe(const hwc_layer_t &l, Slice *s) {
    if (!l.handle || l.flags || l.visibleRegionScreen.numRects!=1 ||
        !l.visibleRegionScreen.rects || !lookupLayer(l.handle,&s->src)) return false;
    const Source &a=s->src;
    if (!a.pixels || a.width>4096 || a.height>4096 || a.stride<a.width ||
        a.stride>4096 || !inside(l.sourceCrop,a.width,a.height)) return false;
    if (a.format==HAL_PIXEL_FORMAT_RGB_565) s->bytes=2;
    else if (a.format==HAL_PIXEL_FORMAT_RGBX_8888 || a.format==HAL_PIXEL_FORMAT_RGBA_8888)
        s->bytes=4;
    else return false;
    if (l.blending!=HWC_BLENDING_NONE && (a.format!=HAL_PIXEL_FORMAT_RGBA_8888 ||
        l.blending!=HWC_BLENDING_PREMULT)) return false;
    if (l.transform && l.transform!=HWC_TRANSFORM_ROT_90 &&
        l.transform!=HWC_TRANSFORM_ROT_180 && l.transform!=HWC_TRANSFORM_ROT_270)
        return false;
    const hwc_rect_t &f=l.displayFrame, &v=l.visibleRegionScreen.rects[0];
    const hwc_rect_t &c=l.sourceCrop;
    int w=c.right-c.left, h=c.bottom-c.top;
    bool swap=l.transform & HWC_TRANSFORM_ROT_90;
    if (!inside(v,WIDTH,HEIGHT) || v.left<f.left || v.top<f.top ||
        v.right>f.right || v.bottom>f.bottom) return false;
    s->alpha=255;
    s->blend=l.blending;
    s->rotation=l.transform;
    s->frame=v;
    if ((int64_t)f.right-f.left!=(swap ? h : w) ||
        (int64_t)f.bottom-f.top!=(swap ? w : h)) {
        // Clipping a scaled rectangle needs fractional source coordinates.
        // Delegate those layers and combined transforms to the GPU.
        if (l.transform || memcmp(&v,&f,sizeof(v))) return false;
        s->crop=c;
        // KitKat starts activity transitions below half size. The Kona
        // VIG accepts 4:1 downscaling. The atomic test still validates
        // the actual pipe, bandwidth and crop before HWC promotes it.
        return w<=4*s->width() && h<=4*s->height() &&
               s->width()<=2*w && s->height()<=2*h;
    }
    int x=v.left-f.left, y=v.top-f.top, dx=s->width(), dy=s->height();
    int left=x, top=y;
    switch (l.transform) {
    case HWC_TRANSFORM_ROT_90: left=y; top=h-x-dx; break;
    case HWC_TRANSFORM_ROT_180: left=w-x-dx; top=h-y-dy; break;
    case HWC_TRANSFORM_ROT_270: left=w-y-dy; top=x; break;
    }
    s->crop.left=c.left+left;
    s->crop.top=c.top+top;
    s->crop.right=s->crop.left+(swap ? dy : dx);
    s->crop.bottom=s->crop.top+(swap ? dx : dy);
    return inside(s->crop,a.width,a.height);
}

// A premultiplied pixel over black has unchanged RGB. A disjoint band
// (e.g. the status bar) can be the bottom layer for its own rectangle.
// Even one overlapping lower pixel still needs real blending.
bool planStack(Slice *s, int n) {
    if (n<1 || n>MAX_LAYERS) return false;
    // Large rotated RGB565 games sustain 60 Hz on the D3 path, while
    // staging a separate portrait copy can miss every other refresh.
    // Small RGB565 system bars do not warrant demoting the whole stack.
    for (int i=0;i<n;++i) {
        if (s[i].bytes==2 && (s[i].rotation & HWC_TRANSFORM_ROT_90) &&
            s[i].width()*s[i].height()>=WIDTH*HEIGHT/2) return false;
    }
    for (int i=0;i<n;++i) {
        if (s[i].alpha!=255 || s[i].blend!=HWC_BLENDING_PREMULT) continue;
        const hwc_rect_t &r=s[i].frame;
        int j=0;
        for (;j<i;++j) {
            const hwc_rect_t &b=s[j].frame;
            if (r.left<b.right && b.left<r.right && r.top<b.bottom && b.top<r.bottom) break;
        }
        if (j==i) s[i].blend=HWC_BLENDING_NONE;
    }
    return covered(s,n);
}

// Verify that the union of opaque rectangles covers the whole panel.
// Sweep only the horizontal bands where a rectangle begins or ends.
bool covered(const Slice *s, int n) {
    for (int y=0; y<HEIGHT;) {
        int bottom=HEIGHT;
        int x=0;
        while (x<WIDTH) {
            int end=x;
            for (int i=0;i<n;++i) {
                const hwc_rect_t &r=s[i].frame;
                if (s[i].alpha!=255 || s[i].blend!=HWC_BLENDING_NONE || r.top>y || r.bottom<=y) continue;
                if (r.bottom<bottom) bottom=r.bottom;
                if (r.left<=x && r.right>end) end=r.right;
            }
            if (end==x) return false;
            x=end;
        }
        y=bottom;
    }
    return true;
}

// At the end of an activity zoom, SurfaceFlinger subtracts the opaque
// window from the workspace and wallpaper. MIUI ends both underlays at
// the navigation bar. Extend each to its own frame only if opaque planes
// above it cover every missing pixel, including the rest of the panel.
bool canFillPanel(const hwc_layer_t &l, const Slice *above, int count) {
    const hwc_rect_t &f=l.displayFrame;
    const hwc_region_t &v=l.visibleRegionScreen;
    if (f.left || f.top || f.right!=WIDTH || f.bottom<=0 || f.bottom>HEIGHT ||
        l.transform || l.flags || !v.rects || v.numRects<2 || v.numRects>4 ||
        count<1 || count>=MAX_LAYERS) return false;
    Slice pieces[4+MAX_LAYERS]={};
    for (size_t i=0;i<v.numRects;++i) {
        if (!inside(v.rects[i],WIDTH,f.bottom)) return false;
        pieces[i].frame=v.rects[i];
        pieces[i].alpha=255;
        pieces[i].blend=HWC_BLENDING_NONE;
    }
    for (int i=0;i<count;++i) pieces[v.numRects+i]=above[i];
    return covered(pieces,v.numRects+count);
}

// SM8250 only advertises inline 90 degree rotation for compressed NV12.
// Transpose RGB in cache-sized tiles while taking the per-plane snapshot.
template <typename T>
static void rotate(const Slice &s, T *dst, unsigned pitch) {
    int step=s.src.stride, w=s.width(), h=s.height();
    const T *src=(const T *)s.src.pixels + s.crop.top*step + s.crop.left;
    int dx,dy;
    if (s.rotation==HWC_TRANSFORM_ROT_90) {
        src+=(w-1)*step; dx=-step; dy=1;
    } else if (s.rotation==HWC_TRANSFORM_ROT_270) {
        src+=h-1; dx=step; dy=-1;
    } else {
        src+=(h-1)*step+w-1; dx=-1; dy=-step;
    }
    for (int by=0;by<h;by+=32) for (int bx=0;bx<w;bx+=32) {
        int right=bx+32<w ? bx+32 : w;
        int bottom=by+32<h ? by+32 : h;
        int tail=bx, rows=by;
#if defined(__arm__) && defined(__ARM_NEON__)
        if (dy==1 || dy==-1) {
            const int block=16/sizeof(T);
            rows=by+(bottom-by)/block*block;
            tail=bx+(right-bx)/block*block;
            for (int y=by;y<rows;y+=block) {
                int first=y+(dy<0 ? block-1 : 0);
                for (int x=bx;x<tail;x+=block)
                    transpose(src+first*dy+x*dx,dx*(int)sizeof(T),
                              dst+first*pitch+x,dy*(int)pitch*(int)sizeof(T));
            }
        }
#endif
        for (int y=by;y<bottom;++y) {
            const T *row=src+y*dy;
            T *out=dst+y*pitch;
            for (int x=(y<rows ? tail : bx);x<right;++x) out[x]=row[x*dx];
        }
    }
}

void copySlice(const Slice &s, void *dst, unsigned pitch) {
    if (s.rotation) {
        if (s.bytes==4) rotate(s,(uint32_t *)dst,pitch/4);
        else rotate(s,(uint16_t *)dst,pitch/2);
        return;
    }
    const uint8_t *src=(const uint8_t *)s.src.pixels;
    src+=(s.crop.top*s.src.stride+s.crop.left)*s.bytes;
    int row=s.src.stride*s.bytes;
    for (int y=0;y<s.bufferHeight();++y)
        memcpy((uint8_t *)dst+y*pitch,src+y*row,s.bufferWidth()*s.bytes);
}
}
