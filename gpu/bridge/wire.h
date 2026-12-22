/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdint.h>
#include <string.h>
/* Both targets are little endian. No native pointers or long fields. */
/* FRAME_IMPORT carries surface, slot, stride, width, height, reset.
 * FRAME_SELECT carries surface, slot and a fail-closed batch flag.
 * This layout participates in the generated handshake version. */
enum { FRAME_SLOTS = 3, REGION = 8*1024*1024, WORDS = 12, SLOTS = 256 };
/* Imported ashmem travels by descriptor, never through the RPC payload.
 * Cover both orientations of the panel, including A6xx pitch padding. */
enum { MAX_IMPORT = 12*1024*1024 };
#ifdef TIMELM_APPS
#define ENDPOINT "/dev/socket/timelm_gpu"
#elif defined(TIMELM_WINDOW)
#define ENDPOINT "/data/local/tmp/timelm-e105/ipc/timelm-gpu.sock"
#else
#define ENDPOINT "timelm-gpu.sock"
#endif
#define ARGS(...) ((uint32_t[WORDS]){__VA_ARGS__})
struct command { uint32_t op, bytes, a[WORDS]; };
struct ticket { uint32_t serial, bytes; };
/* TEXTURE_IMPORT a[4] is the client EGLImage lifetime token. */
/* FRAME_DONE value 3 transfers exactly one native sync_file. */
struct answer { uint32_t serial, value, bytes, error; };
enum {
    INIT = 1, TERM, CONFIGS, CONFIG_ATTR, CONTEXT, PBUFFER, CURRENT,
    DESTROY_CTX, DESTROY_SURF, SWAP, SURFACE_ATTR, CTX_ATTR, QUERY_STRING,
    BIND_API, WAIT_CLIENT, ARRAY, DRAW, INDEXED, SHADER, GL_STRING, READ_PIXELS,
    GET_LOG, GET_VALUES, UPLOAD, BUFFER, PRECISION, GET_UNIFORM, GET_LOCATION,
    ACTIVE, ATTACHED, ATTRIBUTE, BINARY, PRESENT, FRAME_IMPORT, FRAME_SELECT, FRAME_DONE, TEXTURE_IMPORT,
    VERTEX_BIND, VERTEX_DELETE, VERTEX_POINTER, ES3_INVALIDATE,
    MAP_RANGE, MAP_WRITE, MAP_END, SYNC_CREATE, SYNC_COMMAND,
    VARYINGS, UNIFORM_IDS, UNIFORM_INFO, BLOCK_INFO, PROGRAM_BINARY,
    TEX_VOLUME, DISCARD, FENCE_EXPORT, FENCE_WAIT, SCALAR_BASE = 128
};
static inline uint32_t align8(uint32_t n) { return (n+7u) & ~7u; }
static inline uint32_t bits(float f) { uint32_t n; memcpy(&n, &f, 4); return n; }
static inline float real32(uint32_t n) { float f; memcpy(&f, &n, 4); return f; }
