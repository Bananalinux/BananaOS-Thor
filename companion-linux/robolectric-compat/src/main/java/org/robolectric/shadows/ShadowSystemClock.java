package org.robolectric.shadows;

import android.shim.Clock;

import java.time.Duration;

public class ShadowSystemClock {
    public static void advanceBy(Duration duration) { Clock.advanceNanos(duration.toNanos()); }
    public static void advanceBy(long time, java.util.concurrent.TimeUnit unit) { Clock.advanceNanos(unit.toNanos(time)); }
}
