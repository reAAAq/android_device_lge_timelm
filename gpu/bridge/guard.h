/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

/* KitKat's linker has no ELF TLS. The paired guards run on every return,
 * including client-side validation failures. They also allow a wrapper to
 * delegate to another public entry point on the same rendering thread. */
int enter_client(void);
void leave_client(int *);
#define CLIENT_GUARD int guard __attribute__((cleanup(leave_client))) = enter_client()
#define GL_GUARD(value) CLIENT_GUARD; if (!guard) return value
