/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <cutils/properties.h>

/* API 17's Loader chooses just one driver. Expose the optional config
 * to selected processes only. No config selects libagl.
 * This overload is visible only inside android:: in EGL/Loader.cpp. */
namespace android {
static inline bool timelmProcess(const char *name)
{
    char cmd[128]={0};
    int fd=open("/proc/self/cmdline",O_RDONLY|O_CLOEXEC);
    if (fd<0) return false;
    int n=read(fd,cmd,sizeof(cmd)-1);
    close(fd);
    return n>0 && !strcmp(name,cmd);
}
static inline FILE *fopen(const char *path, const char *mode)
{
    if (!strcmp(path, "/system/lib/egl/egl.cfg")) {
        const uid_t uid = getuid();
        char sf[PROPERTY_VALUE_MAX];
        if (uid==1000 && timelmProcess("/system/bin/surfaceflinger")) {
            property_get("debug.timelm.sf",sf,"off");
            if (strcmp(sf,"gpu") || access("/dev/kgsl-3d0",R_OK|W_OK)) return NULL;
            // Init starts the GPU listener concurrently with class main.
            for (int i=0;i<200 && access("/dev/socket/timelm_gpu", W_OK);++i)
                usleep(10000);
            if (access("/dev/socket/timelm_gpu", W_OK)) return NULL;
            return ::fopen(path, mode);
        }
        if ((uid != 1000 && (uid < 10000 || uid >= 20000)) || access("/dev/socket/timelm_gpu", W_OK))
            return NULL;
        char choice[PROPERTY_VALUE_MAX], app[16];
        property_get("debug.timelm.gpu", choice, "off");
        snprintf(app, sizeof(app), "%u", (unsigned)uid);
        bool explicitGL=uid!=1000 && (!strcmp(choice,"apps") || !strcmp(choice,app));
        property_get("debug.timelm.hwui", choice, "off");
        bool all=!strcmp(choice,"apps"), ui=all || !strcmp(choice,"ui");
        if (uid==1000) {
            if (!ui || !timelmProcess("com.android.settings")) return NULL;
        } else if (!explicitGL && !all && strcmp(choice,app) &&
                   !((ui || !strcmp(choice,"home")) &&
                     (timelmProcess("com.cyanogenmod.trebuchet") || timelmProcess("com.miui.home"))) &&
                   !(ui && timelmProcess("com.android.systemui"))) return NULL;
    }
    return ::fopen(path, mode);
}
}
