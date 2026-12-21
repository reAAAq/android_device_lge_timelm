// SPDX-License-Identifier: Apache-2.0
// Loader.cpp resolves both the EGL and GL tables through eglGetProcAddress.
// Choose a single implementation after fork and keep it for the process.
#include <android/log.h>
#include <cutils/properties.h>
#include <dlfcn.h>
#include <pthread.h>
#include <string.h>
#include <unistd.h>

typedef void (*proc_t)(void);
typedef proc_t (*lookup_t)(const char *);
static pthread_once_t once = PTHREAD_ONCE_INIT;
static void *driver;
static lookup_t extensions;

static void select_driver(void)
{
    const char *soft = "/system/lib/egl/libGLES_android.so";
    const char *gpu = "/system/lib/egl/libGLES_timelm.so";
    char mode[PROPERTY_VALUE_MAX];
    uid_t uid = getuid();
    int sf = uid == 1000 && access("/dev/kgsl-3d0", R_OK | W_OK) == 0;
    property_get(sf ? "debug.timelm.sf" : "debug.timelm.hwui", mode, "off");
    if ((uid == 1000 || (uid >= 10000 && uid < 20000)) && strcmp(mode, "off") && !access(gpu, R_OK)) {
        // The core compositor can start before the init-owned socket exists.
        for (int i = 0; sf && i < 200 && access("/dev/socket/timelm_gpu", W_OK); i++)
            usleep(10000);
        if (!access("/dev/socket/timelm_gpu", W_OK))
            driver = dlopen(gpu, RTLD_NOW | RTLD_LOCAL);
    }
    if (!driver) driver = dlopen(soft, RTLD_NOW | RTLD_LOCAL);
    if (!driver) {
        __android_log_print(ANDROID_LOG_ERROR, "TimelmEGL", "%s", dlerror());
        return;
    }
    extensions = (lookup_t)dlsym(driver, "eglGetProcAddress");
}

proc_t eglGetProcAddress(const char *name)
{
    pthread_once(&once, select_driver);
    if (!name || !driver) return NULL;
    proc_t entry = (proc_t)dlsym(driver, name);
    return entry || !extensions ? entry : extensions(name);
}
