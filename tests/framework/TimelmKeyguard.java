// SPDX-License-Identifier: Apache-2.0
import android.os.ServiceManager;
import android.view.IWindowManager;

/** Read the same policy state that GlassBoard consults before drawing. */
public final class TimelmKeyguard {
    public static void main(String[] args) throws Exception {
        IWindowManager wm = IWindowManager.Stub.asInterface(ServiceManager.getService("window"));
        boolean locked = wm.isKeyguardLocked();
        boolean restricted = wm.inKeyguardRestrictedInputMode();
        boolean secure = wm.isKeyguardSecure();
        System.out.println("locked=" + locked + " restricted=" + restricted + " secure=" + secure);
        if (args.length == 0) return;
        if (args.length != 1 || (!"locked".equals(args[0]) && !"unlocked".equals(args[0]))) {
            throw new IllegalArgumentException("expected locked or unlocked");
        }
        boolean expect = "locked".equals(args[0]);
        if (restricted != expect || locked != expect) System.exit(1);
    }
}
