// SPDX-License-Identifier: Apache-2.0
/* Gingerbread brings the NIC down on disconnect and expects the driver to
 * restore it. nl80211 leaves it disabled. Follow link changes while the
 * supplicant runs, including the initial "no configured networks" case. */
#include <cutils/properties.h>
#include <errno.h>
#include <sys/socket.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include "wpa_ctrl.h"

static int active(void)
{
    char state[PROPERTY_VALUE_MAX];
    property_get("init.svc.wpa_supplicant", state, "");
    return !strcmp(state, "running");
}

static void scan(void)
{
    int i;
    for (i = 0; i < 15 && active(); ++i) {
        char reply[32];
        size_t n = sizeof(reply);
        struct wpa_ctrl *wpa;
        usleep(100000);
        wpa = wpa_ctrl_open("/data/system/wpa_supplicant/wlan0");
        if (!wpa) continue;
        int rc = wpa_ctrl_request(wpa, "SCAN", 4, reply, &n, NULL);
        wpa_ctrl_close(wpa);
        if (!rc && ((n >= 2 && !memcmp(reply, "OK", 2)) ||
                    (n >= 9 && !memcmp(reply, "FAIL-BUSY", 9)))) return;
    }
}

int main(void)
{
    struct sockaddr_nl addr = { .nl_family = AF_NETLINK, .nl_groups = RTMGRP_LINK };
    int link = socket(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE);
    int ctl = socket(AF_INET, SOCK_DGRAM, 0);
    int first = 1;
    if (link < 0 || ctl < 0 ||
        bind(link, (struct sockaddr *)&addr, sizeof(addr)) < 0) return 1;
    while (active()) {
        char msg[4096];
        struct ifreq req;
        memset(&req, 0, sizeof(req));
        strcpy(req.ifr_name, "wlan0");
        if (ioctl(ctl, SIOCGIFFLAGS, &req)) break;
        if (!(req.ifr_flags & IFF_UP)) {
            req.ifr_flags |= IFF_UP;
            if (!active() || ioctl(ctl, SIOCSIFFLAGS, &req)) break;
            scan();
        } else if (first) {
            scan();
        }
        first = 0;
        if (recv(link, msg, sizeof(msg), 0) < 0 &&
            errno != EINTR && errno != ENOBUFS) break;
    }
    close(ctl);
    close(link);
    return 0;
}
