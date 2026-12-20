// SPDX-License-Identifier: Apache-2.0
#include <stdlib.h>
#include "gr.h"
#include "layers.h"

namespace timelm {
namespace {
struct Entry {
    buffer_handle_t handle;
    Source source;
    Entry *next;
};
static Locker registry;
static Entry *entries;
static uint64_t nextGeneration;
}

void rememberLayer(buffer_handle_t h, const Source &source) {
    Entry *e=(Entry *)malloc(sizeof(*e));
    if (!e) return; // The compositor can always draw this layer in software.
    e->handle=h;
    e->source=source;
    Locker::Autolock guard(registry);
    e->source.generation=++nextGeneration;
    e->next=entries;
    entries=e;
}

void forgetLayer(buffer_handle_t h) {
    Locker::Autolock guard(registry);
    for (Entry **p=&entries; *p; p=&(*p)->next) {
        Entry *e=*p;
        if (e->handle==h) {
            *p=e->next;
            free(e);
            return;
        }
    }
}

bool lookupLayer(buffer_handle_t h, Source *out) {
    Locker::Autolock guard(registry);
    for (Entry *e=entries; e; e=e->next) {
        if (e->handle==h) {
            *out=e->source;
            return true;
        }
    }
    return false;
}
}
