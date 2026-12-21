// SPDX-License-Identifier: Apache-2.0
#include <hardware/sensors.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "ssc.h"

/* Conservative sampling limits during bring-up. Power and resolution are
 * nominal estimates until the SSC attribute query is implemented. */
#define SENSOR(label, index, kind, maximum, resolution, delay) \
    { label, "LG", 1, index + 1, SENSOR_TYPE_##kind, maximum, resolution, 0.5f, delay, 0, 0, {0} }
static const struct sensor_t list[N_SENSORS] = {
    SENSOR("Timelm accelerometer", ACCEL, ACCELEROMETER, 156.91f, 0.005f, 20000),
    SENSOR("Timelm gyroscope", GYRO, GYROSCOPE, 34.91f, 0.0011f, 20000),
    SENSOR("Timelm magnetometer", MAG, MAGNETIC_FIELD, 4900.f, 0.15f, 50000),
    SENSOR("Timelm gravity", GRAVITY, GRAVITY, 19.62f, 0.005f, 20000),
    SENSOR("Timelm ambient light", LIGHT, LIGHT, 65535.f, 1.f, 0),
    SENSOR("Timelm proximity", PROXIMITY, PROXIMITY, 5.f, 5.f, 0)
};

struct device {
    sensors_poll_device_1_t dev;
    struct ssc bus;
    int wake[2], enabled[N_SENSORS], period[N_SENSORS];
    pthread_mutex_t lock;
    sensors_event_t *out;
    int used, capacity;
};

static int get_list(struct sensors_module_t *module, const struct sensor_t **out)
{
    *out = list;
    return access("/run/e7-vm", F_OK) == 0 ? 0 : N_SENSORS;
}

static int update(struct device *d, int handle, int enabled, int64_t delay)
{
    if (handle < 1 || handle > N_SENSORS) return -EINVAL;
    int i = handle - 1;
    pthread_mutex_lock(&d->lock);
    if (enabled >= 0) d->enabled[i] = !!enabled;
    if (delay >= 0 && list[i].minDelay) {
        int us = delay > 1000000000LL ? 1000000 : delay / 1000;
        d->period[i] = us < list[i].minDelay ? list[i].minDelay : us;
    }
    pthread_mutex_unlock(&d->lock);
    /* A full pipe already has a pending update. Only poll() owns the socket. */
    int n;
    do { n = write(d->wake[1], "u", 1); } while (n < 0 && errno == EINTR);
    return n == 1 || errno == EAGAIN ? 0 : -errno;
}

static int activate(struct sensors_poll_device_t *dev, int h, int on)
{
    return update((struct device *)dev, h, on != 0, -1);
}

static int set_delay(struct sensors_poll_device_t *dev, int h, int64_t ns)
{
    if (ns < 0) return -EINVAL;
    return update((struct device *)dev, h, -1, ns);
}

/* The SSC stream has no exported FIFO. Only immediate delivery is valid.
 * A dry run must never modify subscriptions or wake the poll thread. */
static int batch(sensors_poll_device_1_t *dev, int handle, int flags,
                 int64_t period, int64_t latency)
{
    if (handle < 1 || handle > N_SENSORS || period < 0 || latency ||
        (flags & ~SENSORS_BATCH_DRY_RUN)) return -EINVAL;
    if (flags & SENSORS_BATCH_DRY_RUN) return 0;
    return update((struct device *)dev, handle, -1, period);
}

static int flush(sensors_poll_device_1_t *dev, int handle)
{
    struct device *d = (struct device *)dev;
    if (handle < 1 || handle > N_SENSORS) return -EINVAL;
    pthread_mutex_lock(&d->lock);
    int enabled = d->enabled[handle - 1];
    pthread_mutex_unlock(&d->lock);
    if (!enabled) return -EINVAL;
    unsigned char marker = handle;
    ssize_t n;
    do { n = write(d->wake[1], &marker, 1); } while (n < 0 && errno == EINTR);
    return n == 1 ? 0 : -errno;
}

static void report(void *ctx, int i, const float *xyz)
{
    struct device *d = ctx;
    struct timespec now;
    if (d->used >= d->capacity) return;
    clock_gettime(CLOCK_BOOTTIME, &now);
    sensors_event_t *event = d->out + d->used++;
    memset(event, 0, sizeof(*event));
    event->version = sizeof(*event);
    event->sensor = list[i].handle;
    event->type = list[i].type;
    event->timestamp = (int64_t)now.tv_sec * 1000000000LL + now.tv_nsec;
    memcpy(event->data, xyz, 3 * sizeof(float));
    if (i < LIGHT) event->acceleration.status = SENSOR_STATUS_ACCURACY_MEDIUM;
}

static int read_events(struct sensors_poll_device_t *dev, sensors_event_t *out, int count)
{
    struct device *d = (struct device *)dev;
    if (count <= 0) return -EINVAL;
    d->out = out;
    d->capacity = count;
    d->used = 0;
    while (!d->used) {
        int periods[N_SENSORS], active = 0;
        pthread_mutex_lock(&d->lock);
        for (int i = 0; i < N_SENSORS; ++i) {
            periods[i] = d->enabled[i] ? d->period[i] : 0;
            active += d->enabled[i];
        }
        pthread_mutex_unlock(&d->lock);
        int retry = -1;
        if (!active) {
            ssc_close(&d->bus);
        } else if (d->bus.fd < 0 && ssc_open(&d->bus)) {
            retry = 1000;
        } else {
            for (int i = 0; i < N_SENSORS; ++i) {
                if (ssc_set(&d->bus, i, periods[i]) != 0) {
                    ssc_close(&d->bus);
                    retry = 1000;
                    break;
                }
                if (periods[i] && !d->bus.sensors[i].present) retry = 1500;
            }
        }
        struct pollfd fds[2] = {{d->wake[0], POLLIN, 0}, {d->bus.fd, POLLIN, 0}};
        int ready = poll(fds, 2, retry);
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0) return -errno;
        if (fds[0].revents & POLLIN) {
            // Each accepted flush consumes one byte and at most one event.
            unsigned char buf[64];
            int n = read(d->wake[0], buf, count < 64 ? count : 64);
            for (int j = 0; j < n; ++j) {
                if (buf[j] == 'u') continue;
                sensors_event_t *e = d->out + d->used++;
                memset(e, 0, sizeof(*e));
                e->version = META_DATA_VERSION;
                e->type = SENSOR_TYPE_META_DATA;
                e->meta_data.what = META_DATA_FLUSH_COMPLETE;
                e->meta_data.sensor = buf[j];
            }
            continue;
        }
        if (!ready || !(fds[1].revents & POLLIN) || ssc_read(&d->bus, report, d))
            ssc_close(&d->bus);
    }
    return d->used;
}

