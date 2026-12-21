// SPDX-License-Identifier: Apache-2.0
// CameraService is the sole client. The arm64 worker owns CamX, this
// module owns the legacy window, Camera callbacks and JPEG lifetime.
#define LOG_TAG "TimelmCamera"
#include <hardware/camera.h>
#include <cutils/log.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <pthread.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include "wire.h"
#include "image.h"
#include "record.h"

enum { VIDEO_SLOTS = 6 };

static const char defaults[] =
    "preview-size=640x480;preview-size-values=640x480;preview-format=yuv420sp;"
    "preview-format-values=yuv420sp;picture-size=1920x1440;picture-size-values=1920x1440;"
    "picture-format=jpeg;picture-format-values=jpeg;preview-frame-rate=30;"
    "preview-frame-rate-values=30;preview-fps-range=30000,30000;preview-fps-range-values=(15000,"
    "30000);"
    "jpeg-quality=90;jpeg-thumbnail-width=0;jpeg-thumbnail-height=0;"
    "jpeg-thumbnail-size-values=0x0;jpeg-thumbnail-quality=90;rotation=0;"
    "focus-mode=fixed;focus-mode-values=fixed;focal-length=5.58;focus-distances=0.1,1.0,Infinity;"
    "vertical-view-angle=50;horizontal-view-angle=64;whitebalance=auto;whitebalance-values=auto;"
    "effect=none;effect-values=none;scene-mode=auto;scene-mode-values=auto;"
    "flash-mode=off;flash-mode-values=off;antibanding=auto;antibanding-values=auto;"
    "exposure-compensation=0;min-exposure-compensation=0;max-exposure-compensation=0;"
    "exposure-compensation-step=1;zoom-supported=false;smooth-zoom-supported=false;"
    "video-snapshot-supported=false;video-stabilization-supported=false;"
    "video-size=640x480;video-size-values=640x480;video-frame-format=yuv420p;"
    "preferred-preview-size-for-video=640x480;recording-hint=false";

typedef struct {
    camera_notify_callback notify;
    camera_data_callback data;
    camera_data_timestamp_callback timestamp;
    camera_request_memory alloc;
    void *user;
    int32_t mask;
} Callbacks;
typedef struct {
    camera_device_t device;
    const gralloc_module_t *gralloc;
    pthread_t thread;
    pthread_mutex_t mutex;
    pthread_cond_t wake;
    preview_stream_ops_t *window;
    Callbacks callbacks;
    char *params;
    int quality, rotation;
    int quit, active, shot, fd, recording;
    camera_memory_t *video[VIDEO_SLOTS];
    unsigned generation, frames, queued, pictures;
} Camera;

static int window(camera_device_t *d, preview_stream_ops_t *w) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    c->window = NULL;
    int rc = 0, min = 0;
    if (w) {
        rc = w->get_min_undequeued_buffer_count(w, &min);
        if (!rc)
            rc = w->set_usage(w, GRALLOC_USAGE_SW_WRITE_OFTEN);
        if (!rc)
            rc = w->set_buffer_count(w, min + 2);
        if (!rc)
            rc = w->set_buffers_geometry(w, PREVIEW_W, PREVIEW_H, HAL_PIXEL_FORMAT_RGBA_8888);
    }
    if (!rc)
        c->window = w;
    else
        ALOGE("configure preview window: %d", rc);
    pthread_mutex_unlock(&c->mutex);
    return rc;
}

static int display(Camera *c, const uint8_t *data) {
    preview_stream_ops_t *w = c->window;
    if (!w)
        return 0;
    int stride = 0;
    buffer_handle_t *buffer = NULL;
    int rc = w->dequeue_buffer(w, &buffer, &stride);
    if (rc)
        return rc;
    void *pixels = NULL;
    const gralloc_module_t *g = c->gralloc;
    rc = w->lock_buffer(w, buffer);
    if (!rc)
        rc = g->lock(g, *buffer, GRALLOC_USAGE_SW_WRITE_OFTEN, 0, 0, PREVIEW_W, PREVIEW_H, &pixels);
    if (!rc) {
        if (pixels && stride >= PREVIEW_W)
            draw_preview(data, pixels, stride);
        else
            rc = -EINVAL;
        if (g->unlock(g, *buffer))
            rc = -EIO;
    }
    if (rc) {
        w->cancel_buffer(w, buffer);
        return rc;
    }
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    if (w->set_timestamp)
        w->set_timestamp(w, t.tv_sec * 1000000000LL + t.tv_nsec);
    return w->enqueue_buffer(w, buffer);
}

