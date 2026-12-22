/* SPDX-License-Identifier: Apache-2.0 */
#define _GNU_SOURCE
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <grp.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "wire.h"
#include "ops.h"
#include "worker.h"

int serve_apps(int server, int (*run)(int));

int reply_fence=-1;

static int session(int fd)
{
    int mem = memfd_create("timelm-gpu", MFD_CLOEXEC|MFD_ALLOW_SEALING);
    if (mem < 0 || ftruncate(mem, 2*REGION) ||
        fcntl(mem, F_ADD_SEALS, F_SEAL_SHRINK|F_SEAL_GROW|F_SEAL_SEAL)) {
        perror("shared memory");
        return 1;
    }
    uint8_t *map = mmap(NULL, 2*REGION, PROT_READ|PROT_WRITE, MAP_SHARED, mem, 0);
    uint8_t *snapshot = malloc(REGION);
    if (map == MAP_FAILED || !snapshot) return 1;
    uint32_t hello[] = {WIRE_VERSION, REGION};
    struct iovec iov = {hello, sizeof(hello)};
    union { struct cmsghdr align; char data[CMSG_SPACE(sizeof(int))]; } aux = {0};
    struct msghdr msg = {.msg_iov = &iov, .msg_iovlen = 1,
                         .msg_control = aux.data, .msg_controllen = sizeof(aux)};
    struct cmsghdr *c = CMSG_FIRSTHDR(&msg);
    c->cmsg_level = SOL_SOCKET;
    c->cmsg_type = SCM_RIGHTS;
    c->cmsg_len = CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(c), &mem, sizeof(mem));
    if (sendmsg(fd, &msg, MSG_NOSIGNAL) != sizeof(hello)) return 1;
    close(mem);
    uint32_t serial = 0, commands = 0;
    for (;;) {
        struct ticket t;
        iov=(struct iovec){&t,sizeof(t)};
        msg.msg_controllen=sizeof(aux);
        msg.msg_flags=0;
        ssize_t n=recvmsg(fd,&msg,MSG_TRUNC|MSG_CMSG_CLOEXEC);
        if (n == 0) break;
        if (n != sizeof(t) || t.serial != ++serial || t.bytes > REGION || !t.bytes) return 1;
        /* Take ownership of the batch before checking any variable lengths. */
        memcpy(snapshot, map, t.bytes);
        struct answer reply = {.serial = serial};
        if (msg.msg_flags & (MSG_TRUNC|MSG_CTRUNC)) return 1;
        c=CMSG_FIRSTHDR(&msg);
        if (c) {
            const struct command *cmd=(const void *)snapshot;
            if (c->cmsg_level!=SOL_SOCKET || c->cmsg_type!=SCM_RIGHTS ||
                c->cmsg_len!=CMSG_LEN(sizeof(int)) || CMSG_NXTHDR(&msg,c) ||
                t.bytes!=sizeof(*cmd) || (cmd->op!=FRAME_IMPORT && cmd->op!=TEXTURE_IMPORT && cmd->op!=FENCE_WAIT) || cmd->bytes) return 1;
            int buffer;
            memcpy(&buffer,CMSG_DATA(c),sizeof(buffer));
            if (cmd->op==FENCE_WAIT) reply.value=wait_render_fence(buffer);
            else if (cmd->op==TEXTURE_IMPORT) reply.value=texture_import(cmd->a,buffer);
            else reply.value=register_buffer(cmd->a,buffer);
            close(buffer);
            ++commands;
        } else for (uint32_t off = 0; off < t.bytes;) {
            if (t.bytes-off < sizeof(struct command)) return 1;
            const struct command *cmd = (const void *)(snapshot+off);
            off += sizeof(*cmd);
            if (cmd->bytes > REGION || align8(cmd->bytes) > t.bytes-off) return 1;
            if ((cmd->op==FRAME_DONE || cmd->op==FENCE_EXPORT) && off!=t.bytes) return 1;
            if (!execute(cmd, snapshot+off, map+REGION, &reply)) {
                fprintf(stderr, "rejected op %u bytes %u\n", cmd->op, cmd->bytes);
                return 1;
            }
            ++commands;
            off += align8(cmd->bytes);
        }
        if (reply_fence>=0) {
            iov=(struct iovec){&reply,sizeof(reply)};
            msg.msg_controllen=sizeof(aux);
            msg.msg_flags=0;
            c=CMSG_FIRSTHDR(&msg);
            c->cmsg_level=SOL_SOCKET;
            c->cmsg_type=SCM_RIGHTS;
            c->cmsg_len=CMSG_LEN(sizeof(int));
            memcpy(CMSG_DATA(c),&reply_fence,sizeof(int));
            do n=sendmsg(fd,&msg,MSG_NOSIGNAL); while (n<0 && errno==EINTR);
            close(reply_fence);
            reply_fence=-1;
            if (n!=sizeof(reply)) break;
        } else if (send(fd, &reply, sizeof(reply), MSG_NOSIGNAL) != sizeof(reply)) break;
    }
    finish_session();
    printf("session pid=%d commands=%u batches=%u\n", getpid(), commands, serial);
    return 0;
}

