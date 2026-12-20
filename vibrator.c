// SPDX-License-Identifier: Apache-2.0
// Android libhardware_legacy vibrator hook for the 8 kHz DW7800 streaming driver.
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define TSP_REGISTER _IO(0x52, 2)
#define TSP_ENABLE   _IO(0x52, 3)
#define TSP_DISABLE  _IO(0x52, 4)
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int running;
static int64_t until;

static int64_t now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

static void *stream(void *arg)
{
    int fd = (int)(intptr_t)arg;
    /* A balanced cycle at ~174 Hz, below the driver's 50 sample limit. */
    static const int8_t wave[] = {
        0, 8, 46,
        0, 7, 14, 21, 27, 33, 38, 42, 46, 49, 51, 52,
        52, 51, 49, 46, 42, 38, 33, 27, 21, 14, 7,
        0,-7,-14,-21,-27,-33,-38,-42,-46,-49,-51,-52,
        -52,-51,-49,-46,-42,-38,-33,-27,-21,-14,-7
    };
    int64_t next = now_us();
    pthread_mutex_lock(&lock);
    while (until > now_us()) {
        pthread_mutex_unlock(&lock);
        ssize_t n = write(fd, wave, sizeof(wave));
        next += 5750;
        int64_t delay = next - now_us();
        if (delay > 0) usleep((unsigned int)delay);
        else next = now_us();
        pthread_mutex_lock(&lock);
        if (n != sizeof(wave)) break;
    }
    ioctl(fd, TSP_DISABLE, 0);
    close(fd);
    running = 0;
    pthread_mutex_unlock(&lock);
    return NULL;
}

int sendit(int ms)
{
    int ret = 0;
    pthread_mutex_lock(&lock);
    if (ms > 15000) ms = 15000;
    until = ms <= 0 ? 0 : now_us() + (int64_t)ms * 1000;
    if (ms > 0 && !running) {
        pthread_t thread;
        int fd = open("/dev/tspdrv", O_WRONLY);
        if (fd < 0) ret = errno;
        else if (ioctl(fd, TSP_REGISTER, 0) < 0 || ioctl(fd, TSP_ENABLE, 0) < 0) {
            ret = errno;
            close(fd);
        } else {
            ret = pthread_create(&thread, NULL, stream, (void *)(intptr_t)fd);
            if (ret) {
                ioctl(fd, TSP_DISABLE, 0);
                close(fd);
            } else {
                running = 1;
                pthread_detach(thread);
            }
        }
    }
    pthread_mutex_unlock(&lock);
    return ret;
}

int vibrator_exists(void)
{
    return access("/dev/tspdrv", W_OK) == 0;
}