static int connect_camera(void) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    struct sockaddr_un addr = {.sun_family = AF_UNIX, .sun_path = "/dev/socket/" CAMERA_SOCKET};
    struct timeval timeout = {28, 0};
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) ||
        connect(fd, (struct sockaddr *)&addr, sizeof(addr))) {
        close(fd);
        return -1;
    }
    return fd;
}

static int receive(int fd, int photo, uint8_t *data) {
    char cmd = photo ? PHOTO : PREVIEW;
    if (fd < 0 || send(fd, &cmd, 1, MSG_NOSIGNAL) != 1)
        return -1;
    size_t len = photo ? PHOTO_BYTES : PREVIEW_BYTES;
    while (len) {
        ssize_t n = recv(fd, data, len, 0);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return -1;
        data += n;
        len -= n;
    }
    return 0;
}

static void error(Callbacks b) {
    if (b.notify && (b.mask & CAMERA_MSG_ERROR))
        b.notify(CAMERA_MSG_ERROR, CAMERA_ERROR_UNKNOWN, 0, b.user);
}
static int deliver(Callbacks b, int msg, const void *src, size_t len) {
    if (!(b.mask & msg))
        return 0;
    if (!b.alloc || !b.data || !len)
        return -1;
    camera_memory_t *mem = b.alloc(-1, len, 1, b.user);
    if (!mem)
        return -1;
    if (!mem->data || mem->size < len) {
        mem->release(mem);
        return -1;
    }
    memcpy(mem->data, src, len);
    b.data(msg, mem, 0, NULL, b.user);
    mem->release(mem);
    return 0;
}

static void capture(Callbacks b, uint8_t *data, int quality, int rotation) {
    if ((b.mask & CAMERA_MSG_SHUTTER) && b.notify)
        b.notify(CAMERA_MSG_SHUTTER, 0, 0, b.user);
    if (!(b.mask & CAMERA_MSG_COMPRESSED_IMAGE))
        return;
    size_t cap = PHOTO_W * PHOTO_H * 4;
    uint8_t *encoded = malloc(cap);
    size_t size = encoded ? encode_photo(data, encoded, cap, quality, rotation) : 0;
    if (deliver(b, CAMERA_MSG_COMPRESSED_IMAGE, encoded, size))
        error(b);
    free(encoded);
}

static void disconnect(Camera *c) {
    if (c->fd >= 0)
        close(c->fd);
    c->fd = -1;
}
// Only this thread closes the descriptor. Stop can interrupt recv, without
// ever blocking a CameraService lock on the completion of a binder callback.
// Never wait for an encoder buffer on the preview thread. Ownership passes
// back through release_recording_frame, including synchronous releases.
static void video_frame(Camera *c, Callbacks b, const uint8_t *data, unsigned gen) {
    if (!(b.mask & CAMERA_MSG_VIDEO_FRAME) || !b.timestamp || !b.alloc) return;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    camera_memory_t *m = b.alloc(-1, PREVIEW_BYTES, 1, b.user);
    if (!m) return;
    if (!m->data || m->size < PREVIEW_BYTES) {
        m->release(m);
        return;
    }
    video_i420(m->data, data);
    pthread_mutex_lock(&c->mutex);
    int i = 0;
    while (i < VIDEO_SLOTS && c->video[i]) ++i;
    int send = i < VIDEO_SLOTS && gen == c->generation && c->recording &&
               (c->callbacks.mask & CAMERA_MSG_VIDEO_FRAME);
    if (send) c->video[i] = m;
    pthread_mutex_unlock(&c->mutex);
    if (send) b.timestamp(t.tv_sec * 1000000000LL + t.tv_nsec,
                          CAMERA_MSG_VIDEO_FRAME, m, 0, b.user);
    else m->release(m);
}

