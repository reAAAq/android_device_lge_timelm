// SPDX-License-Identifier: Apache-2.0
// A small supervisor owns the socket and never loads vendor code.
// Its unprivileged child initializes the module once per process.
#include "kona.h"
#include "wire.h"
#include <sys/socket.h>
#include <sys/wait.h>
#include <sys/prctl.h>
#include <signal.h>
#include <errno.h>
#include <grp.h>
#include <string.h>
#include <pthread.h>
#include <poll.h>
#include <time.h>

static Alloc g;
static int setupalloc() {
    void *lib = dlopen("libgralloccore.so", RTLD_NOW);
    if (!lib) {
        printf("allocator error %s\n", dlerror());
        return -1;
    }
    void *(*get)(void) = dlsym(lib, "_ZN7gralloc13BufferManager11GetInstanceEv");
    g.alloc = dlsym(
        lib,
        "_ZN7gralloc13BufferManager14AllocateBufferERKNS_16BufferDescriptorEPPK13native_handlejb");
    g.release = dlsym(lib, "_ZN7gralloc13BufferManager13ReleaseBufferEPK16private_handle_t");
    g.lock = dlsym(lib, "_ZN7gralloc13BufferManager10LockBufferEPK16private_handle_tm");
    g.unlock = dlsym(lib, "_ZN7gralloc13BufferManager12UnlockBufferEPK16private_handle_t");
    g.layout = dlsym(lib, "_ZN7gralloc15GetYUVPlaneInfoEPK16private_handle_tP13android_ycbcr");
    if (!get || !g.alloc || !g.release || !g.lock || !g.unlock || !g.layout) {
        printf("symbol error %s\n", dlerror());
        return -2;
    }
    g.bm = get();
    return !g.bm;
}

static void status(const void *ctx, int id, int state) {}
static void torch(const void *ctx, const char *id, int state) {}
static struct {
    void (*status)(const void *, int, int);
    void (*torch)(const void *, const char *, int);
} moduleCB = {status, torch};

// CamX accepts eight buffers but blocks the request thread while the
// queue drains. Bound in-flight capture so the same thread can service
// the HAL1 socket once per sensor frame.
enum { SLOTS = 4 };
static const Handle *buffers[SLOTS];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
// Free and completed buffers are disjoint. A returned handle is reused only
// after its release fence and the CPU read have both completed.
static unsigned freeSlots, ready;
static int failed;
static uint8_t frame[PHOTO_BYTES];

static void result(const void *ctx, const Result *r) {
    for (unsigned i = 0; i < r->count; i++) {
        const Buffer *b = r->out + i;
        int ok = !b->status;
        if (b->release >= 0) {
            struct pollfd evt = {b->release, POLLIN, 0};
            if (poll(&evt, 1, 1500) <= 0 || !(evt.revents & POLLIN))
                ok = 0;
            close(b->release);
        }
        pthread_mutex_lock(&lock);
        unsigned k = 0;
        while (k < SLOTS && buffers[k] != *b->handle)
            k++;
        if (!ok || k == SLOTS)
            failed = 1;
        else {
            freeSlots |= ready;
            ready = 1u << k;
        }
        pthread_mutex_unlock(&lock);
    }
}
static void notify(const void *ctx, const int *m) {
    if (m[0] == 1) {
        pthread_mutex_lock(&lock);
        failed = 1;
        pthread_mutex_unlock(&lock);
    }
}
static struct {
    void (*result)(const void *, const Result *);
    void (*notify)(const void *, const int *);
    void *rest[2];
} cb = {result, notify, {0}};

static int unpack(const Handle *h, int photo) {
    if (g.lock(g.bm, h, 3))
        return -1;
    YUV planes[3] = {0};
    YUV *p = planes;
    int rc = g.layout(h, p);
    int scale = photo ? 1 : 3, w = PHOTO_W / scale, height = PHOTO_H / scale;
    if (!rc && p->y && p->cb && p->cr && p->ys >= PHOTO_W && p->ys <= 8192 &&
        (p->step == 1 || p->step == 2) && p->cs >= PHOTO_W * p->step / 2 && p->cs <= 8192) {
        uint8_t *out = frame;
        for (int j = 0; j < height; j++) {
            const uint8_t *line = (const uint8_t *)p->y + (j * scale + scale / 2) * p->ys;
            if (photo) {
                memcpy(out, line, w);
                out += w;
            } else
                for (int x = 0; x < w; x++)
                    *out++ = line[x * scale + 1];
        }
        for (int j = 0; j < height / 2; j++) {
            size_t row = (j * scale + scale / 2) * p->cs;
            const uint8_t *cr = (const uint8_t *)p->cr + row, *cb = (const uint8_t *)p->cb + row;
            for (int x = 0; x < w / 2; x++) {
                size_t offset = (x * scale + scale / 2) * p->step;
                *out++ = cr[offset];
                *out++ = cb[offset];
            }
        }
    } else
        rc = -1;
    if (g.unlock(g.bm, h))
        rc = -1;
    return rc;
}

