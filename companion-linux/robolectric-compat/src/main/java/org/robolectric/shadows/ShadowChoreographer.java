package org.robolectric.shadows;

import android.view.Choreographer;

import java.time.Duration;

public class ShadowChoreographer {
    private static boolean paused = true;
    public static Duration getFrameDelay() { return Duration.ofMillis(Choreographer.getFrameDelay()); }
    public static void setFrameDelay(Duration d) { Choreographer.setFrameDelay(d.toNanos(), false); }
    public static boolean isPaused() { return paused; }
    /** unpaused: frames follow the frame delay as on a device (the shim's Choreographer always does in tests) */
    public static void setPaused(boolean p) { paused = p; }
}
