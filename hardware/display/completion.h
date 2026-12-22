// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_COMPLETION_H
#define TIMELM_COMPLETION_H
#include <pthread.h>
#include <poll.h>
#include "kms.h"
#include "release.h"

namespace timelm {
// One outstanding display update. The waiter never takes the gralloc lock.
// Reaping even when the UI becomes idle prevents starving a producer.
struct Completion {
    pthread_mutex_t lock;
    pthread_cond_t changed;
    pthread_t thread;
    bool started, stopping, pending, failed;
    int display;
    const ReleaseSource *source;
    uint64_t cookie;
    int outgoing[MAX_LAYERS];
    int presented; // fd+1, independent of the lifetime of each displayed buffer
    unsigned released;

    bool waitFlip() const {
        pollfd p={display,POLLIN,0};
        int n;
        do { n=poll(&p,1,500); } while (n<0 && errno==EINTR);
        if (n!=1 || !(p.revents&POLLIN)) return false;
        drm_event_vblank event={};
        do { n=read(display,&event,sizeof(event)); } while (n<0 && errno==EINTR);
        return n==(int)sizeof(event) && event.base.type==DRM_EVENT_FLIP_COMPLETE &&
            event.user_data==cookie;
    }
    void finish() {
        if (presented) {
            int fd=presented-1;
            if (!source->signal(fd)) ALOGE("DPU presentation signal failed: %d",errno);
            close(fd);
            presented=0;
        }
        for (int i=0;i<MAX_LAYERS;++i) if (outgoing[i]) {
            int fd=outgoing[i]-1;
            if (source->signal(fd)) ++released;
            else ALOGE("DPU deferred release failed: %d",errno);
            close(fd);
            outgoing[i]=0;
        }
    }
    static void *run(void *arg) {
        Completion *c=static_cast<Completion *>(arg);
        pthread_mutex_lock(&c->lock);
        for (;;) {
            while (!c->pending && !c->stopping)
                pthread_cond_wait(&c->changed,&c->lock);
            if (c->stopping) break;
            pthread_mutex_unlock(&c->lock);
            bool ok=c->waitFlip();
            if (ok) c->finish();
            pthread_mutex_lock(&c->lock);
            c->failed=!ok;
            c->pending=false;
            pthread_cond_broadcast(&c->changed);
        }
        pthread_mutex_unlock(&c->lock);
        return NULL;
    }
    bool start(int fd,const ReleaseSource *s) {
        display=fd;
        source=s;
        pthread_mutex_init(&lock,NULL);
        pthread_cond_init(&changed,NULL);
        started=!pthread_create(&thread,NULL,run,this);
        if (!started) {
            pthread_cond_destroy(&changed);
            pthread_mutex_destroy(&lock);
        }
        return started;
    }
    void enqueue(uint64_t tag) {
        pthread_mutex_lock(&lock);
        cookie=tag;
        pending=true;
        pthread_cond_signal(&changed);
        pthread_mutex_unlock(&lock);
    }
    bool drain() {
        if (!started) return true;
        pthread_mutex_lock(&lock);
        while (pending) pthread_cond_wait(&changed,&lock);
        pthread_mutex_unlock(&lock);
        return !failed;
    }
    void stop() {
        if (!started) return;
        drain();
        pthread_mutex_lock(&lock);
        stopping=true;
        pthread_cond_signal(&changed);
        pthread_mutex_unlock(&lock);
        pthread_join(thread,NULL);
        pthread_cond_destroy(&changed);
        pthread_mutex_destroy(&lock);
        started=false;
    }
};
}
#endif