static int sendFrame(int fd, size_t bytes) {
    for (size_t n = 0; n < bytes;) {
        ssize_t count = send(fd, frame + n, bytes - n, MSG_NOSIGNAL);
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            return -1;
        n += count;
    }
    return 0;
}

// Clone the read-only camera3 preview template. The default 7..30 fps
// auto-exposure range stalls this legacy pipeline in low light.
typedef struct {
    size_t index;
    uint32_t tag;
    uint8_t type;
    size_t count;
    union {
        int32_t *i32;
        void *data;
    } value;
} MetadataEntry;
typedef struct {
    void *data;
    void (*release)(void *);
} SessionSettings;

static int previewSettings(SessionSettings *out, const void *settings) {
    static void *lib;
    if (!settings)
        return -1;
    if (!lib)
        lib = dlopen("libcamera_metadata.so", RTLD_NOW);
    if (!lib)
        return -1;
    void *(*clone)(const void *) = dlsym(lib, "clone_camera_metadata");
    int (*get)(void *, uint32_t, MetadataEntry *) = dlsym(lib, "find_camera_metadata_entry");
    out->release = dlsym(lib, "free_camera_metadata");
    if (!clone || !get || !out->release)
        return -1;
    out->data = clone(settings);
    MetadataEntry e;
    const unsigned controlAeTargetFpsRange = 0x10005;
    if (!out->data || get(out->data, controlAeTargetFpsRange, &e) || e.type != 1 ||
        e.count != 2 || e.value.i32[1] != 30)
        return -1;
    e.value.i32[0] = 30;
    return 0;
}

static int pump(int fd, Device *d, Stream *s, SessionSettings *settings) {
    if (s->max < 3 || previewSettings(settings, d->ops->defaults(d, 1)))
        return 10;
    unsigned n = s->max < SLOTS ? s->max : SLOTS;
    QDesc desc = {
        .w = s->width, .h = s->height, .fmt = 35, .layers = 1, .usage = s->usage | 0x20003};
    for (unsigned i = 0; i < n; i++)
        if (g.alloc(g.bm, &desc, &buffers[i], 0, 0) || !buffers[i])
            return 11;
    unsigned count = 0, delivered = 0;
    freeSlots = (1u << n) - 1;
    char command = 0;
    time_t last = time(NULL);
    while (1) {
        struct pollfd peer = {fd, command ? 0 : POLLIN, 0};
        if (poll(&peer, 1, 4) < 0 && errno != EINTR)
            return 12;
        if (peer.revents & (POLLERR | POLLHUP | POLLNVAL))
            break;
        if (peer.revents & POLLIN) {
            if (recv(fd, &command, 1, 0) != 1)
                break;
            if (command != PREVIEW && command != PHOTO)
                return 13;
        }
        pthread_mutex_lock(&lock);
        unsigned sendSlot = command ? ready : 0;
        if (sendSlot)
            ready = 0;
        unsigned submit = freeSlots;
        freeSlots = 0;
        int error = failed;
        pthread_mutex_unlock(&lock);
        if (error || time(NULL) - last > 12)
            return 14;
        if (sendSlot) {
            int photo = command == PHOTO;
            if (unpack(buffers[__builtin_ctz(sendSlot)], photo))
                return 15;
            if (sendFrame(fd, photo ? PHOTO_BYTES : PREVIEW_BYTES))
                break;
            command = 0;
            alarm(25);
            delivered++;
            last = time(NULL);
            submit |= sendSlot;
        }
        for (unsigned i = 0; i < n; i++)
            if (submit & (1u << i)) {
                Buffer output = {s, &buffers[i], 0, -1, -1};
                Request request = {
                    .number = ++count, .settings = settings->data, .count = 1, .out = &output};
                if (d->ops->request(d, &request))
                    return 16;
            }
    }
    fprintf(stderr, "camera frames=%u\n", delivered);
    return 0;
}

