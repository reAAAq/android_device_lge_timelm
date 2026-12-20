// SPDX-License-Identifier: Apache-2.0
// CM9 assumes evdev always timestamps events with CLOCK_MONOTONIC.
// Linux 4.19 defaults to CLOCK_REALTIME for each new evdev file.
// Select EventHub's built-in monotonic receive-time fallback for this
// translation unit only. No changes to bionic or the kernel clock.
#ifndef _ANDROID_CONFIG_H
#error "EventHub clock configuration must follow AndroidConfig.h"
#endif
#undef HAVE_POSIX_CLOCKS
