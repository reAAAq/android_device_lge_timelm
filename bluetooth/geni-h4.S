/* SPDX-License-Identifier: Apache-2.0
 * The LOS 4.19 tty compat table rejects GENI's argument-free TIOCPMGET.
 * Take that single vote in native mode and let the stock CM7 hciattach
 * configure termios and the H4 discipline. The extra descriptor must live
 * until hciattach exits. GENI releases the vote on the last TTY close,
 * before freeing the wake interrupt. No sysfs runtime PM override.
 */
.text
.global _start
_start:
    mov x0, #-100                 // AT_FDCWD
    adr x1, port
    mov x2, #0x902                // O_RDWR | O_NOCTTY | O_NONBLOCK
    mov x3, #0
    mov x8, #56                   // openat
    svc #0
    cmp x0, #0
    b.lt fail_open
    mov x1, #0x544d               // TIOCPMGET
    mov x2, #0
    mov x8, #29                   // ioctl
    svc #0
    cbnz x0, fail_vote

    ldr x3, [sp]                  // argc
    adr x0, attach
    add x1, sp, #8                // argv
    str x0, [x1]
    add x2, sp, #16
    add x2, x2, x3, lsl #3        // envp
    mov x8, #221                  // execve
    svc #0
    mov x0, #103
    b leave
fail_vote:
    mov x0, #102
    b leave
fail_open:
    mov x0, #101
leave:
    mov x8, #93                   // exit
    svc #0
port:
    .asciz "/dev/ttyHS0"
attach:
    .asciz "/system/bin/hciattach"
.section .note.GNU-stack,"",%progbits
