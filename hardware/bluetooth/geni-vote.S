/* SPDX-License-Identifier: Apache-2.0
 * The 4.19 compat tty table does not dispatch TIOCPMGET. Use the native
 * ioctl on an inherited descriptor. GENI unvotes on the last UART close.
 */
.text
.global _start
_start:
    mov x0, #0
    mov x1, #0x544d
    mov x2, #0
    mov x8, #29
    svc #0
    cmp x0, #0
    cset x0, ne
    mov x8, #93
    svc #0
.section .note.GNU-stack,"",%progbits
