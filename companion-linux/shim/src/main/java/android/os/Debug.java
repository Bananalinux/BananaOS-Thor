package android.os;

import java.nio.file.Files;
import java.nio.file.Path;

/** Process memory as Android's Debug reports it, read from Linux's /proc/self/smaps_rollup (PSS) and the JVM. */
public final class Debug {
    public Debug() {}

    public static class MemoryInfo implements Parcelable {
        public int dalvikPss, nativePss, otherPss, totalSwappablePss;
        int totalPss, swap, javaHeap, nativeHeap, code, graphics;
        public MemoryInfo() {}
        public int getTotalPss() { return totalPss; }
        public int getTotalSwappedOutPss() { return swap; }
        public int getTotalPrivateDirty() { return totalPss; }
        public String getMemoryStat(String statName) {
            return switch (statName) {
                case "summary.java-heap" -> String.valueOf(javaHeap);
                case "summary.native-heap" -> String.valueOf(nativeHeap);
                case "summary.code" -> String.valueOf(code);
                case "summary.graphics" -> String.valueOf(graphics);
                case "summary.total-pss" -> String.valueOf(totalPss);
                case "summary.total-swap" -> String.valueOf(swap);
                case "summary.private-other", "summary.system", "summary.stack" -> "0";
                default -> null;
            };
        }
    }

    public static void getMemoryInfo(MemoryInfo info) {
        long pss = 0, swap = 0;
        try {
            for (String l : Files.readAllLines(Path.of("/proc/self/smaps_rollup"))) {
                if (l.startsWith("Pss:")) pss = Long.parseLong(l.replaceAll("[^0-9]", ""));
                else if (l.startsWith("SwapPss:")) swap = Long.parseLong(l.replaceAll("[^0-9]", ""));
            }
        } catch (Exception ignored) { }
        Runtime rt = Runtime.getRuntime();
        info.totalPss = (int) pss;
        info.swap = (int) swap;
        info.javaHeap = (int) ((rt.totalMemory() - rt.freeMemory()) / 1024);
        info.dalvikPss = info.javaHeap;
        info.nativeHeap = (int) Math.max(0, pss - info.javaHeap);
        info.nativePss = info.nativeHeap;
    }
    public static long getNativeHeapAllocatedSize() { MemoryInfo m = new MemoryInfo(); getMemoryInfo(m); return m.nativeHeap * 1024L; }
    public static long getNativeHeapSize() { return getNativeHeapAllocatedSize(); }
    public static long getNativeHeapFreeSize() { return 0; }
    public static long getPss() { MemoryInfo m = new MemoryInfo(); getMemoryInfo(m); return m.totalPss; }
    public static boolean isDebuggerConnected() { return false; }
    public static void dumpHprofData(String fileName) throws java.io.IOException {
        try {
            var bean = java.lang.management.ManagementFactory.newPlatformMXBeanProxy(java.lang.management.ManagementFactory.getPlatformMBeanServer(),
                "com.sun.management:type=HotSpotDiagnostic", com.sun.management.HotSpotDiagnosticMXBean.class);
            bean.dumpHeap(fileName, true);
        } catch (Exception e) { throw new java.io.IOException(e); }
    }
}
