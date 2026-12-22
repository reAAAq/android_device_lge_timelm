/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/uio.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <fcntl.h>
#include <errno.h>
#include <unistd.h>
#include "transport.h"
#ifdef TIMELM_WINDOW
#include "../window/window.h"
#endif
#include "ops.h"
#ifdef TIMELM_PRIVATE_TEST
#undef ENDPOINT
#define ENDPOINT "timelm-gpu.sock"
#endif

static int fd = -1;
static uint8_t *input;
static uint32_t used, serial;
struct answer answer;
uint8_t *output;

void close_channel(void)
{
    if (fd >= 0) close(fd);
    if (input) munmap(input, 2*REGION);
    input = output = NULL;
    fd = -1;
    used = serial = 0;
}

int open_channel(void)
{
    if (fd >= 0) return 1;
    struct sockaddr_un addr = {.sun_family = AF_UNIX, .sun_path = ENDPOINT};
    struct timeval timeout = {15, 0};
    fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    if (fd < 0 || fcntl(fd, F_SETFD, FD_CLOEXEC) ||
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout))) goto fail;
    /* init publishes the endpoint before the worker enters listen(). */
    for (unsigned i=0; connect(fd,(void *)&addr,sizeof(addr)); i++) {
        if (errno!=ECONNREFUSED || i>=40) goto fail;
        usleep(10000);
    }
    uint32_t hello[2];
    union { struct cmsghdr align; char data[CMSG_SPACE(sizeof(int))]; } aux;
    struct iovec iov = {hello, sizeof(hello)};
    struct msghdr msg;
    memset(&msg, 0, sizeof(msg));
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = aux.data;
    msg.msg_controllen = sizeof(aux);
    int n = recvmsg(fd, &msg, 0);
    if (n < 0) goto fail;
    struct cmsghdr *c = CMSG_FIRSTHDR(&msg);
    if (!c || c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS ||
        c->cmsg_len != CMSG_LEN(sizeof(int))) goto fail;
    int mem;
    memcpy(&mem, CMSG_DATA(c), sizeof(mem));
    if (n != sizeof(hello) || hello[0] != WIRE_VERSION || hello[1] != REGION) {
        fprintf(stderr,"timelm-gpu: incompatible worker, expected " WIRE_LABEL "\n");
        close(mem);
        goto fail;
    }
    input = mmap(NULL, REGION*2, PROT_READ|PROT_WRITE, MAP_SHARED, mem, 0);
    close(mem);
    if (input == MAP_FAILED) { input = NULL; goto fail; }
    output = input + REGION;
    return 1;
fail:
    close_channel();
    return 0;
}

