// SPDX-License-Identifier: Apache-2.0
/* Q6 AFE setup for the single primary output on timelm LAO rev 1.02.
 * Wire layout from techpack/audio/include/uapi/linux/msm_audio_calibration.h.
 * Gingerbread's exported headers predate both this interface and ION.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "afe.h"
#include "primary.h"

#define AFE_DIR "/dev/snd/afe/"
#define CAL_ALLOC _IOWR('a', 200, void *)
#define CAL_SET   _IOWR('a', 203, void *)
#define ION_ALLOC _IOWR('I', 0, struct allocation)
enum { RX_COMMON = 16, RX_TOPOLOGY = 23, CORE_TOPOLOGIES = 39 };
enum { SPEAKER = 15, TFA_RX = 0x1000b900 };

struct allocation {
    uint64_t length;
    uint32_t heap, flags, fd, unused;
};

struct calibration {
    int32_t size, version, type, payload;
    int32_t format, block, bytes, handle;
    int32_t info[4];
};

static int submit(int fd, int request, struct calibration *msg, int words)
{
    msg->payload = (4 + words) * sizeof(int32_t);
    msg->size = 4 * sizeof(int32_t) + msg->payload;
    return ioctl(fd, request, msg) < 0 ? -errno : 0;
}

/* Only the checked pieces staged in tmpfs are available to mediaserver. */
static int load_block(int fd, int type, const char *path, int length)
{
    struct calibration cal = {};
    struct allocation alloc = {};
    struct stat st;
    int input, ion, rc;
    void *mapped;
    input = open(path, O_RDONLY | O_NOFOLLOW);
    if (input < 0) return -errno;
    rc = -EINVAL;
    if (fstat(input, &st) < 0 || !S_ISREG(st.st_mode) || st.st_size != length)
        goto done;
    ion = open(AFE_DIR "ion", O_RDWR);
    if (ion < 0) {
        rc = -errno;
        goto done;
    }
    alloc.length = (length + 4095) & ~4095;
    alloc.heap = 1U << 25; /* ION_SYSTEM_HEAP_ID */
    rc = ioctl(ion, ION_ALLOC, &alloc) < 0 ? -errno : 0;
    close(ion);
    if (rc < 0) goto done;
    mapped = mmap(NULL, alloc.length, PROT_READ | PROT_WRITE, MAP_SHARED, alloc.fd, 0);
    if (mapped == MAP_FAILED) {
        rc = -errno;
        goto release;
    }
    if (read(input, mapped, length) != length)
        rc = -EIO;
    munmap(mapped, alloc.length);
    if (rc < 0) goto release;
    cal.type = type;
    cal.handle = alloc.fd;
    cal.bytes = alloc.length;
    rc = submit(fd, CAL_ALLOC, &cal, 0);
    if (rc < 0) goto release;
    cal.bytes = length;
    if (type == RX_COMMON) {
        cal.info[0] = SPEAKER;
        cal.info[1] = 0; /* RX_DEVICE */
        cal.info[2] = TIMELM_RATE;
    }
    rc = submit(fd, CAL_SET, &cal, type == RX_COMMON ? 3 : 0);
release:
    close(alloc.fd);
done:
    close(input);
    return rc;
}

int timelm_afe_open(void)
{
    struct calibration top = {};
    int fd = open(AFE_DIR "msm_audio_cal", O_RDWR);
    int rc;
    if (fd < 0) return -errno;

    /* This image has a single audio client. Q6 marks port data stale on use. */
    rc = load_block(fd, CORE_TOPOLOGIES, AFE_DIR "topologies", 5180);
    if (!rc) rc = load_block(fd, RX_COMMON, AFE_DIR "speaker", 64);
    if (!rc) {
        top.type = RX_TOPOLOGY;
        top.handle = -1;
        top.info[0] = TFA_RX;
        top.info[1] = SPEAKER;
        top.info[2] = 0;
        top.info[3] = TIMELM_RATE;
        rc = submit(fd, CAL_SET, &top, 4);
    }
    if (rc < 0) {
        close(fd);
        return rc;
    }
    return fd;
}
