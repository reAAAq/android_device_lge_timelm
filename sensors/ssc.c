// SPDX-License-Identifier: Apache-2.0
/* SSC client for little-endian Gingerbread. Only the default sensor for
 * each data type is requested. No location services or persistence. */
#include "ssc.h"
#include <sys/socket.h>
#include <unistd.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>

enum { QRTR = 42, NEW_SERVER = 4, NEW_LOOKUP = 10, SSC_SERVICE = 400 };
struct addr { uint16_t family, pad; uint32_t node, port; };
static const char *const names[] = {
    "accel", "gyro", "mag", "gravity", "ambient_light", "proximity"
};
static const uint8_t lookup[18] = {
    9,171,171,171,171,171,171,171,171,17,171,171,171,171,171,171,171,171
};
static uint16_t u16(const uint8_t *p) { return p[0] | p[1] << 8; }
static void put16(uint8_t *p, uint16_t x) { p[0] = x; p[1] = x >> 8; }

static int transmit(struct ssc *s, uint32_t node, uint32_t port,
                    const void *data, unsigned len)
{
    struct addr dest = { QRTR, 0, node, port };
    return sendto(s->fd, data, len, 0, (struct sockaddr *)&dest, sizeof(dest))
           == (ssize_t)len ? 0 : -1;
}

int ssc_open(struct ssc *s)
{
    struct addr local;
    socklen_t len = sizeof(local);
    uint32_t req[5] = { NEW_LOOKUP, SSC_SERVICE, 0, 0, 0 };
    memset(s, 0, sizeof(*s));
    s->fd = socket(QRTR, SOCK_DGRAM, 0);
    if (s->fd < 0) return -1;
    if (getsockname(s->fd, (struct sockaddr *)&local, &len) || len != sizeof(local) ||
        transmit(s, local.node, 0xfffffffeU, req, sizeof(req))) {
        ssc_close(s);
        return -1;
    }
    return 0;
}

/* QMI SSC client request with a single short protobuf payload. */
static int request(struct ssc *s, const uint8_t *uid, uint32_t msg,
                   const uint8_t *data, unsigned len)
{
    uint8_t b[128] = {0};
    unsigned pos = 12;
    if (!s->port || len > 64) return -1;
    b[pos++] = 10; b[pos++] = 18;
    memcpy(b + pos, uid, 18); pos += 18;
    b[pos++] = 21; memcpy(b + pos, &msg, 4); pos += 4;
    /* APSS suspend config. Continuous samples and light changes should
     * queue on SLPI while the host sleeps. Keep proximity wake-capable. */
    memcpy(b + pos, "\032\004\010\001\020", 5); pos += 5;
    b[pos++] = (msg == 513 || (msg == 514 && uid == s->sensors[LIGHT].uid)) ? 1 : 0;
    b[pos++] = 34; b[pos++] = len ? len + 2 : 0;
    if (len) {
        b[pos++] = 18; b[pos++] = len;
        memcpy(b + pos, data, len); pos += len;
    }
    b[7] = 1; put16(b + 8, pos - 10); put16(b + 10, pos - 12);
    memcpy(b + pos, "\020\001\000\001", 4); pos += 4;
    if (++s->tx == 0) ++s->tx;
    put16(b + 1, s->tx); put16(b + 3, 32); put16(b + 5, pos - 7);
    return transmit(s, s->node, s->port, b, pos);
}

static int discover(struct ssc *s)
{
    for (int i = 0; i < N_SENSORS; ++i) {
        unsigned len = strlen(names[i]);
        uint8_t b[32] = {10, len};
        memcpy(b + 2, names[i], len);
        memcpy(b + 2 + len, "\020\000\030\001", 4);
        if (request(s, lookup, 512, b, len + 6)) return -1;
    }
    return 0;
}

int ssc_set(struct ssc *s, int i, int us)
{
    if (i < 0 || i >= N_SENSORS) return -1;
    if (!s->sensors[i].present || s->sensors[i].period == us) return 0;
    const uint8_t *uid = s->sensors[i].uid;
    int rc;
    if (!us) rc = request(s, uid, 10, NULL, 0);
    else if (i >= LIGHT) rc = request(s, uid, 514, NULL, 0);
    else {
        float rate = 1000000.f / us;
        uint8_t payload[5] = {13};
        memcpy(payload + 1, &rate, 4);
        rc = request(s, uid, 513, payload, 5);
    }
    if (!rc) s->sensors[i].period = us;
    return rc;
}

void ssc_close(struct ssc *s)
{
    if (s->fd < 0) return;
    for (int i = 0; i < N_SENSORS; ++i) ssc_set(s, i, 0);
    close(s->fd);
    s->fd = -1;
}

struct span { const uint8_t *p; unsigned n; };

