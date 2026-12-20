// SPDX-License-Identifier: Apache-2.0
/* Use the platform transport and services over one authenticated SSH channel.
 * Do not run adb_main(): it also starts unauthenticated TCP listeners. */
#define main timelm_default_main
#include "adb.c"
#undef main

struct pipe_end { int src, dst; };

static void *relay(void *arg)
{
    struct pipe_end *end = arg;
    char buf[8192];
    for (;;) {
        int n = adb_read(end->src, buf, sizeof(buf));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0 || writex(end->dst, buf, n)) _exit(0);
    }
    return NULL;
}

int main(void)
{
    int channel[2];
    int in = dup(STDIN_FILENO), out = dup(STDOUT_FILENO);
    adb_thread_t worker;
    struct pipe_end rx, tx;
    if (getuid() != 0 || in < 0 || out < 0 || isatty(in)) return 1;
    close_on_exec(in);
    close_on_exec(out);
    /* Keep diagnostics and forked services out of the binary stream. */
    if (dup2(STDERR_FILENO, STDOUT_FILENO) < 0 ||
        dup2(STDERR_FILENO, STDIN_FILENO) < 0 ||
        adb_socketpair(channel) < 0) return 1;
    signal(SIGPIPE, SIG_IGN);
    /* Match adb_main. SSH starts with umask 077, which prevents the
     * package manager from reading APKs staged by the sync service. */
    umask(000);
    adb_trace_init();
    init_transport_registration();
    rx.src = in;
    rx.dst = tx.src = channel[1];
    tx.dst = out;
    if (adb_thread_create(&worker, relay, &rx) ||
        adb_thread_create(&worker, relay, &tx)) return 1;
    register_socket_transport(channel[0], "timelm-usb", 0, 1);
    fdevent_loop();
    return 0;
}
