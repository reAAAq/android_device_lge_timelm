// SPDX-License-Identifier: Apache-2.0
/* Exercise KGSL's 32-bit compatibility path from a Gingerbread process. */
#include <fcntl.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/msm_kgsl.h>

int main(void)
{
    int fd = open("/dev/kgsl-3d0", O_RDWR);
    struct kgsl_devinfo info = {0};
    struct kgsl_device_getproperty get = { KGSL_PROP_DEVICE_INFO, &info, sizeof(info) };
    /* LOS 4.19 requires the preamble and no-GMEM-allocation flags. */
    struct kgsl_drawctxt_create create = { 0x10 | 0x02 | (1U << 20), 0 };
    struct kgsl_drawctxt_destroy destroy;
    if (fd < 0) { perror("open kgsl"); return 1; }
    if (ioctl(fd, IOCTL_KGSL_DEVICE_GETPROPERTY, &get) != 0) {
        perror("device info"); return 1;
    }
    printf("KGSL chip=%08x mmu=%u GMEM=%u bytes\n",
            info.chip_id, info.mmu_enabled, info.gmem_sizebytes);
    if ((info.chip_id >> 8) != 0x060500 || !info.mmu_enabled) return 1;
    if (ioctl(fd, IOCTL_KGSL_DRAWCTXT_CREATE, &create)) {
        perror("create context"); return 1;
    }
    destroy.drawctxt_id = create.drawctxt_id;
    if (ioctl(fd, IOCTL_KGSL_DRAWCTXT_DESTROY, &destroy)) {
        perror("destroy context"); return 1;
    }
    close(fd);
    puts("PASS ARM32 KGSL context lifecycle");
    return 0;
}
