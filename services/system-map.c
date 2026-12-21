// SPDX-License-Identifier: Apache-2.0
// Early init and recovery share one bounded linear target. No libc in first stage.
#include <linux/ioctl.h>
#include <linux/dm-ioctl.h>
#include <asm-generic/unistd.h>

_Static_assert(sizeof(struct dm_ioctl) == 312, "dm ioctl ABI");
// Keep the writable PT_LOAD file-backed. The LAO Recovery kernel faults
// on first access to a zero-length segment beyond the end of this ELF.
static struct {
    struct dm_ioctl io;
    struct dm_target_spec target;
    char params[64];
} request __attribute__((section(".data")));

static long call(long nr, long a, long b, long c, long d) {
    register long x8 asm("x8") = nr;
    register long x0 asm("x0") = a;
    register long x1 asm("x1") = b;
    register long x2 asm("x2") = c;
    register long x3 asm("x3") = d;
    asm volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3), "r"(x8) : "memory");
    return x0;
}

static void copy(char *out, const char *s) {
    while ((*out++ = *s++)) {}
}

// Each recovery binary has exactly one target. No offsets from the zip
// manifest or shell arguments are accepted by the mapping helper.
#ifdef TIMELM_VENDOR_INSTALLER
#define INSTALL_NAME "timelm-vendor"
#define EXTENT_SECTORS 732584
#define LINEAR_PARAMS "/dev/block/by-name/super 8434064"
#else
#define INSTALL_NAME "timelm-install"
#define EXTENT_SECTORS 2330064
#define LINEAR_PARAMS "/dev/block/by-name/super 2048"
#endif

static long control(int fd, unsigned long op, int install) {
    struct dm_ioctl *io = &request.io;
    for (unsigned i = 0; i < sizeof(request); i++)
        ((unsigned char *)&request)[i] = 0;
    io->version[0] = 4;
    io->data_size = sizeof(request);
    io->data_start = sizeof(*io);
    copy(io->name, install ? INSTALL_NAME : "system_a");
    if (op == DM_TABLE_LOAD) {
        io->target_count = 1;
        if (!install) io->flags = DM_READONLY_FLAG;
        request.target.length = EXTENT_SECTORS;
        request.target.next = sizeof(request) - sizeof(*io);
        copy(request.target.target_type, "linear");
        copy(request.params, LINEAR_PARAMS);
    }
    return call(__NR_ioctl, fd, op, (long)io, 0);
}

int run(long argc, char **argv) {
    // r = read-only system_a, w = temporary installer, d = remove installer
    if (argc != 2 || !argv[1][0] || argv[1][1]) return 1;
    char op = argv[1][0];
    if (op != 'r' && op != 'w' && op != 'd') return 1;
#ifdef TIMELM_VENDOR_INSTALLER
    if (op == 'r') return 1;
#endif
    long fd = call(__NR_openat, -100, (long)"/dev/device-mapper", 2, 0);
    if (fd < 0) return 2;
    if (op == 'd') return control(fd, DM_DEV_REMOVE, 1) ? 3 : 0;
    int install = op == 'w';
    if (control(fd, DM_DEV_CREATE, install)) return 4;
    if (control(fd, DM_TABLE_LOAD, install) || control(fd, DM_DEV_SUSPEND, install)) {
        control(fd, DM_DEV_REMOVE, install);
        return 5;
    }
    return 0;
}

asm(".global _start\n_start:\n ldr x0, [sp]\n add x1, sp, #8\n bl run\n mov x8, #93\n svc #0\n");
