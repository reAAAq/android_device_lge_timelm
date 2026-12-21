// SPDX-License-Identifier: Apache-2.0
/** Exercise an isolated VM without changing the system runtime setting. */
public final class TimelmRuntime {
    public static void main(String[] args) throws Exception {
        String version = System.getProperty("java.vm.version");
        String library = args[0];
        java.io.BufferedReader maps = new java.io.BufferedReader(
                new java.io.FileReader("/proc/self/maps"));
        boolean loaded = false;
        try {
            String line;
            while ((line = maps.readLine()) != null) {
                if (line.endsWith("/" + library)) loaded = true;
            }
        } finally {
            maps.close();
        }
        if (!loaded) throw new IllegalStateException("Missing " + library);
        int count = 0;
        for (int i = 0; i < 2048; ++i) count += Integer.bitCount(i);
        if (count != 11264) throw new AssertionError(count);
        System.out.println("PASS " + library + " VM " + version);
    }
}
