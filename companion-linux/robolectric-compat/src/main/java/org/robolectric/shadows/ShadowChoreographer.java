package org.robolectric.shadows;

import android.view.Choreographer;

import java.time.Duration;

public class ShadowChoreographer {
    private static boolean paused = false;   // Robolectric's default
    public static Duration getFrameDelay() { return Duration.ofMillis(Choreographer.getFrameDelay()); }
    public static void setFrameDelay(Duration d) { Choreographer.setFrameDelay(d.toNanos(), false); }
    public static boolean isPaused() { return paused; }
    /** Robolectric 4.14's vsync: unpaused, a scheduled frame moves the clock on by the delay and comes at once; paused, it waits */
    public static void setPaused(boolean p) { paused = p; Choreographer.setTestVsync(p); }
    /** each test starts as Robolectric's do: unpaused, 1 ms */
    public static void reset() {
        setPaused(false); Choreographer.setFrameDelay(1_000_000L, false);
        android.animation.ValueAnimator.robolectricRepeats = true;   // ShadowValueAnimator: INFINITE repeats once
        android.animation.ValueAnimator.setDurationScale(1f);
    }
}