static void *run(void *arg) {
    Camera *c = arg;
    uint8_t *data = malloc(PHOTO_BYTES);
    pthread_mutex_lock(&c->mutex);
    while (!c->quit) {
        if (!c->active) {
            disconnect(c);
            pthread_cond_wait(&c->wake, &c->mutex);
            continue;
        }
        if (c->fd < 0)
            c->fd = connect_camera();
        unsigned gen = c->generation;
        int fd = c->fd, photo = c->shot;
        pthread_mutex_unlock(&c->mutex);
        int rc = data ? receive(fd, photo, data) : -1;
        pthread_mutex_lock(&c->mutex);
        if (gen != c->generation) {
            disconnect(c);
            continue;
        }
        Callbacks b = c->callbacks;
        if (rc) {
            ALOGE("rear stream disconnected");
            c->recording = c->active = c->shot = 0;
            disconnect(c);
            pthread_mutex_unlock(&c->mutex);
            error(b);
            pthread_mutex_lock(&c->mutex);
            continue;
        }
        if (!photo) {
            c->frames++;
            if (c->window) {
                int status = display(c, data);
                if (status)
                    ALOGE("preview window: %d", status);
                else
                    c->queued++;
            }
            pthread_mutex_unlock(&c->mutex);
            video_frame(c, b, data, gen);
            deliver(b, CAMERA_MSG_PREVIEW_FRAME, data, PREVIEW_BYTES);
            pthread_mutex_lock(&c->mutex);
        } else if (c->shot) {
            int q = c->quality, r = c->rotation;
            c->recording = c->active = c->shot = 0;
            c->pictures++;
            pthread_mutex_unlock(&c->mutex);
            capture(b, data, q, r);
            pthread_mutex_lock(&c->mutex);
            // Gallery restarts preview after the JPEG callback. Allow it to reuse
            // the sensor without keeping a camera running after stop or release.
            if (!c->active && gen == c->generation) {
                struct timespec deadline;
                clock_gettime(CLOCK_REALTIME, &deadline);
                deadline.tv_sec++;
                pthread_cond_timedwait(&c->wake, &c->mutex, &deadline);
            }
            if (gen != c->generation)
                disconnect(c);
        }
    }
    disconnect(c);
    pthread_mutex_unlock(&c->mutex);
    free(data);
    return NULL;
}

