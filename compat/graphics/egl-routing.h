/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <cutils/properties.h>

/* API 17's Loader chooses just one driver. Expose the optional config
 * to selected application processes only. No config selects libagl.
 * This overload is visible only inside android:: in EGL/Loader.cpp. */
namespace android {
static inline FILE *fopen(const char *path, const char *mode)
{
    if (!strcmp(path, "/system/lib/egl/egl.cfg")) {
        const uid_t uid = getuid();
        if (uid < 10000 || uid >= 20000 || access("/dev/socket/timelm_gpu", W_OK))
            return NULL;
        char choice[PROPERTY_VALUE_MAX], app[16];
        property_get("debug.timelm.gpu", choice, "off");
        snprintf(app, sizeof(app), "%u", (unsigned)uid);
        if (strcmp(choice, "apps") && strcmp(choice, app)) {
            property_get("debug.timelm.hwui", choice, "off");
            if (strcmp(choice, app)) return NULL;
        }
    }
    return ::fopen(path, mode);
}
}
