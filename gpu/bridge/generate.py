#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Derive matching typed calls from the actual KitKat API headers."""
import hashlib
from pathlib import Path
import re
import sys

include = Path(sys.argv[1])
out = Path(sys.argv[2])
methods = {}
for path in ("GLES/gl.h", "GLES2/gl2.h", "GLES/glext.h", "GLES3/gl3.h"):
    for line in (include / path).read_text().splitlines():
        m = re.fullmatch(r"GL_API(?:CALL)?\s+(.+?)\s+GL_APIENTRY\s+(gl\w+) *\((.*)\);", line)
        if not m:
            continue
        ret, name, params = m.groups()
        if "glext" in path and not name.startswith("glDrawTex"):
            continue
        params = re.sub(r"\b(\w+)\[4\]", r"*\1", params)
        p = [] if params == "void" else params.split(",")
        types = [re.sub(r"\w+$", "", arg.strip()).strip() for arg in p]
        if not path.startswith("GLES3") or name not in methods:
            methods[name] = ret.strip(), types

# Scalar state mirrored by the client is used to snapshot array data on draw.
hooks = {
    "glBindBuffer": "binding(x0,x1);",
    "glPixelStorei": "alignment(x0,x1);",
    "glClientActiveTexture": "client_unit(x0);",
    "glEnableClientState": "enable_array(x0,1);",
    "glDisableClientState": "enable_array(x0,0);",
    "glEnableVertexAttribArray": "enable_attrib(x0,1);",
    "glDisableVertexAttribArray": "enable_attrib(x0,0);",
}
client, worker, ops, names = [], [], [], []
for name, (ret, types) in sorted(methods.items()):
    if name in ("glDrawArrays", "glGetError", "glUnmapBuffer", "glFlushMappedBufferRange",
                "glFenceSync", "glDeleteSync", "glIsSync", "glClientWaitSync", "glWaitSync",
                "glGetSynciv", "glVertexAttribIPointer", "glBindVertexArray",
                "glDeleteVertexArrays", "glGetActiveUniformBlockiv", "glGetUniformuiv"):

        continue
    params = ", ".join(f"{t} x{i}" for i, t in enumerate(types)) or "void"
    kind, size = "scalar", None
    if "*" in ret:
        continue
    if any("*" in t for t in types):
        if any("*" in t for t in types[:-1]):
            continue
        if re.fullmatch(r"gl(Gen|Delete)(Buffers|Textures|Framebuffers|Renderbuffers|VertexArrays|TransformFeedbacks|Samplers|Queries)", name):
            kind = "output" if "Gen" in name else "input"
            size = "x0"
        elif re.fullmatch(r"glGet(Shader|Program|BufferParameter|RenderbufferParameter|FramebufferAttachmentParameter)iv", name):
            kind, size = "output", "1"
        elif name in ("glDrawBuffers", "glInvalidateFramebuffer"):
            kind, size = "input", "x0" if name=="glDrawBuffers" else "x1"
        elif name in ("glGetQueryiv","glGetQueryObjectuiv","glGetIntegeri_v",
                      "glGetInteger64i_v","glGetBufferParameteri64v"):
            kind, size = "output", "1"
        elif name == "glGetInternalformativ":
            kind, size = "output", "x3"
        elif re.fullmatch(r"glUniformMatrix[234]x[234]fv", name):
            kind, size = "input", f"(uint64_t)x1*{int(name[-5])*int(name[-3])}"
        elif re.fullmatch(r"glUniform[1-4]uiv", name):
            kind, size = "input", f"(uint64_t)x1*{name[-4]}"
        elif name.startswith("glClearBuffer"):
            kind, size = "input", "(x0==0x1800 ? 4 : 1)"
        elif re.fullmatch(r"glVertexAttribI4u?iv",name):
            kind, size = "input", "4"
        elif re.fullmatch(r"glGetVertexAttribIu?iv",name):
            kind, size = "output", "vector_count(x1)"
        elif re.fullmatch(r"gl(Get)?SamplerParameter[if]v",name):
            kind, size = ("output" if name.startswith("glGet") else "input"), "1"
        elif name in ("glGetInteger64v", "glGetFloatv", "glGetIntegerv", "glGetFixedv", "glGetBooleanv"):
            kind, size = "query", "query_count(x0)"
        elif re.fullmatch(r"gl(Load|Mult)Matrix[fx]", name):
            kind, size = "input", "16"
        elif re.fullmatch(r"glUniform(Matrix)?[1-4][fi]v", name):
            k = int(name[-3])
            kind, size = "input", f"(uint64_t)x1*{k*k if 'Matrix' in name else k}"
        elif re.fullmatch(r"glVertexAttrib[1-4]fv", name):
            kind, size = "input", name[-3]
        elif re.fullmatch(r"gl(Get)?(Light|Material|TexParameter|TexEnv|VertexAttrib)[fix]v", name):
            kind = "output" if name.startswith("glGet") else "input"
            size = "vector_count(x1)"
        elif re.fullmatch(r"gl(Fog|LightModel|PointParameter)[fx]v", name):
            kind, size = "input", "vector_count(x0)"
        elif name in ("glCompressedTexImage2D", "glCompressedTexSubImage2D"):
            kind, size = "input", f"x{len(types)-2}"
        elif re.fullmatch(r"glGetClipPlane[fx]", name):
            kind, size = "output", "4"
        elif re.fullmatch(r"glClipPlane[fx]", name):
            kind, size = "input", "4"
        elif name.startswith("glDrawTex"):
            kind, size = "input", "5"
        else:
            continue
    op = "OP_" + name
    ops.append(op)
    names.append(name)
    args, packed = [], []
    for i, typ in enumerate(types):
        if "*" in typ:
            args.append("(void *)data" if kind == "input" else "(void *)out")
        elif typ in ("GLfloat", "GLclampf"):
            args.append(f"real32(a[{i}])")
            packed.append(f"bits(x{i})")
        else:
            args.append(f"({typ})a[{i}]")
            packed.append(f"x{i}")
    words = "ARGS(" + (",".join(packed) or "0") + ")"
    send, result = "NULL,0", ""
    check, after = "", ""
    sync = ret != "void" or name in ("glFinish", "glFlush")
    body = ("GL_GUARD();" if ret == "void" else "GL_GUARD(0);") + hooks.get(name, "")
    # SurfaceFlinger binds one external texture at a time on GL_TEXTURE0.
    if name in ("glEnable", "glDisable", "glBindTexture") or name.startswith("glTexParameter"):
        hook = {"glEnable": "using_external=1;", "glDisable": "using_external=0;",
                "glBindTexture": "external_name=x1;"}.get(name, "")
        body += "\n#ifdef TIMELM_APPS\nif (x0==EXTERNAL_TARGET) {if (compositor() && !timelm_es2()) {" + hook + "}x0=GL_TEXTURE_2D;}\n#endif\n"
    if size:
        idx = len(types)-1
        elem = "1u" if "GLvoid" in types[-1] else f"sizeof(*x{idx})"
        compressed = name in ("glCompressedTexImage2D", "glCompressedTexSubImage2D")
        if compressed:
            # A PBO offset is not client memory, including the zero offset.
            offset_args = ",".join(packed + ["1", f"(uintptr_t)x{idx}"])
            body += f"if(state->pbo_in){{enqueue({op},ARGS({offset_args}),NULL,0);return;}}"
            args[-1] = f"(a[{idx}] ? (void *)(uintptr_t)a[{idx+1}] : (void *)data)"
        client_size = size.replace("query_count", "client_count")
        body += f"uint64_t n=({client_size})*{elem};"
        body += f"if(n>REGION-sizeof(struct command)||(n&&!x{idx})){{fail_gl(GL_INVALID_VALUE);return;}}"
        expr = re.sub(r"\bx(\d+)", r"a[\1]", size.replace("query_count", "worker_count"))
        elem = "1u" if "GLvoid" in types[-1] else f"sizeof({types[-1].replace('const ', '').replace('*','').strip()})"
        check = f"uint64_t n=({expr})*{elem};"
        if kind == "input":
            send = f"x{idx},n"
            if compressed:
                check += (f"if(a[{idx}]){{if(cmd->bytes||!has_buffer(GL_PIXEL_UNPACK_BUFFER_BINDING))return 0;}}"
                          "else if(n!=cmd->bytes)return 0;")
            else:
                check += "if(n!=cmd->bytes)return 0;"
        else:
            sync = True
            check += "if(n>REGION)return 0;"
            after = "r->bytes=n;"
            result = f"if(n && answer.bytes==n)memcpy(x{idx},output,n);"
    if name == "glDrawArraysInstanced":
        body += "if(x1<0||x2<0||x3<0){fail_gl(GL_INVALID_VALUE);return;} if(x2 && !snapshot((unsigned)x1+x2))return;"
    if name == "glGetIntegerv":
        body += ("if(timelm_es3()){if(x0==GL_NUM_EXTENSIONS){*x1=extension_count();return;}"
                 "if(x0==GL_MAJOR_VERSION||x0==GL_MINOR_VERSION){*x1=x0==GL_MAJOR_VERSION?3:0;return;}}")
        body += "GLint *cached=limit_slot(x0); if(cached && *cached>0){*x1=*cached;return;}"
        result += "if(cached && answer.bytes==4 && *x1>0)*cached=*x1;"
    if name == "glDeleteTextures":
        body += "\n#ifdef TIMELM_APPS\nrelease_textures(x0,x1);\n#endif\n"
    if name == "glDeleteBuffers":
        body += "deleted_buffers(x0,x1);"
    if name == "glCompressedTexImage2D":
        body += ("\n#ifdef TIMELM_WINDOW\n"
                 "if(!state->pbo_in && x2==0x8d64){upload_etc1(x0,x1,x3,x4,x5,x6,x7);return;}\n#endif\n")
    prefix = "return " if ret != "void" else ""
    action = "call" if sync else "enqueue"
    body += f"{prefix}{action}({op},{words},{send});{result}"
    client.append(f"{ret} {name}({params})\n{{ {body} }}")
    args_t = ", ".join(types) or "void"
    assignment = "r->value=" if prefix else ""
    worker.append(f"""case {op}: {{
    static __eglMustCastToProperFunctionPointerType p;
    if(!p) p=eglGetProcAddress("{name}");
    if(!p) return 0;
    {check}
    {assignment}(({ret} (*)({args_t}))p)({','.join(args)});
    {after}
    return 1;
}}""")
manual = sorted(name for name in methods if name not in names and
                re.search(r"\b" + name + r"\(", Path(__file__).with_name("es3-client.h").read_text()))
(out/"es3-lookup.inc").write_text("".join(f"ENTRY({n})\n" for n in manual))
version = hashlib.sha256(Path(__file__).with_name("wire.h").read_bytes() +
                         "\n".join(worker).encode()).hexdigest()[:8]
(out/"ops.h").write_text(f'#define WIRE_LABEL "timelm-gles3-wire-{version}"\n' +
                         f"#define WIRE_VERSION 0x{version}u\nenum {{ FIRST_OP=SCALAR_BASE,\n" +
                          ",\n".join(ops) + "\n};\n")
(out/"encode.inc").write_text("\n".join(client)+"\n")
(out/"decode.inc").write_text("\n".join(worker)+"\n")
(out/"lookup.inc").write_text("".join(f"ENTRY({n})\n" for n in names))
print(f"Generated {len(names)} calls for wire {version}")