static int close_device(struct hw_device_t *dev)
{
    struct device *d = (struct device *)dev;
    ssc_close(&d->bus);
    close(d->wake[0]);
    close(d->wake[1]);
    pthread_mutex_destroy(&d->lock);
    free(d);
    return 0;
}

static int open_device(const struct hw_module_t *module, const char *name,
                       struct hw_device_t **out)
{
    if (strcmp(name, SENSORS_HARDWARE_POLL)) return -EINVAL;
    struct device *d = calloc(1, sizeof(*d));
    if (!d) return -ENOMEM;
    if (pipe(d->wake)) { free(d); return -errno; }
    fcntl(d->wake[1], F_SETFL, O_NONBLOCK);
    pthread_mutex_init(&d->lock, NULL);
    d->bus.fd = -1;
    for (int i = 0; i < N_SENSORS; ++i) d->period[i] = 100000;
    d->dev.common.version = SENSORS_DEVICE_API_VERSION_1_1;
    d->dev.common.tag = HARDWARE_DEVICE_TAG;
    d->dev.common.module = (struct hw_module_t *)module;
    d->dev.common.close = close_device;
    d->dev.activate = activate;
    d->dev.setDelay = set_delay;
    d->dev.poll = read_events;
    d->dev.batch = batch;
    d->dev.flush = flush;
    *out = &d->dev.common;
    return 0;
}

static struct hw_module_methods_t methods = { .open = open_device };
struct sensors_module_t HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG, .version_major = 1,
        .id = SENSORS_HARDWARE_MODULE_ID, .name = "Timelm SSC sensors",
        .author = "Timelm bring-up", .methods = &methods
    },
    .get_sensors_list = get_list
};