static int start(camera_device_t *d) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    if (!c->quit) {
        c->active = 1;
        pthread_cond_signal(&c->wake);
    }
    int rc = c->quit ? -ENODEV : 0;
    pthread_mutex_unlock(&c->mutex);
    return rc;
}
static void stopLocked(Camera *c) {
    c->recording = c->active = c->shot = 0;
    c->generation++;
    if (c->fd >= 0)
        shutdown(c->fd, SHUT_RDWR);
    pthread_cond_signal(&c->wake);
}
static void stop(camera_device_t *d) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    stopLocked(c);
    pthread_mutex_unlock(&c->mutex);
}
static int active(camera_device_t *d) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    int rc = c->active;
    pthread_mutex_unlock(&c->mutex);
    return rc;
}
static int take(camera_device_t *d) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    int rc = !c->active || c->recording || c->shot ? -EBUSY : 0;
    if (!rc)
        c->shot = 1;
    pthread_mutex_unlock(&c->mutex);
    return rc;
}
static int cancel(camera_device_t *d) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    c->shot = 0;
    pthread_mutex_unlock(&c->mutex);
    return 0;
}
static void callbacks(camera_device_t *d, camera_notify_callback n, camera_data_callback data,
                      camera_data_timestamp_callback ts, camera_request_memory mem, void *user) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    c->callbacks = (Callbacks){n, data, ts, mem, user, c->callbacks.mask};
    pthread_mutex_unlock(&c->mutex);
}
static void enable(camera_device_t *d, int32_t msg) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    c->callbacks.mask |= msg;
    pthread_mutex_unlock(&c->mutex);
}
static void disable(camera_device_t *d, int32_t msg) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    c->callbacks.mask &= ~msg;
    pthread_mutex_unlock(&c->mutex);
}
static int enabled(camera_device_t *d, int32_t msg) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    int rc = (c->callbacks.mask & msg) == msg;
    pthread_mutex_unlock(&c->mutex);
    return rc;
}
static int set_params(camera_device_t *d, const char *params) {
    if (!params || strlen(params) > 16384)
        return -EINVAL;
    char *tmp = strdup(params);
    if (!tmp)
        return -ENOMEM;
    int q = 90, r = 0, valid = 1;
    char *save = NULL;
    for (char *key = strtok_r(tmp, ";", &save); key; key = strtok_r(NULL, ";", &save)) {
        char *v = strchr(key, '=');
        if (!v) {
            valid = 0;
            break;
        }
        *v++ = 0;
        if (!strcmp(key, "jpeg-quality"))
            q = atoi(v);
        else if (!strcmp(key, "rotation"))
            r = atoi(v);
        else if (!strcmp(key, "preview-size"))
            valid &= !strcmp(v, "640x480");
        else if (!strcmp(key, "video-size"))
            valid &= !strcmp(v, "640x480");
        else if (!strcmp(key, "video-frame-format"))
            valid &= !strcmp(v, "yuv420p");
        else if (!strcmp(key, "picture-size"))
            valid &= !strcmp(v, "1920x1440");
        else if (!strcmp(key, "preview-format"))
            valid &= !strcmp(v, "yuv420sp");
        else if (!strcmp(key, "picture-format"))
            valid &= !strcmp(v, "jpeg");
    }
    free(tmp);
    if (!valid || q < 1 || q > 100 || r < 0 || r >= 360 || r % 90)
        return -EINVAL;
    tmp = strdup(params);
    if (!tmp)
        return -ENOMEM;
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    free(c->params);
    c->params = tmp;
    c->quality = q;
    c->rotation = r;
    pthread_mutex_unlock(&c->mutex);
    return 0;
}
static char *get_params(camera_device_t *d) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    char *params = strdup(c->params);
    pthread_mutex_unlock(&c->mutex);
    return params;
}
static void put_params(camera_device_t *d, char *p) {
    free(p);
}
static int dump(camera_device_t *d, int fd) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    char text[160];
    int n = snprintf(text, sizeof(text), "timelm rear: preview=%d frames=%u queued=%u stills=%u\n",
                     c->active, c->frames, c->queued, c->pictures);
    pthread_mutex_unlock(&c->mutex);
    return write(fd, text, n) < 0 ? -errno : 0;
}
static void release(camera_device_t *d) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    c->quit = 1;
    stopLocked(c);
    c->window = NULL;
    pthread_mutex_unlock(&c->mutex);
}
static int finish(hw_device_t *device) {
    camera_device_t *d = (camera_device_t *)device;
    Camera *c = d->priv;
    release(d);
    pthread_join(c->thread, NULL);
    for (int i = 0; i < VIDEO_SLOTS; ++i)
        if (c->video[i]) c->video[i]->release(c->video[i]);
    pthread_cond_destroy(&c->wake);
    pthread_mutex_destroy(&c->mutex);
    free(c->params);
    free(c);
    return 0;
}
static int unsupported(camera_device_t *d) {
    return -ENOSYS;
}
static int metadata(camera_device_t *d, int enable) {
    return enable ? -ENOSYS : 0;
}
static int no_record(camera_device_t *d) {
    return 0;
}
static int start_record(camera_device_t *d) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    int rc = !c->active || c->shot || c->quit ? -EBUSY : 0;
    if (!rc) c->recording = 1;
    pthread_mutex_unlock(&c->mutex);
    return rc;
}
static int recording(camera_device_t *d) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    int enabled = c->recording;
    pthread_mutex_unlock(&c->mutex);
    return enabled;
}
static void stop_record(camera_device_t *d) {
    Camera *c = d->priv;
    pthread_mutex_lock(&c->mutex);
    c->recording = 0;
    pthread_mutex_unlock(&c->mutex);
}
static void put_frame(camera_device_t *d, const void *frame) {
    Camera *c = d->priv;
    camera_memory_t *m = NULL;
    pthread_mutex_lock(&c->mutex);
    for (int i = 0; i < VIDEO_SLOTS; ++i) {
        if (c->video[i] && c->video[i]->data == frame) {
            m = c->video[i];
            c->video[i] = NULL;
            break;
        }
    }
    pthread_mutex_unlock(&c->mutex);
    if (m) m->release(m);
}
static int command(camera_device_t *d, int32_t cmd, int32_t a, int32_t b) {
    return -ENOSYS;
}
static camera_device_ops_t ops = {.set_preview_window = window,
                                  .set_callbacks = callbacks,
                                  .enable_msg_type = enable,
                                  .disable_msg_type = disable,
                                  .msg_type_enabled = enabled,
                                  .start_preview = start,
                                  .stop_preview = stop,
                                  .preview_enabled = active,
                                  .store_meta_data_in_buffers = metadata,
                                  .start_recording = start_record,
                                  .stop_recording = stop_record,
                                  .recording_enabled = recording,
                                  .release_recording_frame = put_frame,
                                  .auto_focus = unsupported,
                                  .cancel_auto_focus = no_record,
                                  .take_picture = take,
                                  .cancel_picture = cancel,
                                  .set_parameters = set_params,
                                  .get_parameters = get_params,
                                  .put_parameters = put_params,
                                  .send_command = command,
                                  .release = release,
                                  .dump = dump};
