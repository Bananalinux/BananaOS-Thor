package android.shim;

/**
 * The time SystemClock reports. Real time by default; a test (robolectric-compat) switches to a manual clock that only
 * ShadowSystemClock.advanceBy moves, as Robolectric's paused looper mode does (uptime starts at 100 ms there).
 */
public final class Clock {
    private Clock() {}

    private static final long START_NANOS = System.nanoTime();
    private static volatile boolean manual;
    private static volatile long manualUptimeNanos;
    private static volatile long manualElapsedOffset;

    public static boolean isManual() { return manual; }

    public static synchronized void useManual(long startUptimeMillis) {
        manual = true;
        manualUptimeNanos = startUptimeMillis * 1_000_000L;
        manualElapsedOffset = 0;
    }

    public static synchronized void useReal() { manual = false; }

    /** told after each manual advance (Robolectric's ShadowPausedSystemClock listeners: the paused vsync) */
    private static final java.util.List<Runnable> listeners = new java.util.concurrent.CopyOnWriteArrayList<>();
    public static void addListener(Runnable r) { listeners.add(r); }

    public static void advanceNanos(long nanos) {
        synchronized (Clock.class) {
            if (!manual) throw new IllegalStateException("the clock is real");
            manualUptimeNanos += nanos;
        }
        for (Runnable r : listeners) r.run();
    }

    public static long uptimeNanos() { return manual ? manualUptimeNanos : System.nanoTime() - START_NANOS + 100_000_000L; }
    public static long uptimeMillis() { return uptimeNanos() / 1_000_000L; }
    public static long elapsedRealtimeNanos() { return uptimeNanos() + manualElapsedOffset; }
}
