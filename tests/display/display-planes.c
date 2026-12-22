/* SPDX-License-Identifier: Apache-2.0 */
/* Snapshot active mixer planes and geometry without reading pixels. */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#define __user
#include <drm.h>

#define GET(cmd,arg) do { if (ioctl(fd,DRM_IOCTL_##cmd,&arg)<0) { perror(#cmd);return 1; } } while (0)

int main(int argc, char **argv)
{
    int inventory=argc==2 && !strcmp(argv[1],"--inventory");
    if (argc!=1 && !inventory) return 1;
    int fd=open("/dev/card0",O_RDONLY|O_CLOEXEC);
    if (fd<0) fd=open("/dev/dri/card0",O_RDONLY|O_CLOEXEC);
    if (fd<0) return 1;
    struct drm_set_client_cap cap={.capability=DRM_CLIENT_CAP_ATOMIC,.value=1};
    GET(SET_CLIENT_CAP,cap);
    uint32_t ids[64];
    struct drm_mode_get_plane_res r={.plane_id_ptr=(uintptr_t)ids,.count_planes=64};
    GET(MODE_GETPLANERESOURCES,r);
    if (r.count_planes>64) return 1;
    unsigned active=0;
    for (unsigned i=0;i<r.count_planes;++i) {
        struct drm_mode_get_plane p={.plane_id=ids[i]};
        GET(MODE_GETPLANE,p);
        if (!inventory && (!p.crtc_id || !p.fb_id)) continue;
        uint32_t props[96];
        uint64_t values[96];
        struct drm_mode_obj_get_properties q={
            .obj_id=p.plane_id,.obj_type=DRM_MODE_OBJECT_PLANE,.count_props=96,
            .props_ptr=(uintptr_t)props,.prop_values_ptr=(uintptr_t)values
        };
        GET(MODE_OBJ_GETPROPERTIES,q);
        if (q.count_props>96) return 1;
        if (inventory) {
            int type=-1, child=-1, input=0;
            for (unsigned j=0;j<q.count_props;++j) {
                struct drm_mode_get_property prop={.prop_id=props[j]};
                GET(MODE_GETPROPERTY,prop);
                if (!strcmp(prop.name,"type")) type=values[j];
                if (!strcmp(prop.name,"input_fence")) input=prop.prop_id;
                if (!strcmp(prop.name,"capabilities") && values[j]) {
                    char text[4096]={0};
                    struct drm_mode_get_blob blob={.blob_id=values[j],
                        .data=(uintptr_t)text,.length=sizeof(text)};
                    GET(MODE_GETPROPBLOB,blob);
                    if (blob.length && blob.length<sizeof(text)) {
                        blob.data=(uintptr_t)text;
                        GET(MODE_GETPROPBLOB,blob);
                        text[sizeof(text)-1]=0;
                        child=strstr(text,"primary_smart_plane_id=")!=NULL;
                    }
                }
            }
            printf("plane=%u crtc=%u possible=%#x type=%d shared=%d input_fence=%d\n",
                   p.plane_id,p.crtc_id,p.possible_crtcs,type,child,input);
            continue;
        }
        ++active;
        printf("plane=%u crtc=%u fb=%u",p.plane_id,p.crtc_id,p.fb_id);
        struct drm_mode_fb_cmd fb={.fb_id=p.fb_id};
        GET(MODE_GETFB,fb);
        printf(" bpp=%u pitch=%u",fb.bpp,fb.pitch);
        if (fb.handle) {
            struct drm_gem_close release={.handle=fb.handle};
            GET(GEM_CLOSE,release);
        }
        for (unsigned j=0;j<q.count_props;++j) {
            struct drm_mode_get_property prop={.prop_id=props[j]};
            GET(MODE_GETPROPERTY,prop);
            if ((!strncmp(prop.name,"CRTC_",5) && strcmp(prop.name,"CRTC_ID")) ||
                !strcmp(prop.name,"zpos") || !strcmp(prop.name,"blend_op"))
                printf(" %s=%d",prop.name,(int)values[j]);
        }
        putchar('\n');
    }
    return active || inventory ? 0 : 2;
}
