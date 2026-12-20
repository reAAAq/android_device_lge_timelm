// SPDX-License-Identifier: Apache-2.0
/* WCD938x handset AMIC1 to MultiMedia1. Own and restore every control. */
#include <sys/ioctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <poll.h>
#include <sound/asound.h>
#include "primary.h"
#include "capture.h"

struct setting {
    const char *name, *label;
    int kind, wanted, count;
};
static const struct setting route[] = {
    { "TX DEC0 MUX", "SWR_MIC", SNDRV_CTL_ELEM_TYPE_ENUMERATED, 1, 1 },
    { "TX SMIC MUX0", "ADC0", SNDRV_CTL_ELEM_TYPE_ENUMERATED, 1, 1 },
    { "TX_CDC_DMA_TX_3 Channels", "One", SNDRV_CTL_ELEM_TYPE_ENUMERATED, 0, 1 },
    { "TX_AIF1_CAP Mixer DEC0", NULL, SNDRV_CTL_ELEM_TYPE_BOOLEAN, 1, 1 },
    { "ADC1_MIXER Switch", NULL, SNDRV_CTL_ELEM_TYPE_BOOLEAN, 1, 1 },
    { "ADC1 Volume", NULL, SNDRV_CTL_ELEM_TYPE_INTEGER, 6, 1 },
    { "TX_DEC0 Volume", NULL, SNDRV_CTL_ELEM_TYPE_INTEGER, 84, 1 },
    { "MultiMedia1 Mixer TX_CDC_DMA_TX_3", NULL, SNDRV_CTL_ELEM_TYPE_BOOLEAN, 1, 2 },
};
#define N (sizeof(route)/sizeof(route[0]))
struct timelm_input {
    int ctl, pcm;
    unsigned saved;
    struct snd_ctl_elem_value original[N];
};
static int enable(struct timelm_input *in, unsigned i)
{
    const struct setting *s = route+i;
    struct snd_ctl_elem_info info = {};
    struct snd_ctl_elem_value v = {};
    info.id.iface = SNDRV_CTL_ELEM_IFACE_MIXER;
    strlcpy((char *)info.id.name, s->name, sizeof(info.id.name));
    if (ioctl(in->ctl, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0) return -errno;
    if (!info.id.numid || info.type != s->kind || info.count != s->count) return -EINVAL;
    if (s->label) {
        info.value.enumerated.item = s->wanted;
        if (ioctl(in->ctl, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0 ||
            strcmp((const char *)info.value.enumerated.name, s->label)) return -EINVAL;
    }
    if (ioctl(in->ctl, SNDRV_CTL_IOCTL_ELEM_LOCK, &info.id) < 0) return -errno;
    v.id = info.id;
    if (ioctl(in->ctl, SNDRV_CTL_IOCTL_ELEM_READ, &v) < 0) return -errno;
    if (s->kind == SNDRV_CTL_ELEM_TYPE_BOOLEAN &&
            (v.value.integer.value[0] || (s->count == 2 && v.value.integer.value[1])))
        return -EBUSY;
    /* Do not issue an inactive DEC gain write for an existing value. */
    if (s->label ? v.value.enumerated.item[0] == s->wanted :
                   v.value.integer.value[0] == s->wanted) return 0;
    in->original[in->saved++] = v;
    if (s->label) v.value.enumerated.item[0] = s->wanted;
    else v.value.integer.value[0] = s->wanted;
    if (ioctl(in->ctl, SNDRV_CTL_IOCTL_ELEM_WRITE, &v) < 0) return -errno;
    return 0;
}
int timelm_capture_close(struct timelm_input *in)
{
    int rc = 0;
    if (!in) return 0;
    if (in->pcm >= 0) close(in->pcm);
    while (in->saved) {
        if (ioctl(in->ctl, SNDRV_CTL_IOCTL_ELEM_WRITE, &in->original[--in->saved]) < 0)
            rc = -errno;
    }
    if (in->ctl >= 0) close(in->ctl);
    free(in);
    return rc;
}
struct timelm_input *timelm_capture_open(void)
{
    int rc = 0;
    unsigned i;
    struct snd_ctl_card_info card = {};
    struct timelm_input *in = calloc(1, sizeof(*in));
    if (!in) return NULL;
    in->pcm = -1;
    in->ctl = open("/dev/snd/controlC0", O_RDWR);
    if (in->ctl < 0 || ioctl(in->ctl, SNDRV_CTL_IOCTL_CARD_INFO, &card) < 0) rc = -errno;
    else if (strncmp((char *)card.id, "konamtpsndcard", sizeof(card.id))) rc = -ENODEV;
    for (i = 0; !rc && i < N; i++) {
        rc = enable(in, i);
        if (rc) fprintf(stderr, "capture route %u error %d\n", i, rc);
    }
    if (!rc) {
        in->pcm = open("/dev/snd/pcmC0D0c", O_RDONLY | O_NONBLOCK);
        if (in->pcm < 0) rc = -errno;
        else rc = timelm_pcm_configure(in->pcm, 1);
    }
    if (!rc && ioctl(in->pcm, SNDRV_PCM_IOCTL_START) < 0) rc = -errno;
    if (!rc) return in;
    timelm_capture_close(in);
    errno = -rc;
    return NULL;
}
ssize_t timelm_capture_read(struct timelm_input *in, void *buffer, size_t length)
{
    size_t done = 0;
    if (!in || !buffer || (length & 1)) return -EINVAL;
    while (done < length) {
        struct pollfd p = { in->pcm, POLLIN, 0 };
        int r = poll(&p, 1, 800);
        if (!r) return -ETIMEDOUT;
        if (r < 0) { if (errno == EINTR) continue; return -errno; }
        ssize_t n = read(in->pcm, (char *)buffer + done, length - done);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (n <= 0) return n ? -errno : -EIO;
        done += n;
    }
    return done;
}
