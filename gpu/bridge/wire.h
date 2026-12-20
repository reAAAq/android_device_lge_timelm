/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdint.h>
#include <string.h>
/* Both targets are little endian. No native pointers or long fields. */
enum { REGION = 8*1024*1024, WORDS = 12, SLOTS = 64 };
#define ENDPOINT "timelm-gpu.sock"
#define ARGS(...) ((uint32_t[WORDS]){__VA_ARGS__})
struct command { uint32_t op, bytes, a[WORDS]; };
struct ticket { uint32_t serial, bytes; };
struct answer { uint32_t serial, value, bytes, error; };
enum {
    INIT = 1, TERM, CONFIGS, CONFIG_ATTR, CONTEXT, PBUFFER, CURRENT,
    DESTROY_CTX, DESTROY_SURF, SWAP, SURFACE_ATTR, CTX_ATTR, QUERY_STRING,
    BIND_API, WAIT_CLIENT, ARRAY, DRAW, INDEXED, SHADER, GL_STRING, READ_PIXELS,
    GET_LOG, GET_VALUES, UPLOAD, BUFFER, VECTOR, GET_UNIFORM, GET_LOCATION,
    GEN_OBJECTS, DELETE_OBJECTS, ATTRIBUTE, SET_POINTER, SCALAR_BASE = 128
};
static inline uint32_t align8(uint32_t n) { return (n+7u) & ~7u; }
static inline uint32_t bits(float f) { uint32_t n; memcpy(&n, &f, 4); return n; }
static inline float real32(uint32_t n) { float f; memcpy(&f, &n, 4); return f; }