static volatile sig_atomic_t stop;
static void stopping(int signo) { (void)signo; stop = 1; }

/* The APK test uses a root-owned executable and a dedicated same-UID
 * socket directory. Drop root before accepting any commands or opening Mesa. */
static int app_identity(const char *arg)
{
    char *end;
    long uid = strtol(arg, &end, 10);
    gid_t graphics = 1003;
    if (*end || uid < 10000 || uid > 19999 || geteuid() != 0) return -1;
    /* Don't retain shell descriptors (including the adb transport) as the app. */
    DIR *dir=opendir("/proc/self/fd");
    if (!dir) return -1;
    struct dirent *entry;
    while ((entry=readdir(dir))) {
        int fd=atoi(entry->d_name);
        if (fd>2 && fd!=dirfd(dir)) close(fd);
    }
    closedir(dir);
    if (setgroups(1,&graphics) || setgid(uid) || setuid(uid) ||
        prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0) || chdir("ipc")) return -1;
    return 0;
}

int main(int argc, char **argv)
{
    setbuf(stdout, NULL);
    umask(0077);
    if (argc == 2 && !strcmp(argv[1], "--apps")) {
        const char *socket = getenv("ANDROID_SOCKET_timelm_gpu");
        return socket ? serve_apps(atoi(socket), session) : 1;
    }
    if (argc>2 || (argc==2 && app_identity(argv[1]))) {
        fprintf(stderr, "unable to enter test app identity\n");
        return 1;
    }
    struct stat dir;
    if (stat(".", &dir) || dir.st_uid != geteuid() || (dir.st_mode & 0077)) {
        fprintf(stderr, "run in a private directory\n");
        return 1;
    }
    int server = socket(AF_UNIX, SOCK_SEQPACKET|SOCK_CLOEXEC, 0);
    struct sockaddr_un addr = {.sun_family = AF_UNIX, .sun_path = ENDPOINT};
    if (server < 0 || bind(server, (void *)&addr, sizeof(addr)) || listen(server, 4)) {
        perror("listen");
        return 1;
    }
    signal(SIGCHLD, SIG_IGN);
    struct sigaction sa = {.sa_handler = stopping};
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    printf("timelm-gpud ready pid=%d wire=%08x " WIRE_LABEL "\n", getpid(), WIRE_VERSION);
    /* No EGL initialization in the listener. Each worker owns its GPU state. */
    while (!stop) {
        int client = accept4(server, NULL, NULL, SOCK_CLOEXEC);
        if (client < 0) {
            if (errno == EINTR) continue;
            perror("accept");
            break;
        }
        struct ucred peer;
        socklen_t len = sizeof(peer);
        if (!getsockopt(client, SOL_SOCKET, SO_PEERCRED, &peer, &len) && peer.uid == geteuid()) {
            pid_t parent = getpid();
            pid_t pid = fork();
            if (!pid) {
                close(server);
                signal(SIGTERM, SIG_DFL);
                prctl(PR_SET_PDEATHSIG, SIGTERM);
                if (getppid() != parent) _exit(1);
                if (argc==2) shader_cache(peer.pid);
                _exit(session(client));
            }
            if (pid < 0) perror("fork");
        }
        close(client);
    }
    close(server);
    unlink(ENDPOINT);
    return stop ? 0 : 1;
}
