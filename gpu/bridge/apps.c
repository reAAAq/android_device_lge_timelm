// SPDX-License-Identifier: Apache-2.0
// The listener receives credentials from the kernel. Only a child running
// under an unprivileged UID may parse a request, map a buffer or initialize Mesa.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/signalfd.h>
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
#include "../app-uid.h"

enum { MAX_CLIENTS = 24, MAX_PER_UID = 3, MAX_SYSTEM = 8 };
static struct slot { pid_t pid; uid_t uid; } slots[MAX_CLIENTS];

static int alloc_slot(uid_t uid)
{
    int used = 0, available = -1;
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (!slots[i].pid) available = i;
        else if (slots[i].uid == uid) used++;
    }
    // SF, the atlas service and system-UID apps each own a context.
    return used < (uid == 1000 ? MAX_SYSTEM : MAX_PER_UID) ? available : -1;
}

/* Use the platform-managed application cache only after dropping to the
 * client uid. Never create directories as root or share system workers'
 * cache with applications. Unknown process names retain the no-disk path. */
static void shader_cache(pid_t peer)
{
    if (getuid()<10000) return;
    char path[256], name[192]={0};
    snprintf(path,sizeof(path),"/proc/%d/cmdline",peer);
    int fd=open(path,O_RDONLY|O_CLOEXEC);
    if (fd<0) return;
    ssize_t n=read(fd,name,sizeof(name)-1);
    close(fd);
    if (n<=0 || n==(ssize_t)sizeof(name)-1) return;
    name[strcspn(name,":")]=0;
    if (!*name || name[0]=='.' ||
        name[strspn(name,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.")]) return;
    snprintf(path,sizeof(path),"/data/data/%s/cache",name);
    struct stat st;
    if (lstat(path,&st) || !S_ISDIR(st.st_mode) || st.st_uid!=getuid() || access(path,W_OK)) return;
    setenv("MESA_SHADER_CACHE_DIR",path,1);
    setenv("MESA_SHADER_CACHE_MAX_SIZE","16M",1);
    setenv("MESA_SHADER_CACHE_DISABLE","false",1);
}

static int worker(int client, uid_t uid, pid_t peer, pid_t parent, int (*run)(int))
{
    gid_t graphics = 1003;
    if (setgroups(1, &graphics) || setgid(uid) || setuid(uid) ||
        prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) ||
        prctl(PR_SET_DUMPABLE, 0, 0, 0, 0) ||
        prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() != parent)
        return 1;
    shader_cache(peer);
    printf("worker pid=%d uid=%u\n", getpid(), getuid());
    return run(client);
}

static void reap(void)
{
    pid_t pid;
    while ((pid = waitpid(-1, NULL, WNOHANG)) > 0)
        for (int i = 0; i < MAX_CLIENTS; i++)
            if (slots[i].pid == pid) slots[i].pid = 0;
}

int serve_apps(int server, int (*run)(int))
{
    struct sockaddr_un path = {0};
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
    sigset_t mask, old;
    sigemptyset(&mask);
    sigaddset(&mask, SIGCHLD);
    if (sigprocmask(SIG_BLOCK, &mask, &old)) return 1;
    int exits = signalfd(-1, &mask, SFD_CLOEXEC | SFD_NONBLOCK);
    if (exits < 0) return 1;
    struct pollfd events[] = {{server, POLLIN, 0}, {exits, POLLIN, 0}};
    const pid_t parent = getpid();
    puts("timelm GPU ready");
    for (;;) {
        if (poll(events, 2, -1) < 0) {
            if (errno == EINTR) continue;
            return 1;
        }
        if (events[1].revents & POLLIN) {
            struct signalfd_siginfo info;
            if (read(exits, &info, sizeof(info)) != sizeof(info)) return 1;
            reap();
        }
        if (events[0].revents & (POLLERR | POLLHUP | POLLNVAL)) return 1;
        if (!(events[0].revents & POLLIN)) continue;
        int client = accept4(server, NULL, NULL, SOCK_CLOEXEC);
        if (client < 0) {
            if (errno == EINTR) continue;
            return 1;
        }
        struct ucred peer;
        len = sizeof(peer);
        if (!getsockopt(client, SOL_SOCKET, SO_PEERCRED, &peer, &len) &&
            len == sizeof(peer)) {
            uid_t render_uid = timelm_render_uid(peer.uid);
            // Charge each peer separately even when workers share AID_NOBODY.
            int i = render_uid ? alloc_slot(peer.uid) : -1;
            if (i >= 0) {
                pid_t pid = fork();
                if (!pid) {
                    close(server);
                    close(exits);
                    if (sigprocmask(SIG_SETMASK, &old, NULL)) _exit(1);
                    _exit(worker(client, render_uid, peer.pid, parent, run));
                }
                if (pid > 0) slots[i] = (struct slot){pid, peer.uid};
            }
        }
        close(client);
    }
}
