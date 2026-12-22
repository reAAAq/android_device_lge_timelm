// SPDX-License-Identifier: Apache-2.0
#pragma once

// The loader, EGL client and socket listener must agree on eligibility.
// Zero rejects the client. Platform services always render as AID_NOBODY.
static inline unsigned timelm_render_uid(unsigned uid)
{
    switch (uid) {
    case 1000:  // system
        return 9999;
    default:
        return uid >= 10000 && uid < 20000 ? uid : 0;
    }
}
