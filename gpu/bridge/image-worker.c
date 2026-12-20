/* SPDX-License-Identifier: Apache-2.0 */
/* A texture transfer is issued only when SurfaceFlinger really draws a layer.
 * The compositor can keep using its existing texture until the next latch. */
#include <EGL/egl.h>
#include <GLES/gl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <stdlib.h>
#include "wire.h"

int texture_import(const uint32_t *a, int fd)
{
    unsigned width=a[0], height=a[1], stride=a[2], format=a[3];
    if (!eglGetCurrentContext() || !width || !height || width>stride ||
        stride>8192 || height>8192 || format<1 || format>5) return 0;
    unsigned bytes=format==4 ? 2 : format==3 ? 3 : 4;
    size_t len=(size_t)stride*bytes*height;
    if (len>64*1024*1024) return 0;
    int size=ioctl(fd,_IO(0x77,4));
    if (size<0 || (size_t)size<len) return 0;
    const uint8_t *data=mmap(NULL,len,PROT_READ,MAP_SHARED,fd,0);
    if (data==MAP_FAILED) return 0;
    GLint align=4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    GLenum type=format==4 ? GL_UNSIGNED_SHORT_5_6_5 : GL_UNSIGNED_BYTE;
    GLenum rgb=bytes==4 ? GL_RGBA : GL_RGB;
    uint8_t *packed=NULL;
    if (stride!=width || format==5) {
        packed=malloc((size_t)width*height*bytes);
        if (!packed) { glPixelStorei(GL_UNPACK_ALIGNMENT,align); munmap((void*)data,len); return 0; }
        for (unsigned y=0;y<height;++y) {
            uint8_t *dst=packed+y*width*bytes;
            memcpy(dst,data+y*stride*bytes,width*bytes);
            if (format==5) for (unsigned x=0;x<width;x++) {
                uint8_t tmp=dst[4*x]; dst[4*x]=dst[4*x+2]; dst[4*x+2]=tmp;
            }
        }
    }
    glTexImage2D(GL_TEXTURE_2D,0,rgb,width,height,0,rgb,type,packed ? packed : data);
    glPixelStorei(GL_UNPACK_ALIGNMENT,align);
    free(packed);
    munmap((void*)data,len);
    return 1;
}
