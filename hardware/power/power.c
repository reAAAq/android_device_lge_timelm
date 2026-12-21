// SPDX-License-Identifier: Apache-2.0
#include <hardware/power.h>
#include <android/log.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>

// A short PM QoS vote keeps the 43 us idle state available during input.
// Closing the descriptor releases the vote without changing governor limits.
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int interactive = 1, ready;
static int64_t deadline;

static int64_t now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000LL + t.tv_nsec / 1000;
}

static void *votes(void *unused)
{
    (void)unused;
    int fd = -1, warned = 0;
    pthread_mutex_lock(&lock);
    for (;;) {
        if (!interactive || now_us() >= deadline) {
            if (fd >= 0) close(fd);
            fd = -1;
            deadline = 0;
            pthread_cond_wait(&changed, &lock);
            continue;
        }
        if (fd < 0) {
            int32_t latency = 200;
            fd = open("/dev/cpu_dma_latency", O_WRONLY | O_CLOEXEC);
            if (fd < 0 || write(fd, &latency, sizeof(latency)) != sizeof(latency)) {
                if (!warned) __android_log_print(ANDROID_LOG_WARN, "TimelmPower", "PM QoS unavailable");
                warned = 1;
                deadline = 0;
                continue;
            }
        }
        struct timespec end = { deadline / 1000000, (deadline % 1000000) * 1000 };
        pthread_cond_timedwait_monotonic_np(&changed, &lock, &end);
    }
    return NULL;
}

static void init(struct power_module *module)
{
    (void)module;
    pthread_t worker;
    pthread_mutex_lock(&lock);
    if (!ready && !pthread_create(&worker, NULL, votes, NULL)) {
        pthread_detach(worker);
        ready = 1;
    }
    pthread_mutex_unlock(&lock);
}

static void set_interactive(struct power_module *module, int on)
{
    (void)module;
    pthread_mutex_lock(&lock);
    interactive = !!on;
    if (!interactive) deadline = 0;
    pthread_cond_signal(&changed);
    pthread_mutex_unlock(&lock);
}

static void hint(struct power_module *module, power_hint_t type, void *data)
{
    (void)module;
    if (type != POWER_HINT_INTERACTION && type != POWER_HINT_CPU_BOOST) return;
    int duration = type == POWER_HINT_INTERACTION ? 100000 : (intptr_t)data;
    if (duration <= 0) return;
    if (duration > 250000) duration = 250000;
    pthread_mutex_lock(&lock);
    int64_t until = now_us() + duration;
    if (interactive && ready && until > deadline) {
        deadline = until;
        pthread_cond_signal(&changed);
    }
    pthread_mutex_unlock(&lock);
}

struct power_module HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = POWER_MODULE_API_VERSION_0_2,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = POWER_HARDWARE_MODULE_ID,
        .name = "Timelm interaction latency",
        .author = "Timelm",
    },
    .init = init, .setInteractive = set_interactive, .powerHint = hint,
};
