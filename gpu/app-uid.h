// SPDX-License-Identifier: Apache-2.0
#pragma once

// The loader, EGL client and socket listener must agree on eligibility.
// Zero rejects the client. Platform services always render as AID_NOBODY.
static inline unsigned timelm_render_uid(unsigned uid)
{
    switch (uid) {
    case 1000:  // system
    case 9800:  // miui_backup, see AndroidBoard.mk and sepolicy/seapp_contexts
    case 9801:  // miui_theme
    case 9802:  // miui_updater
        return 9999;
    default:
        return uid >= 10000 && uid < 20000 ? uid : 0;
    }
}