static int enumerate(Mod **module) {
    void *lib = dlopen("/vendor/lib64/hw/camera.kona.so", RTLD_NOW | RTLD_LOCAL);
    if (!lib)
        return 1;
    Mod *m = dlsym(lib, "HMI");
    if (!m || m->api != 0x205 || !m->methods || !m->count || !m->info)
        return 2;
    if (m->init && m->init())
        return 3;
    if (m->count() < 1 || (m->callbacks && m->callbacks(&moduleCB)))
        return 4;
    Info info = {0};
    if (m->info(0, &info) || info.facing != 0 || info.angle != 90 || info.version != 0x305)
        return 5;
    *module = m;
    return 0;
}

static int session(Mod *m, int fd) {
    // Only one client runs at a time. The prior close completed before
    // this session can register callbacks or reuse any slot.
    SessionSettings settings = {0};
    freeSlots = ready = 0;
    failed = 0;
    memset(buffers, 0, sizeof(buffers));
    Device *d = 0;
    if (((Methods *)m->methods)->open(m, "0", &d) || !d)
        return 6;
    int rc = 7;
    Stream s = {.width = PHOTO_W,
                .height = PHOTO_H,
                .format = 35,
                .usage = 3,
                .space = 0x8c20000,
                .id = ""};
    Stream *p = &s;
    Config cfg = {1, &p, 0, NULL};
    if (!d->ops->init(d, &cb) && !d->ops->config(d, &cfg) && (g.bm || !setupalloc())) {
        rc = pump(fd, d, &s, &settings);
        if (d->ops->flush(d))
            rc = 17;
        else
            for (unsigned i = 0; i < SLOTS; i++)
                if (buffers[i] && g.release(g.bm, buffers[i]))
                    rc = 19;
    }
    if (d->close(d))
        rc = 18;
    if (settings.data)
        settings.release(settings.data);
    memset(frame, 0, sizeof(frame));
    return rc;
}

// Init owns the socket. Do not open the camera until a live media client
// has actually requested a frame, including clients queued during boot.
static int nextClient(int server) {
    for (;;) {
        int fd = accept(server, NULL, NULL);
        if (fd < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        struct ucred peer;
        socklen_t size = sizeof(peer);
        struct timeval timeout = {3, 0};
        char cmd;
        if (!getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &size) &&
            size == sizeof(peer) && peer.uid == 1013 &&
            !setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) &&
            !setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) &&
            recv(fd, &cmd, 1, MSG_PEEK) == 1 && (cmd == PREVIEW || cmd == PHOTO))
            return fd;
        close(fd);
    }
}

// Keep the initialized module across opens. The HAL device, buffers and
// request settings are private to one session and torn down on disconnect.
static int serve(int server, int preload) {
    if (prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() == 1)
        return 23;
    Mod *module = NULL;
    if (preload) {
        alarm(25);
        int rc = enumerate(&module);
        if (rc)
            return rc;
        alarm(0);
    }
    for (;;) {
        int fd = nextClient(server);
        if (fd < 0)
            return 22;
        alarm(25);
        int rc = module ? 0 : enumerate(&module);
        if (!rc)
            rc = session(module, fd);
        close(fd);
        if (rc)
            return rc;
        alarm(0);
    }
}

int main(void) {
    const char *value = getenv("ANDROID_SOCKET_" CAMERA_SOCKET);
    if (!value || setgroups(0, NULL) || setgid(1006) || setuid(1006))
        return 20;
    int server = atoi(value);
    if (listen(server, 2))
        return 21;
    int preload = 1;
    for (;;) {
        pid_t child = fork();
        if (!child)
            _exit(serve(server, preload));
        if (child < 0) {
            sleep(1);
            continue;
        }
        int status = 0;
        while (waitpid(child, &status, 0) < 0)
            if (errno != EINTR)
                return 24;
        fprintf(stderr, "camera worker exited: status=%d\n", status);
        // Never spin on a faulty module. A fresh child retries only after
        // CameraService requests a frame, then retains the recovered module.
        preload = 0;
    }
}
