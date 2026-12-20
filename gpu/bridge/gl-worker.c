/* SPDX-License-Identifier: Apache-2.0 */
#include <EGL/egl.h>
#include <GLES/gl.h>
#include <GLES2/gl2.h>
#include <stdlib.h>
#include "wire.h"
#include "ops.h"
#include "formats.h"

static int vertex_array(const uint32_t *a, const void *data, uint32_t bytes)
{
    /* Preserve each snapshot even when a large draw spans multiple batches.
     * The client resends every enabled descriptor on the next draw. */
    static void *arrays[28];
    unsigned slot = a[0];
    if (slot >= 28 || a[1] > 4 || !a[1] || a[8] >= 8) return 0;
    const void *ptr;
    if (a[5]) {
        if (bytes) return 0;
        ptr = (const void *)(uintptr_t)a[6];
    } else {
        if (!bytes) return 0;
        void *next = realloc(arrays[slot], bytes);
        if (!next) return 0;
        arrays[slot] = next;
        memcpy(next, data, bytes);
        ptr = next;
    }
    glBindBuffer(GL_ARRAY_BUFFER, a[5]);
    if (slot == 0) glVertexPointer(a[1],a[2],a[4],ptr);
    else if (slot == 1) glNormalPointer(a[2],a[4],ptr);
    else if (slot == 2) glColorPointer(a[1],a[2],a[4],ptr);
    else if (slot == 27) glPointSizePointerOES(a[2],a[4],ptr);
    else if (slot < 11) {
        glClientActiveTexture(GL_TEXTURE0+slot-3);
        glTexCoordPointer(a[1],a[2],a[4],ptr);
        glClientActiveTexture(GL_TEXTURE0+a[8]);
    } else glVertexAttribPointer(slot-11,a[1],a[2],a[3],a[4],ptr);
    glBindBuffer(GL_ARRAY_BUFFER, a[7]);
    return 1;
}

int graphics(const struct command *cmd, const uint8_t *data, uint8_t *out, struct answer *r)
{
    const uint32_t *a = cmd->a;
    uint32_t size = cmd->bytes;
    switch (cmd->op) {
#include "decode.inc"
    case GET_VALUES: r->value = glGetError(); break;
    case GL_STRING: {
        const char *s = (const char *)glGetString(a[0]);
        if (s && strlen(s) < REGION) {
            r->bytes = strlen(s)+1;
            memcpy(out, s, r->bytes);
            r->value = 1;
        }
        break;
    }
    case ARRAY: return vertex_array(a, data, size);
    case DRAW: glDrawArrays(a[0],a[1],a[2]); break;
    case INDEXED:
        if (!a[3] && (uint64_t)a[1]*(a[2] == GL_UNSIGNED_BYTE ? 1 : 2) != size) return 0;
        glDrawElements(a[0],a[1],a[2],a[3] ? (const void *)(uintptr_t)a[4] : data);
        break;
    case BUFFER:
        if ((size || a[3]) && size != a[1]) return 0;
        if (a[3]) glBufferSubData(a[0],a[2],a[1],data);
        else glBufferData(a[0],a[1],size ? data : NULL,a[2]);
        break;
    case UPLOAD:
        if ((size || a[8]) && size != image_bytes(a[3],a[4],a[6],a[7],a[9])) return 0;
        if (a[8]) glTexSubImage2D(a[0],a[1],a[2],a[5],a[3],a[4],a[6],a[7],data);
        else glTexImage2D(a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7],size ? data : NULL);
        break;
    case READ_PIXELS:
        r->bytes = image_bytes(a[2],a[3],a[4],a[5],a[6]);
        if (r->bytes > REGION) return 0;
        glReadPixels(a[0],a[1],a[2],a[3],a[4],a[5],out);
        break;
    case SHADER: {
        const char *s = (const char *)data;
        GLint length = size;
        glShaderSource(a[0],1,&s,&length);
        break;
    }
    case GET_LOG: {
        GLsizei len = 0;
        if (a[2] > REGION) return 0;
        if (!a[0]) glGetProgramInfoLog(a[1],a[2],&len,(char *)out);
        else if (a[0]==1) glGetShaderInfoLog(a[1],a[2],&len,(char *)out);
        else glGetShaderSource(a[1],a[2],&len,(char *)out);
        r->value = len;
        r->bytes = a[2] ? len+1 : 0;
        break;
    }
    case ATTRIBUTE:
    case GET_LOCATION:
        if (!size || data[size-1]) return 0;
        if (cmd->op == ATTRIBUTE) glBindAttribLocation(a[0],a[1],(const char *)data);
        else if (a[1]) r->value = glGetUniformLocation(a[0],(const char *)data);
        else r->value = glGetAttribLocation(a[0],(const char *)data);
        break;
    default: return 0;
    }
    return 1;
}