static int flush_batch(int buffer, int *fence)
{
    if (fd < 0) return 0;
    if (!used) return 1;
#ifdef TIMELM_WINDOW
    // Commands are private to the client until the ticket is sent.
    if (!wait_window_batch()) {
        close_channel();
        return 0;
    }
#endif
    struct ticket t = {++serial, used};
    ssize_t n;
    if (buffer<0) {
        do n=send(fd,&t,sizeof(t),MSG_NOSIGNAL); while (n<0 && errno==EINTR);
    } else {
        struct iovec iov={&t,sizeof(t)};
        union { struct cmsghdr align; char data[CMSG_SPACE(sizeof(int))]; } aux;
        struct msghdr msg;
        memset(&aux,0,sizeof(aux));
        memset(&msg,0,sizeof(msg));
        msg.msg_iov=&iov;
        msg.msg_iovlen=1;
        msg.msg_control=aux.data;
        msg.msg_controllen=sizeof(aux);
        struct cmsghdr *c=CMSG_FIRSTHDR(&msg);
        c->cmsg_level=SOL_SOCKET;
        c->cmsg_type=SCM_RIGHTS;
        c->cmsg_len=CMSG_LEN(sizeof(buffer));
        memcpy(CMSG_DATA(c),&buffer,sizeof(buffer));
        do n=sendmsg(fd,&msg,MSG_NOSIGNAL); while (n<0 && errno==EINTR);
    }
    if (n == sizeof(t)) {
        int received=-1;
        if (fence) {
            struct iovec iov={&answer,sizeof(answer)};
            union { struct cmsghdr align; char data[CMSG_SPACE(sizeof(int))]; } aux;
            struct msghdr msg={0};
            msg.msg_iov=&iov;
            msg.msg_iovlen=1;
            msg.msg_control=aux.data;
            msg.msg_controllen=sizeof(aux);
            do n=recvmsg(fd,&msg,0x40000000 /* MSG_CMSG_CLOEXEC */); while (n<0 && errno==EINTR);
            struct cmsghdr *c=n>0 ? CMSG_FIRSTHDR(&msg) : NULL;
            if (c && c->cmsg_level==SOL_SOCKET && c->cmsg_type==SCM_RIGHTS) {
                size_t count=(c->cmsg_len-CMSG_LEN(0))/sizeof(int);
                for (size_t i=0;i<count;++i) {
                    int v;
                    memcpy(&v,CMSG_DATA(c)+i*sizeof(int),sizeof(int));
                    if (count==1) received=v;
                    else close(v);
                }
                if (count!=1) n=-1;
            }
            if (msg.msg_flags & (MSG_TRUNC|MSG_CTRUNC) ||
                ((answer.value==3)!=(received>=0))) n=-1;
        } else do n=recv(fd,&answer,sizeof(answer),0); while (n<0 && errno==EINTR);
        if (n == sizeof(answer) && answer.serial == serial && answer.bytes <= REGION) {
            if (fence) *fence=received;
            used = 0;
            return 1;
        }
        if (received>=0) close(received);
    }
    fprintf(stderr, "timelm-gpu: lost worker at batch %u\n", serial);
    close_channel();
    return 0;
}

int export_sync_file(void)
{
    int fence=-1;
    if (!queue(FENCE_EXPORT,ARGS(0),NULL,0) || !flush_batch(-1,&fence)) return -1;
    return fence;
}

int wait_sync_file(int fence)
{
    return fence>=0 && submit() && queue(FENCE_WAIT,ARGS(0),NULL,0) &&
           flush_batch(fence,NULL) && answer.value;
}

int finish_window(unsigned id, unsigned slot, int *fence)
{
    *fence=-1;
    if (!queue(FRAME_DONE,ARGS(id,slot),NULL,0) || !flush_batch(-1,fence)) return 0;
    return answer.value;
}

int submit(void) { return flush_batch(-1,NULL); }

/* The one-time import ticket carries exactly one handle, never a GL batch. */
int import_texture(int buffer, const uint32_t *args)
{
    if (buffer<0 || !submit() || !queue(TEXTURE_IMPORT,args,NULL,0) ||
        !flush_batch(buffer,NULL)) return 0;
    return answer.value;
}

int import_buffer(int buffer, const uint32_t *args)
{
    return buffer>=0 && submit() && queue(FRAME_IMPORT,args,NULL,0) &&
           flush_batch(buffer,NULL) && answer.value;
}

int queue(uint32_t op, const uint32_t *args, const void *data, size_t bytes)
{
    if (fd < 0 || bytes > REGION-sizeof(struct command) || (bytes && !data)) return 0;
    uint32_t total = sizeof(struct command) + align8(bytes);
    if (REGION-used < total && !submit()) return 0;
    struct command *c = (void *)(input+used);
    c->op = op;
    c->bytes = bytes;
    memcpy(c->a, args, sizeof(c->a));
    if (bytes) memcpy(c+1, data, bytes);
    used += total;
    return 1;
}

uint32_t call(uint32_t op, const uint32_t *args, const void *data, size_t bytes)
{
    if (queue(op, args, data, bytes) && submit()) return answer.value;
    memset(&answer, 0, sizeof(answer));
    answer.error = 0x3002; /* EGL_BAD_ACCESS */
    return 0;
}
