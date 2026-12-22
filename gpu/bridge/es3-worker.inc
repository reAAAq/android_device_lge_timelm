/* SPDX-License-Identifier: Apache-2.0 */
case VERTEX_BIND:
    glBindVertexArray(a[0]);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING,(GLint *)out);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,(GLint *)&r->value);
    r->bytes=4;
    break;
case VERTEX_DELETE:
    if ((uint64_t)a[0]*4!=size) return 0;
    glDeleteVertexArrays(a[0],(const GLuint *)data);
    break;
case VERTEX_POINTER: {
    GLint vbo=0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&vbo);
    if (!vbo && a[5]) return 0;
    const void *p=(const void *)(uintptr_t)a[5];
    if (a[6]) glVertexAttribIPointer(a[0],a[1],a[2],a[4],p);
    else glVertexAttribPointer(a[0],a[1],a[2],a[3],a[4],p);
    break;
}
case ES3_INVALIDATE:
    if ((uint64_t)a[1]*4!=size) return 0;
    glInvalidateSubFramebuffer(a[0],a[1],(const GLenum *)data,a[2],a[3],a[4],a[5]);
    break;
case MAP_RANGE: {
    if (a[2]>REGION) return 0;
    void *ptr=glMapBufferRange(a[0],a[1],a[2],a[3]);
    if (ptr) {
        r->value=1;
        if (a[3]&GL_MAP_READ_BIT) { memcpy(out,ptr,a[2]); r->bytes=a[2]; }
    }
    break;
}
case MAP_WRITE:
case MAP_END: {
    if (size) {
        void *ptr=NULL;
        GLint n=0, flags=0;
        glGetBufferPointerv(a[0],GL_BUFFER_MAP_POINTER,&ptr);
        glGetBufferParameteriv(a[0],GL_BUFFER_MAP_LENGTH,&n);
        glGetBufferParameteriv(a[0],GL_BUFFER_ACCESS_FLAGS,&flags);
        if (!ptr || n<0 || !(flags&GL_MAP_WRITE_BIT) || (uint64_t)a[1]+size>(unsigned)n) return 0;
        memcpy((uint8_t *)ptr+a[1],data,size);
    }
    if (cmd->op==MAP_WRITE) glFlushMappedBufferRange(a[0],a[1],size);
    else r->value=glUnmapBuffer(a[0]);
    break;
}
case SYNC_CREATE:
    for (unsigned i=1;i<SLOTS;i++) if (!syncs[i]) {
        syncs[i]=glFenceSync(a[0],a[1]);
        if (syncs[i]) r->value=i;
        break;
    }
    break;
case SYNC_COMMAND: {
    GLsync s=a[0]<SLOTS ? syncs[a[0]] : NULL;
    GLuint64 timeout=a[3]|((GLuint64)a[4]<<32);
    switch (a[1]) {
    case 0: r->value=glIsSync(s); break;
    case 1: if (s) { glDeleteSync(s); syncs[a[0]]=NULL; } break;
    case 2: r->value=glClientWaitSync(s,a[2],timeout); break;
    case 3: glWaitSync(s,a[2],timeout); break;
    case 4: {
        GLsizei n=0;
        glGetSynciv(s,a[2],a[3]?1:0,&n,(GLint *)out);
        r->bytes=n*4;
        break;
    }
    default: return 0;
    }
    break;
}
case VARYINGS:
case UNIFORM_IDS: {
    if (a[1]>4096) return 0;
    const GLchar *strings[4096];
    const uint8_t *ptr=data;
    for (unsigned i=0;i<a[1];i++) {
        strings[i]=(const char *)ptr;
        ptr=memchr(ptr,0,data+size-ptr);
        if (!ptr) return 0;
        ++ptr;
    }
    if (cmd->op==VARYINGS) glTransformFeedbackVaryings(a[0],a[1],strings,a[2]);
    else {
        glGetUniformIndices(a[0],a[1],strings,(GLuint *)out);
        r->bytes=a[1]*4;
    }
    break;
}
case UNIFORM_INFO:
    if (a[1]>4096 || size!=a[1]*4) return 0;
    glGetActiveUniformsiv(a[0],a[1],(const GLuint *)data,a[2],(GLint *)out);
    r->bytes=a[1]*4;
    break;
case BLOCK_INFO: {
    GLint n=1;
    if (a[2]==GL_UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES)
        glGetActiveUniformBlockiv(a[0],a[1],GL_UNIFORM_BLOCK_ACTIVE_UNIFORMS,&n);
    if (n<0 || n>REGION/4) return 0;
    glGetActiveUniformBlockiv(a[0],a[1],a[2],(GLint *)out);
    r->bytes=n*4;
    break;
}
case PROGRAM_BINARY:
    if (a[2]) {
        if (a[1]!=size) return 0;
        glProgramBinary(a[0],a[3],data,size);
    } else {
        if (a[1]>REGION) return 0;
        GLsizei n=0;
        glGetProgramBinary(a[0],a[1],&n,&r->value,out);
        r->bytes=n;
    }
    break;
case TEX_VOLUME: {
    if (!es3_context()) return 0;
    unsigned mode=a[10]&3;
    const void *p=size ? data : NULL;
    if (a[10]&4) {
        if (!has_buffer(GL_PIXEL_UNPACK_BUFFER_BINDING)) return 0;
        p=(const void *)(uintptr_t)a[11];
    } else if (size || (mode&1)) {
        unsigned expected=(mode&2) ? a[9] : pixel_span(0,a[5],a[6],a[7],a[8],a[9],a[11],1);
        if (expected!=size) return 0;
    }
    switch (mode) {
    case 0: glTexImage3D(a[0],a[1],a[2],a[5],a[6],a[7],a[3],a[8],a[9],p); break;
    case 1: glTexSubImage3D(a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7],a[8],a[9],p); break;
    case 2: glCompressedTexImage3D(a[0],a[1],a[2],a[5],a[6],a[7],a[3],a[9],p); break;
    case 3: glCompressedTexSubImage3D(a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7],a[8],a[9],p); break;
    }
    break;
}
