// SPDX-License-Identifier: Apache-2.0
#pragma once
// LP64 camera_module 2.5, camera3_device 3.5 and QTI gralloccore layouts.
// This header is only built with the NDK. Never pass these objects to JB.
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <dlfcn.h>
#include <unistd.h>

typedef struct {
    uint32_t tag;
    uint16_t api, hal;
    const char *id, *name, *author;
    void *methods, *dso;
    uint64_t pad[25];
    int (*count)(void);
    int (*info)(int, void *);
    int (*callbacks)(void *);
    void (*tags)(void *);
    void *openlegacy, *torch;
    int (*init)(void);
} Mod;

typedef struct {
    int facing, angle;
    unsigned version;
    const void *meta;
    int cost;
    char **conflicts;
    size_t count;
} Info;

typedef struct {
    int type;
    unsigned width, height;
    int format;
    unsigned usage, max;
    void *priv;
    int space, rotation;
    const char *id;
    void *pad[6];
} Stream;
typedef struct {
    unsigned count;
    Stream **streams;
    unsigned mode;
    const void *settings;
} Config;
typedef struct {
    int version, nfd, nint, fds[0];
} Handle;
typedef struct {
    Stream *stream;
    const Handle **handle;
    int status, acquire, release;
} Buffer;
typedef struct {
    uint32_t number;
    const void *settings;
    Buffer *input;
    unsigned count;
    const Buffer *out;
    unsigned nphys;
    const char **ids;
    const void **meta;
} Request;
typedef struct {
    uint32_t number;
    const void *meta;
    unsigned count;
    const Buffer *out;
    const Buffer *in;
    unsigned partial, nphys;
    const char **ids;
    const void **physical;
} Result;
typedef struct Device Device;
typedef struct {
    int (*init)(Device *, const void *);
    int (*config)(Device *, Config *);
    void *reg;
    const void *(*defaults)(Device *, int);
    int (*request)(Device *, Request *);
    void *tags, *dump;
    int (*flush)(Device *);
} Ops;
struct Device {
    uint32_t tag, version;
    Mod *module;
    uint64_t pad[12];
    int (*close)(Device *);
    Ops *ops;
    void *priv;
};
typedef struct {
    int (*open)(Mod *, const char *, Device **);
} Methods;

typedef struct {
    char name[24];
    int w, h, fmt;
    uint32_t layers;
    uint64_t usage, id, reserved;
} QDesc;
typedef struct {
    void *y, *cb, *cr;
    size_t ys, cs, step;
    uint32_t reserved[8];
} YUV;
typedef struct {
    void *bm;
    int (*alloc)(void *, QDesc *, const Handle **, unsigned, _Bool);
    int (*release)(void *, const Handle *);
    int (*lock)(void *, const Handle *, uint64_t);
    int (*unlock)(void *, const Handle *);
    int (*layout)(const Handle *, YUV *);
} Alloc;

_Static_assert(sizeof(void *) == 8 && sizeof(QDesc) == 64, "requires Kona LP64 gralloc");
_Static_assert(__builtin_offsetof(Mod, count) == 248, "LP64 module prefix");
