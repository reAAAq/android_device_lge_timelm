// SPDX-License-Identifier: Apache-2.0
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#define __user
#include <drm.h>
#include "kms.h"

namespace timelm {
namespace {
const char *const fields[PLANE_FIELDS]={
    "FB_ID","CRTC_ID","CRTC_X","CRTC_Y","CRTC_W","CRTC_H",
    "SRC_X","SRC_Y","SRC_W","SRC_H","zpos","alpha","blend_op"
};

bool physicalPlane(int fd, uint32_t blob) {
    char data[4096];
    drm_mode_get_blob b={};
    b.blob_id=blob;
    if (ioctl(fd,DRM_IOCTL_MODE_GETPROPBLOB,&b) || !b.length || b.length>=sizeof(data))
        return false;
    b.data=(uintptr_t)data;
    if (ioctl(fd,DRM_IOCTL_MODE_GETPROPBLOB,&b) || b.length>=sizeof(data)) return false;
    data[b.length]=0;
    // Smart DMA virtual planes share a pipe with their parent. They cannot
    // be treated as independent overlays on overlapping screen regions.
    if (!strstr(data,"pixel_formats=") || strstr(data,"primary_smart_plane_id=")) return false;
    if (!SCALED) return true;
    const char *up=strstr(data,"max_upscale=");
    return up && atoi(up+strlen("max_upscale="))>=2;
}

bool properties(int fd, Plane *p, bool primary) {
    uint32_t ids[96];
    uint64_t values[96];
    drm_mode_obj_get_properties q={};
    q.obj_id=p->id;
    q.obj_type=DRM_MODE_OBJECT_PLANE;
    q.count_props=96;
    q.props_ptr=(uintptr_t)ids;
    q.prop_values_ptr=(uintptr_t)values;
    if (ioctl(fd,DRM_IOCTL_MODE_OBJ_GETPROPERTIES,&q) || q.count_props>96) return false;
    int type=-1;
    uint32_t blob=0;
    for (unsigned i=0;i<q.count_props;++i) {
        drm_mode_get_property prop={};
        prop.prop_id=ids[i];
        if (ioctl(fd,DRM_IOCTL_MODE_GETPROPERTY,&prop)) return false;
        if (!strcmp(prop.name,"type")) type=values[i];
        if (!strcmp(prop.name,"capabilities")) blob=values[i];
        for (int k=0;k<PLANE_FIELDS;++k)
            if (!strcmp(prop.name,fields[k])) p->property[k]=ids[i];
    }
    for (int k=0;k<PLANE_FIELDS;++k) if (!p->property[k]) return false;
    // SDE also advertises idle scaling-capable VIG pipes as Primary.
    // Only claim unbound pipes with a compatible CRTC and atomic TEST_ONLY.
    bool suitable=primary ? type==1 : (type==0 || (SCALED && type==1));
    return suitable && physicalPlane(fd,blob);
}
}

bool Mixer::discover(int card, uint32_t controller) {
    fd=card;
    crtc=controller;
    count=0;
    drm_set_client_cap cap={};
    cap.capability=DRM_CLIENT_CAP_ATOMIC;
    cap.value=1;
    if (ioctl(fd,DRM_IOCTL_SET_CLIENT_CAP,&cap)) return false;
    uint32_t ids[64];
    drm_mode_card_res r={};
    r.count_crtcs=32;
    r.crtc_id_ptr=(uintptr_t)ids;
    if (ioctl(fd,DRM_IOCTL_MODE_GETRESOURCES,&r) || r.count_crtcs>32) return false;
    unsigned index=0;
    while (index<r.count_crtcs && ids[index]!=crtc) ++index;
    if (index==r.count_crtcs) return false;
    drm_mode_get_plane_res res={};
    res.count_planes=64;
    res.plane_id_ptr=(uintptr_t)ids;
    if (ioctl(fd,DRM_IOCTL_MODE_GETPLANERESOURCES,&res) || res.count_planes>64) return false;
    for (int pass=0;pass<2;++pass) {
        for (unsigned i=0;i<res.count_planes && count<MAX_LAYERS;++i) {
            drm_mode_get_plane q={};
            q.plane_id=ids[i];
            if (ioctl(fd,DRM_IOCTL_MODE_GETPLANE,&q) || !(q.possible_crtcs&(1u<<index))) continue;
            if (pass==0 ? q.crtc_id!=crtc : q.crtc_id!=0 || q.fb_id!=0) continue;
            Plane p={};
            p.id=q.plane_id;
            if (properties(fd,&p,pass==0)) planes[count++]=p;
        }
        if (!pass && count!=1) return false;
    }
    return count>=(SCALED ? 1 : 2);
}

int Mixer::submit(const Placement *stack, int n, int previous, bool test, uint64_t cookie, bool nativeBuffer) const {
    if (n<1 || n>count || previous>count) return -EINVAL;
    uint32_t ids[MAX_LAYERS], counts[MAX_LAYERS], props[MAX_LAYERS*PLANE_FIELDS];
    uint64_t values[MAX_LAYERS*PLANE_FIELDS];
    int objects=n>previous ? n : previous;
    // The active primary is the VIG pipe. Other physical pipes are
    // unscaled DMA planes. Swap assignments, never the blend order.
    int zoom=-1;
    for (int i=0;!SCALED && i<n;++i) {
        const Placement &p=stack[i];
        if (!p.srcW || (p.srcW==p.width && p.srcH==p.height)) continue;
        if (zoom!=-1) return -ENOSPC;
        zoom=i;
    }
    int offset=0;
    for (int i=0;i<objects;++i) {
        ids[i]=planes[i].id;
        // Detach old overlay planes in the same transaction that presents
        // the new primary, including the first software frame on fallback.
        if (i>=n) {
            counts[i]=2;
            for (int k=0;k<2;++k) {
                props[offset]=planes[i].property[k];
                values[offset++]=0;
            }
            continue;
        }
        int z=zoom>0 ? (i==0 ? zoom : i==zoom ? 0 : i) : i;
        const Placement &p=stack[z];
        int x=p.x, y=p.y, w=p.width, h=p.height;
        if (SCALED && !nativeBuffer) {
            x=panelEdge(p.x);
            y=panelEdge(p.y);
            w=panelEdge(p.x+p.width)-x;
            h=panelEdge(p.y+p.height)-y;
        }
        uint32_t fieldsToSet[]={p.fb,crtc,(uint32_t)x,(uint32_t)y,
            (uint32_t)w,(uint32_t)h,
            (uint32_t)p.srcX<<16,(uint32_t)p.srcY<<16,
            (uint32_t)(p.srcW ? p.srcW : p.width)<<16,
            (uint32_t)(p.srcH ? p.srcH : p.height)<<16,
            (uint32_t)z,255,(uint32_t)p.blend};
        counts[i]=PLANE_FIELDS;
        for (int k=0;k<PLANE_FIELDS;++k) {
            props[offset]=planes[i].property[k];
            values[offset++]=fieldsToSet[k];
        }
    }
    drm_mode_atomic request={};
    request.flags=test ? DRM_MODE_ATOMIC_TEST_ONLY : 0;
    if (cookie && !test) {
        request.flags=DRM_MODE_ATOMIC_NONBLOCK | DRM_MODE_PAGE_FLIP_EVENT;
        request.user_data=cookie;
    }
    request.count_objs=objects;
    request.objs_ptr=(uintptr_t)ids;
    request.count_props_ptr=(uintptr_t)counts;
    request.props_ptr=(uintptr_t)props;
    request.prop_values_ptr=(uintptr_t)values;
    int ret;
    do { ret=ioctl(fd,DRM_IOCTL_MODE_ATOMIC,&request); } while (ret<0 && errno==EINTR);
    return ret<0 ? -errno : 0;
}
}