static int open_device(const hw_module_t *module, const char *name, hw_device_t **out) {
    if (!name || strcmp(name, "0") || !out)
        return -EINVAL;
    const hw_module_t *gralloc = NULL;
    if (hw_get_module(GRALLOC_HARDWARE_MODULE_ID, &gralloc))
        return -ENODEV;
    Camera *c = calloc(1, sizeof(*c));
    if (!c)
        return -ENOMEM;
    c->params = strdup(defaults);
    if (!c->params) {
        free(c);
        return -ENOMEM;
    }
    c->gralloc = (const gralloc_module_t *)gralloc;
    c->quality = 90;
    c->fd = -1;
    c->device.common = (hw_device_t){.tag = HARDWARE_DEVICE_TAG,
                                     .version = CAMERA_DEVICE_API_VERSION_1_0,
                                     .module = (hw_module_t *)module,
                                     .close = finish};
    c->device.priv = c;
    c->device.ops = &ops;
    pthread_mutex_init(&c->mutex, NULL);
    pthread_cond_init(&c->wake, NULL);
    int rc = pthread_create(&c->thread, NULL, run, c);
    if (rc) {
        pthread_cond_destroy(&c->wake);
        pthread_mutex_destroy(&c->mutex);
        free(c->params);
        free(c);
        return -rc;
    }
    *out = &c->device.common;
    return 0;
}
static int count(void) {
    return 1;
}
static int info(int id, struct camera_info *i) {
    if (id || !i)
        return -EINVAL;
    *i = (struct camera_info){.facing = CAMERA_FACING_BACK,
                              .orientation = 90,
                              .device_version = CAMERA_DEVICE_API_VERSION_1_0};
    return 0;
}
static struct hw_module_methods_t methods = {.open = open_device};
camera_module_t HAL_MODULE_INFO_SYM = {
    .common = {.tag = HARDWARE_MODULE_TAG,
               .module_api_version = CAMERA_MODULE_API_VERSION_1_0,
               .hal_api_version = HARDWARE_HAL_API_VERSION,
               .id = CAMERA_HARDWARE_MODULE_ID,
               .name = "timelm rear camera",
               .author = "timelm",
               .methods = &methods},
    .get_number_of_cameras = count,
    .get_camera_info = info};
