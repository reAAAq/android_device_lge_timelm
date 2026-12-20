// SPDX-License-Identifier: Apache-2.0
/* MultiMedia1 -> primary MI2S. Keep amplifier gains and calibration untouched. */
#include <sys/ioctl.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sound/asound.h>

#include "primary.h"
#include "afe.h"

static int route_set(int ctl, unsigned int id, int enable)
{
    struct snd_ctl_elem_value value = {};
    value.id.numid = id;
    value.value.integer.value[0] = enable;
    if (ioctl(ctl, SNDRV_CTL_IOCTL_ELEM_WRITE, &value) < 0)
        return -errno;
    memset(&value, 0, sizeof(value));
    value.id.numid = id;
    if (ioctl(ctl, SNDRV_CTL_IOCTL_ELEM_READ, &value) < 0)
        return -errno;
    return value.value.integer.value[0] == enable &&
           value.value.integer.value[1] == 0 ? 0 : -EIO;
}

static int claim_route(struct timelm_output *out)
{
    static const char name[] = "PRI_MI2S_RX Audio Mixer MultiMedia1";
    struct snd_ctl_card_info card = {};
    struct snd_ctl_elem_info info = {};
    struct snd_ctl_elem_value value = {};
    int ctl = out->control;
    if (ioctl(ctl, SNDRV_CTL_IOCTL_CARD_INFO, &card) < 0)
        return -errno;
    if (strncmp((char *)card.id, "konamtpsndcard", sizeof(card.id)))
        return -ENODEV;
    info.id.iface = SNDRV_CTL_ELEM_IFACE_MIXER;
    memcpy(info.id.name, name, sizeof(name));
    if (ioctl(ctl, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0)
        return -errno;
    if (!info.id.numid || info.type != SNDRV_CTL_ELEM_TYPE_BOOLEAN || info.count != 2)
        return -ENODEV;
    /* Closing the control descriptor releases the ALSA element lock. */
    if (ioctl(ctl, SNDRV_CTL_IOCTL_ELEM_LOCK, &info.id) < 0)
        return -errno;
    value.id = info.id;
    if (ioctl(ctl, SNDRV_CTL_IOCTL_ELEM_READ, &value) < 0)
        return -errno;
    if (value.value.integer.value[0] || value.value.integer.value[1])
        return -EBUSY;
    out->route = info.id.numid;
    return route_set(ctl, out->route, 1);
}

static void exact(struct snd_pcm_hw_params *hw, int param, unsigned int value)
{
    struct snd_interval *i = &hw->intervals[param - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];
    i->min = i->max = value;
    i->integer = 1;
}

int timelm_pcm_configure(int pcm, unsigned int channels)
{
    struct snd_pcm_hw_params hw = {};
    struct snd_pcm_sw_params sw = {};
    const unsigned int size = TIMELM_PERIOD * TIMELM_PERIODS;
    unsigned int i;
    for (i = 0; i < sizeof(hw.intervals) / sizeof(hw.intervals[0]); ++i)
        hw.intervals[i].max = UINT_MAX;
    hw.masks[SNDRV_PCM_HW_PARAM_ACCESS].bits[0] = 1U << SNDRV_PCM_ACCESS_RW_INTERLEAVED;
    hw.masks[SNDRV_PCM_HW_PARAM_FORMAT].bits[0] = 1U << SNDRV_PCM_FORMAT_S16_LE;
    hw.masks[SNDRV_PCM_HW_PARAM_SUBFORMAT].bits[0] = 1U << SNDRV_PCM_SUBFORMAT_STD;
    exact(&hw, SNDRV_PCM_HW_PARAM_CHANNELS, channels);
    exact(&hw, SNDRV_PCM_HW_PARAM_RATE, TIMELM_RATE);
    exact(&hw, SNDRV_PCM_HW_PARAM_PERIOD_SIZE, TIMELM_PERIOD);
    exact(&hw, SNDRV_PCM_HW_PARAM_PERIODS, TIMELM_PERIODS);
    hw.rmask = UINT_MAX;
    if (ioctl(pcm, SNDRV_PCM_IOCTL_HW_PARAMS, &hw) < 0)
        return -errno;
    sw.period_step = 1;
    sw.avail_min = TIMELM_PERIOD;
    sw.xfer_align = 1;
    sw.start_threshold = channels == 1 ? 1 : size;
    sw.stop_threshold = size;
    sw.boundary = size;
    while (sw.boundary <= (LONG_MAX - size) / 2)
        sw.boundary *= 2;
    if (ioctl(pcm, SNDRV_PCM_IOCTL_SW_PARAMS, &sw) < 0 ||
        ioctl(pcm, SNDRV_PCM_IOCTL_PREPARE, 0) < 0)
        return -errno;
    return 0;
}

int timelm_close(struct timelm_output *out, int drain)
{
    int error = 0;
    if (out->pcm >= 0) {
        if (drain && ioctl(out->pcm, SNDRV_PCM_IOCTL_DRAIN, 0) < 0)
            error = -errno;
        close(out->pcm);
        out->pcm = -1;
    }
    if (out->afe >= 0) {
        close(out->afe);
        out->afe = -1;
    }
    if (out->control >= 0) {
        if (out->route) {
            int rc = route_set(out->control, out->route, 0);
            if (rc < 0)
                error = rc;
            out->route = 0;
        }
        close(out->control);
        out->control = -1;
    }
    return error;
}

int timelm_open(struct timelm_output *out)
{
    int rc;
    out->pcm = out->afe = -1;
    out->route = 0;
    out->control = open("/dev/snd/controlC0", O_RDWR);
    if (out->control < 0)
        return -errno;
    rc = claim_route(out);
    if (!rc) {
        out->afe = timelm_afe_open();
        if (out->afe < 0) rc = out->afe;
    }
    if (rc == 0) {
        out->pcm = open("/dev/snd/pcmC0D0p", O_WRONLY | O_NONBLOCK);
        if (out->pcm < 0 || fcntl(out->pcm, F_SETFL, 0) < 0)
            rc = -errno;
        else
            rc = timelm_pcm_configure(out->pcm, 2);
    }
    if (rc < 0)
        timelm_close(out, 0);
    return rc;
}

ssize_t timelm_write(struct timelm_output *out, const void *data, size_t bytes)
{
    size_t done = 0;
    int retried = 0;
    if (bytes % TIMELM_FRAME || bytes > INT_MAX)
        return -EINVAL;
    while (done < bytes) {
        ssize_t n = write(out->pcm, (const char *)data + done, bytes - done);
        if (n < 0 && errno == EINTR)
            continue;
        /* The first DSP start can outlast the ring. Keep the AFE and
         * mixer paths alive and refill only the unconsumed portion. */
        if (n < 0 && errno == EPIPE && !retried) {
            if (ioctl(out->pcm, SNDRV_PCM_IOCTL_PREPARE, 0) < 0)
                return -errno;
            retried = 1;
            ++out->underruns;
            continue;
        }
        if (n <= 0)
            return n < 0 ? -errno : -EIO;
        done += n;
    }
    return done;
}
