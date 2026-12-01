package android.os;

import android.shim.Clock;

public final class SystemClock {
    private SystemClock() {}
    public static long uptimeMillis() { return Clock.uptimeMillis(); }
    public static long uptimeNanos() { return Clock.uptimeNanos(); }
    public static long elapsedRealtime() { return Clock.elapsedRealtimeNanos() / 1_000_000L; }
    public static long elapsedRealtimeNanos() { return Clock.elapsedRealtimeNanos(); }
    public static long currentThreadTimeMillis() { return uptimeMillis(); }
    public static long currentTimeMillis() { return System.currentTimeMillis(); }
    public static void sleep(long ms) {
        if (Clock.isManual()) { Clock.advanceNanos(ms * 1_000_000L); return; }
        try { Thread.sleep(ms); } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
    }
    public static boolean setCurrentTimeMillis(long millis) { return false; }
}
