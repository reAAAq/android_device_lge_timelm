// SPDX-License-Identifier: Apache-2.0
package org.cyanogenmod.timelm;

import com.android.commands.pm.Pm;

/** Finish a synchronous command even when the Binder pool remains active. */
public final class TimelmPm {
    public static void main(String[] args) {
        Pm.main(args);
        System.exit(0);
    }
}
