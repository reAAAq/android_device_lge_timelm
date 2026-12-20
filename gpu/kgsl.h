/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void require_kgsl(void)
{
    DIR *fds = opendir("/proc/self/fd");
    if (!fds) { perror("opendir /proc/self/fd"); exit(1); }
    struct dirent *entry;
    while ((entry = readdir(fds))) {
        char path[256];
        ssize_t n = readlinkat(dirfd(fds), entry->d_name, path, sizeof(path)-1);
        if (n < 0) continue;
        path[n] = 0;
        if (!strcmp(path, "/dev/kgsl-3d0")) {
            printf("KGSL fd=%s\n", entry->d_name);
            closedir(fds);
            return;
        }
    }
    closedir(fds);
    fprintf(stderr, "No KGSL descriptor held by this process\n");
    exit(1);
}
