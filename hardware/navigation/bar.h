// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_BAR_H
#define TIMELM_BAR_H
#include <stdint.h>
#include "geometry.h"

namespace nav {
// Rounded 2dp strokes on a 24dp grid at physical density 3. Only the three
// small coverage masks are supersampled, once, when the panel is opened.
struct Line { int x0,y0,x1,y1; };
static const Line back[] = {
    {30,15,10,35}, {10,35,30,55}, {10,35,49,35},
    {49,35,57,38}, {57,38,61,45}, {61,45,61,54}
};
static const Line home[] = {
    {7,34,36,9}, {36,9,65,34}, {15,28,15,60}, {57,28,57,60},
    {15,60,29,60}, {29,60,29,42}, {29,42,43,42}, {43,42,43,60}, {43,60,57,60}
};
static const Line menu[] = {
    {10,16,62,16}, {10,36,62,36}, {10,56,62,56}
};
enum { Icon=72, Hidden=4 };
struct Bar {
    uint8_t coverage[3][Icon][Icon];
    static bool inside(int x,int y,const Line *lines,int count) {
        for (int i=0;i<count;i++) {
            const Line &s=lines[i];
            int dx=s.x1-s.x0,dy=s.y1-s.y0;
            int u=x-8*s.x0,v=y-8*s.y0;
            int t=u*dx+v*dy,len=dx*dx+dy*dy;
            if (t>0 && t<8*len) {
                int cross=u*dy-v*dx;
                if (cross*cross <= 576*len) return true;
            } else {
                if (t>0) { u-=8*dx; v-=8*dy; }
                if (u*u+v*v <= 576) return true;
            }
        }
        return false;
    }
    void init() {
        const Line *shapes[]={back,home,menu};
        const int counts[]={sizeof(back)/sizeof(Line),sizeof(home)/sizeof(Line),sizeof(menu)/sizeof(Line)};
        for (int k=0;k<3;k++) for (int y=0;y<Icon;y++) for (int x=0;x<Icon;x++) {
            int n=0;
            for (int dy=1;dy<8;dy+=2) for (int dx=1;dx<8;dx+=2)
                n+=inside(8*x+dx,8*y+dy,shapes[k],counts[k]);
            coverage[k][y][x]=n;
        }
    }
    static uint32_t mix(uint32_t bg,uint32_t fg,int a) {
        uint32_t rb=((bg&0xff00ff)*(16-a)+(fg&0xff00ff)*a)>>4;
        uint32_t g=((bg&0xff00)*(16-a)+(fg&0xff00)*a)>>4;
        return 0xff000000|(rb&0xff00ff)|(g&0xff00);
    }
    void draw(uint8_t *buffer, unsigned pitch, int pressed) const {
        for (int y=0;y<BarHeight;y++) {
            uint32_t *row=(uint32_t *)(buffer+(Content+y)*pitch);
            for (int x=0;x<PanelWidth;x++)
                row[x]=!y && pressed!=Hidden ? 0xff303030 : 0xff000000;
            if (pressed==Hidden) continue;
            int iy=y-(BarHeight-Icon)/2;
            for (int k=0;k<3;k++) {
                int cx=k*ButtonWidth+ButtonWidth/2;
                if (k==pressed) {
                    for (int dx=-ButtonWidth/2;dx<ButtonWidth/2;dx++)
                        row[cx+dx]=y>=BarHeight-5 ? 0xff99cc00 : 0xff1c290b;
                }
                if (iy<0 || iy>=Icon) continue;
                for (int x=0;x<Icon;x++) {
                    uint32_t &pixel=row[cx-Icon/2+x];
                    pixel=mix(pixel,k==pressed?0xffb2ef36:0xffeeeeee,coverage[k][iy][x]);
                }
            }
        }
    }
    bool valid(const uint8_t *buffer,unsigned pitch,int pressed) const {
        const uint32_t *row=(const uint32_t *)(buffer+(Content+BarHeight/2)*pitch);
        if (pressed==Hidden) return row[PanelWidth/2]==0xff000000;
        const int ink[]={36,15,36};
        for (int k=0;k<3;k++) {
            int x=k*ButtonWidth+ButtonWidth/2-Icon/2+ink[k];
            if (row[x]!=(k==pressed?0xffb2ef36:0xffeeeeee)) return false;
        }
        return true;
    }
};
}
#endif
