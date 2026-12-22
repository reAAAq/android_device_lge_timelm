/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
/* Included by both GL implementations. These are GLES 1.x and 2.0 enums. */
static unsigned query_count(unsigned p)
{
    switch (p) {
    case 0x0ba6: case 0x0ba7: case 0x0ba8: return 16; /* matrices */
    case 0x0ba2: case 0x0c10: case 0x0c22: case 0x0c23: case 0x0b00:
    case 0x0b03: case 0x0b53: case 0x0b66: case 0x8005: return 4;
    case 0x0b02: case 0x8129: return 3;
    case 0x0b12: case 0x0b22: case 0x0b70: case 0x0d3a:
    case 0x846d: case 0x846e: return 2;
    /* Resolve variable counts against the active GL context. */
    case 0x86a3: case 0x8df8: case 0x87ff: return 0;
    default: return 1;
    }
}

static uint32_t image_bytes(int w, int h, unsigned format, unsigned type, unsigned align)
{
    if (w < 0 || h < 0 || w > 16384 || h > 16384 ||
        (align != 1 && align != 2 && align != 4 && align != 8)) return UINT32_MAX;
    unsigned size;
    switch (format) {
    case GL_RGB_INTEGER: case GL_RGB: size=3; break;
    case GL_DEPTH_STENCIL: case 0x80e1: case GL_RGBA_INTEGER: case GL_RGBA: size=4; break;
    case GL_DEPTH_COMPONENT: case GL_RED: case GL_RED_INTEGER: case GL_ALPHA: case GL_LUMINANCE: size=1; break;
    case GL_RG: case GL_RG_INTEGER: case GL_LUMINANCE_ALPHA: size=2; break;
    default: return UINT32_MAX;
    }
    if (type == GL_UNSIGNED_SHORT_5_6_5 || type == GL_UNSIGNED_SHORT_4_4_4_4 ||
        type == GL_UNSIGNED_SHORT_5_5_5_1) size=2;
    else if (type==GL_UNSIGNED_INT_2_10_10_10_REV || type==GL_UNSIGNED_INT_10F_11F_11F_REV ||
             type==GL_UNSIGNED_INT_5_9_9_9_REV || type==GL_UNSIGNED_INT_24_8) size=4;
    else if (type==GL_FLOAT_32_UNSIGNED_INT_24_8_REV) size=8;
    else if (type==GL_SHORT || type==GL_UNSIGNED_SHORT || type==GL_HALF_FLOAT || type==0x8d61) size*=2;
    else if (type==GL_FLOAT || type==GL_UNSIGNED_INT || type==GL_INT) size*=4;
    else if (type!=GL_UNSIGNED_BYTE && type!=GL_BYTE) return UINT32_MAX;
    uint64_t row = w*size;
    uint64_t bytes = h ? ((row+align-1)&~(uint64_t)(align-1))*(h-1)+row : 0;
    return bytes<UINT32_MAX ? (uint32_t)bytes : UINT32_MAX;
}

/* Counts for ES1 light, material, fog, texture and point vectors. */
static unsigned vector_count(unsigned p)
{
    switch (p) {
    case 0x1200: case 0x1201: case 0x1202: case 0x1203: /* light colors, position */
    case 0x1600: case 0x1602: case 0x0b53: case 0x0b66:
    case 0x2201: case 0x8b9d: case 0x8626: return 4;
    case 0x1204: case 0x8129: return 3;
    default: return 1;
    }
}

struct pixel_store { unsigned row, x, y, height, z; };
static uint32_t span(const struct pixel_store *p,int w,int h,int d,
                     GLenum format,GLenum type,unsigned align,int volume)
{
    if (w<0 || h<0 || d<0 || w>16384 || h>16384 || d>16384 ||
        p->row>65536 || p->height>65536 || p->x>65536 || p->y>65536 || p->z>65536)
        return UINT32_MAX;
    if (!w || !h || !d) return 0;
    uint32_t bpp=image_bytes(1,1,format,type,align);
    if (bpp==UINT32_MAX) return bpp;
    uint64_t row=bpp*(p->row ? p->row : (unsigned)w);
    row=(row+align-1)&~(uint64_t)(align-1);
    uint64_t rows=p->y+h-1;
    if (volume) rows+=(uint64_t)(p->height ? p->height : (unsigned)h)*(p->z+d-1);
    uint64_t total=rows*row+(p->x+w)*bpp;
    return total<UINT32_MAX ? (uint32_t)total : UINT32_MAX;
}