static int varint(struct span *b, uint32_t *out)
{
    *out = 0;
    for (unsigned shift = 0; shift < 32 && b->n; shift += 7) {
        uint8_t v = *b->p++; --b->n;
        if (shift == 28 && (v & 0xf0)) return -1;
        *out |= (uint32_t)(v & 127) << shift;
        if (!(v & 128)) return 0;
    }
    return -1;
}

static unsigned next(struct span *b, struct span *v)
{
    uint32_t tag, n;
    if (varint(b, &tag) || tag < 8) return 0;
    switch (tag & 7) {
    case 0: {
        struct span orig = *b;
        if (varint(b, &n)) return 0;
        v->p = orig.p; v->n = orig.n - b->n;
        return tag >> 3;
    }
    case 1: n = 8; break;
    case 2: if (varint(b, &n)) return 0; break;
    case 5: n = 4; break;
    default: return 0;
    }
    if (n > b->n) return 0;
    v->p = b->p; v->n = n;
    b->p += n; b->n -= n;
    return tag >> 3;
}

static struct span field(struct span b, unsigned id)
{
    unsigned tag;
    struct span v;
    while ((tag = next(&b, &v)) != 0) if (tag == id) return v;
    return (struct span){NULL, 0};
}

static void decode(struct ssc *s, struct span uid, struct span event,
                   ssc_report cb, void *cookie)
{
    struct span id = field(event, 1), data = field(event, 3);
    uint32_t msg;
    if (uid.n != 18 || id.n != 4 || !data.n) return;
    memcpy(&msg, id.p, 4);
    if (msg == 768 && !memcmp(uid.p, lookup, 18)) {
        struct span name = field(data, 1), sensor = field(data, 2);
        if (sensor.n != 18) return;
        if (name.n && !name.p[name.n-1]) --name.n;
        for (int i = 0; i < N_SENSORS; ++i) {
            if (strlen(names[i]) != name.n || memcmp(names[i], name.p, name.n)) continue;
            memcpy(s->sensors[i].uid, sensor.p, 18);
            s->sensors[i].present = 1;
        }
        return;
    }
    for (int i = 0; i < N_SENSORS; ++i) {
        if (!s->sensors[i].period || memcmp(s->sensors[i].uid, uid.p, 18)) continue;
        struct span v = field(data, 1);
        float xyz[3] = {0};
        if (i == PROXIMITY && msg == 769) {
            uint32_t state;
            if (varint(&v, &state) || (state != 0 && state != 3)) return;
            xyz[0] = state == 0 ? 0.f : 5.f;
        } else if (i != PROXIMITY && msg == 1025) {
            size_t n = i == LIGHT ? sizeof(float) : sizeof(xyz);
            if (v.n < n) return;
            memcpy(xyz, v.p, n);
            for (int j = 0; j < 3; ++j) if (!isfinite(xyz[j])) return;
        } else return;
        /* At startup the gyro sometimes emits a saturated triplet beyond
         * its 2000 dps limit. Do not integrate it into the CM7 orientation. */
        if (i == GYRO && (fabsf(xyz[0]) > 34.91f || fabsf(xyz[1]) > 34.91f ||
                          fabsf(xyz[2]) > 34.91f)) return;
        cb(cookie, i, xyz);
        return;
    }
}

int ssc_read(struct ssc *s, ssc_report cb, void *cookie)
{
    struct addr source;
    socklen_t len = sizeof(source);
    uint8_t *b = s->buffer;
    int n = recvfrom(s->fd, b, sizeof(s->buffer), 0, (struct sockaddr *)&source, &len);
    if (n < 0) return errno == EINTR ? 0 : -1;
    if (len != sizeof(source)) return 0;
    if (source.port == 0xfffffffeU && n >= 20) {
        uint32_t words[5];
        memcpy(words, b, sizeof(words));
        if (words[0] == NEW_SERVER && words[1] == SSC_SERVICE && words[3] == 9) {
            s->node = words[3]; s->port = words[4];
            return discover(s);
        }
        return 0;
    }
    if (source.node != s->node || source.port != s->port ||
        n < 7 || n != u16(b + 5) + 7 || b[0] != 4) return 0;
    for (int i = 7; i + 3 <= n;) {
        unsigned type = b[i], size = u16(b + i + 1);
        i += 3;
        if (size > (unsigned)(n - i)) break;
        if (type == 2 && size >= 2 && u16(b + i) == size - 2) {
            struct span body = { b + i + 2, size - 2 };
            struct span uid = field(body, 1), v;
            unsigned tag;
            while ((tag = next(&body, &v)) != 0)
                if (tag == 2) decode(s, uid, v, cb, cookie);
        }
        i += size;
    }
    return 0;
}
