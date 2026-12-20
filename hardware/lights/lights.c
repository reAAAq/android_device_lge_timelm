// SPDX-License-Identifier: Apache-2.0
#include <errno.h>
#include <fcntl.h>
#include <hardware/lights.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PANEL "/sys/class/backlight/panel0-backlight/"
struct panel_light {
    struct light_device_t device;
    unsigned int max;
};

static int backlight(struct light_device_t *dev, const struct light_state_t *state)
{
    char value[16];
    const unsigned int c = state->color;
    unsigned int level = (77 * ((c >> 16) & 255) + 150 * ((c >> 8) & 255)
                          + 29 * (c & 255)) >> 8;
    unsigned int max = ((struct panel_light *)dev)->max;
    int len = snprintf(value, sizeof(value), "%u\n", (level * max + 127) / 255);
    int fd = open(PANEL "brightness", O_WRONLY);
    if (fd < 0) return -errno;
    ssize_t bytes;
    do { bytes = write(fd, value, len); } while (bytes < 0 && errno == EINTR);
    int result = bytes < 0 ? -errno : (bytes == len ? 0 : -EIO);
    close(fd);
    return result;
}

static int release_light(struct hw_device_t *dev)
{
    free(dev);
    return 0;
}

static int open_light(const struct hw_module_t *module, const char *name,
                      struct hw_device_t **out)
{
    if (strcmp(name, LIGHT_ID_BACKLIGHT)) return -EINVAL;
    FILE *f = fopen(PANEL "max_brightness", "r");
    if (!f) return -errno;
    unsigned int max = 0;
    int ok = fscanf(f, "%u", &max);
    fclose(f);
    if (ok != 1 || !max || max > 65535) return -ERANGE;
    struct panel_light *p = calloc(1, sizeof(*p));
    if (!p) return -ENOMEM;
    p->max = max;
    p->device.common.tag = HARDWARE_DEVICE_TAG;
    p->device.common.module = (struct hw_module_t *)module;
    p->device.common.close = release_light;
    p->device.set_light = backlight;
    *out = &p->device.common;
    return 0;
}
static struct hw_module_methods_t methods = { .open = open_light };
struct hw_module_t HAL_MODULE_INFO_SYM = {
    .tag = HARDWARE_MODULE_TAG,
    .version_major = 1,
    .version_minor = 0,
    .id = LIGHTS_HARDWARE_MODULE_ID,
    .name = "Timelm panel backlight",
    .author = "Timelm maintainers",
    .methods = &methods,
};
