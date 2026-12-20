// SPDX-License-Identifier: Apache-2.0
// The listener receives credentials from the kernel. Only a child running
// under the peer UID may parse a request, map a buffer or initialize Mesa.
#define _GNU_SOURCE
#include <errno.h>
#include <grp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

enum { MAX_CLIENTS = 24, MAX_PER_UID = 3 };
static struct slot { pid_t pid; uid_t uid; } slots[MAX_CLIENTS];

static int alloc_slot(uid_t uid)
{
    int used = 0, available = -1;
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (slots[i].pid && waitpid(slots[i].pid, NULL, WNOHANG) == slots[i].pid)
            slots[i].pid = 0;
        if (!slots[i].pid) available = i;
        else if (slots[i].uid == uid) used++;
    }
    return used < MAX_PER_UID ? available : -1;
}

static int worker(int client, uid_t uid, pid_t parent, int (*run)(int))
{
    gid_t graphics = 1003;
    if (setgroups(1, &graphics) || setgid(uid) || setuid(uid) ||
        prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) ||
        prctl(PR_SET_DUMPABLE, 0, 0, 0, 0) ||
        prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() != parent)
        return 1;
    printf("worker pid=%d uid=%u\n", getpid(), getuid());
    return run(client);
}

static void child_exit(int sig) { (void)sig; }

int serve_apps(int server, int (*run)(int))
{
    struct sockaddr_un path;
    socklen_t n = sizeof(path);
    int kind = 0;
    socklen_t len = sizeof(kind);
    if (geteuid() || server < 3 || getsockname(server, (void *)&path, &n) ||
        path.sun_family != AF_UNIX || strcmp(path.sun_path, "/dev/socket/timelm_gpu") ||
        getsockopt(server, SOL_SOCKET, SO_TYPE, &kind, &len) || kind != SOCK_SEQPACKET ||
        listen(server, 8)) return 1;
    // Android init passes a property workspace and the listening descriptor.
    // Retain only the listener and standard streams before forking.
    if (server != 3 && dup2(server, 3) < 0) return 1;
    server = 3;
    closefrom(4);
    struct sigaction sa = { .sa_handler = child_exit, .sa_flags = SA_NOCLDSTOP };
    if (sigaction(SIGCHLD, &sa, NULL)) return 1;
    const pid_t parent = getpid();
    puts("timelm GPU ready");
    for (;;) {
        // Also reap after the last app closes, with no new incoming clients.
        for (int i = 0; i < MAX_CLIENTS; i++)
            if (slots[i].pid && waitpid(slots[i].pid, NULL, WNOHANG) == slots[i].pid)
                slots[i].pid = 0;
        int client = accept4(server, NULL, NULL, SOCK_CLOEXEC);
        if (client < 0) {
            if (errno == EINTR) continue;
            return 1;
        }
        struct ucred peer;
        len = sizeof(peer);
        if (!getsockopt(client, SOL_SOCKET, SO_PEERCRED, &peer, &len) &&
            len == sizeof(peer) && peer.uid >= 10000 && peer.uid <= 19999) {
            int i = alloc_slot(peer.uid);
            if (i >= 0) {
                pid_t pid = fork();
                if (!pid) {
                    close(server);
                    signal(SIGCHLD, SIG_DFL);
                    _exit(worker(client, peer.uid, parent, run));
                }
                if (pid > 0) slots[i] = (struct slot){pid, peer.uid};
            }
        }
        close(client);
    }
}
