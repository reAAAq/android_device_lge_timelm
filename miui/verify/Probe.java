// SPDX-License-Identifier: Apache-2.0
import java.io.BufferedReader;
import java.io.FileReader;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;

/** Exercise the installed DEX files with the host build of the ICS VM. */
public final class Probe {
    private static void checkReload(Method method, int mask, boolean expected) throws Exception {
        boolean value = ((Boolean) method.invoke(null, mask, 0)).booleanValue();
        if (value != expected) {
            throw new AssertionError("needNewResources(" + mask + ", 0) returned " + value);
        }
    }

    private static void checkThemes(ClassLoader loader) throws Exception {
        Class<?> theme = Class.forName("android.content.res.MiuiResources$MIUITheme", false, loader);
        Class<?> resources = Class.forName("android.content.res.MiuiResources", false, loader);
        if (!theme.getSuperclass().getName().equals("android.content.res.Resources$Theme")
                || resources.getDeclaredMethod("newTheme").getReturnType() != theme.getSuperclass()
                || Modifier.isFinal(resources.getSuperclass().getDeclaredMethod("newTheme").getModifiers())) {
            throw new AssertionError("MIUI runtime theme override");
        }
        Class<?> config = Class.forName("android.content.res.Configuration");
        Method reload = config.getMethod("needNewResources", int.class, int.class);
        checkReload(reload, 0, false);
        checkReload(reload, 1, false);
        checkReload(reload, 0x008000, true);    // CM theme
        checkReload(reload, 0x40000000, true);  // Android font scale
        checkReload(reload, 0x80000000, true);  // MIUI theme
        System.out.println("PASS theme subclass, factory and resource reload masks");
    }

    public static void main(String[] args) throws Exception {
        ClassLoader loader = Probe.class.getClassLoader();
        BufferedReader names = new BufferedReader(new FileReader(args[0] + ".list"));
        int count = 0;
        try {
            for (String name; (name = names.readLine()) != null; count++) {
                Class.forName(name, false, loader);
            }
        } finally {
            names.close();
        }
        if (count == 0) {
            throw new AssertionError("Empty class list");
        }
        System.out.println("PASS " + args[0] + " loaded " + count + " classes");
        if ("platform".equals(args[0])) {
            checkThemes(loader);
        }
    }
}
