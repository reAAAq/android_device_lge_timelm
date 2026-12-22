/* SPDX-License-Identifier: Apache-2.0 */
#ifndef TIMELM_TEST_PLANE_STATE_H
#define TIMELM_TEST_PLANE_STATE_H
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>
#define __user
#include <drm.h>

enum { MAX_PLANES=6, MAX_PROPERTIES=96 };
static const char *const names[]={
    "FB_ID","CRTC_ID","CRTC_X","CRTC_Y","CRTC_W","CRTC_H",
    "SRC_X","SRC_Y","SRC_W","SRC_H","alpha","zpos","blend_op"
};
enum { FIELDS=sizeof(names)/sizeof(names[0]) };
enum { FB, CRTC, DST_X, DST_Y, DST_W, DST_H, SRC_X, SRC_Y, SRC_W, SRC_H, ALPHA, ZPOS, BLEND };
struct plane_reader {
    uint32_t id, property[FIELDS], index[FIELDS];
};

static int read_plane(int fd, struct plane_reader *p, uint64_t *dst)
{
    uint32_t ids[MAX_PROPERTIES];
    uint64_t val[MAX_PROPERTIES];
    struct drm_mode_obj_get_properties q={
        .obj_id=p->id,.obj_type=DRM_MODE_OBJECT_PLANE,.count_props=MAX_PROPERTIES,
        .props_ptr=(uintptr_t)ids,.prop_values_ptr=(uintptr_t)val
    };
    if (ioctl(fd,DRM_IOCTL_MODE_OBJ_GETPROPERTIES,&q) || q.count_props>MAX_PROPERTIES)
        return 0;
    if (!p->property[0]) {
        for (unsigned i=0;i<q.count_props;i++) {
            struct drm_mode_get_property prop={.prop_id=ids[i]};
            if (ioctl(fd,DRM_IOCTL_MODE_GETPROPERTY,&prop)) return 0;
            for (int j=0;j<FIELDS;j++) if (!strcmp(prop.name,names[j])) {
                p->property[j]=ids[i];
                p->index[j]=i;
            }
        }
    }
    for (int j=0;j<FIELDS;j++) {
        unsigned i=p->index[j];
        if (!p->property[j] || i>=q.count_props || p->property[j]!=ids[i]) return 0;
        dst[j]=val[i];
    }
    return 1;
}

#endif
