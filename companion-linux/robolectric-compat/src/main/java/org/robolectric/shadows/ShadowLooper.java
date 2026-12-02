package org.robolectric.shadows;

import android.os.Looper;
import android.os.MessageQueue;
import android.os.SystemClock;
import android.shim.Clock;

import java.time.Duration;

/** Robolectric's paused looper: idle() runs what is due now (and what that posts, if due). */
public class ShadowLooper {
    private final Looper looper;
    private ShadowLooper(Looper l) { looper = l; }

    public static ShadowLooper shadowMainLooper() { return new ShadowLooper(Looper.getMainLooper()); }
    public static ShadowLooper shadowOf(Looper l) { return new ShadowLooper(l); }

    public static void idleMainLooper() { Looper.getMainLooper().runDue(); }
    public static void idleMainLooper(long time, java.util.concurrent.TimeUnit unit) { shadowMainLooper().idleFor(Duration.ofNanos(unit.toNanos(time))); }
    public static void runUiThreadTasks() { idleMainLooper(); }
    public static void runUiThreadTasksIncludingDelayedTasks() { shadowMainLooper().runToEndOfTasks(); }
    public static void runMainLooperOneTask() { Looper.getMainLooper().runOne(); }
    public static void runMainLooperToNextTask() { shadowMainLooper().runToNextTask(); }

    public void idle() { looper.runDue(); }
    public void idleIfPaused() { idle(); }
    /** advance the clock in steps to each due task until d has passed, running them */
    public void idleFor(Duration d) {
        long end = SystemClock.uptimeNanos() + d.toNanos();
        looper.runDue();
        while (true) {
            long next = looper.getQueue().nextWhen();
            if (next < 0 || next * 1_000_000L > end) break;
            long now = SystemClock.uptimeNanos();
            if (next * 1_000_000L > now) Clock.advanceNanos(next * 1_000_000L - now);
            looper.runDue();
        }
        long now = SystemClock.uptimeNanos();
        if (end > now) Clock.advanceNanos(end - now);
        looper.runDue();
    }
    public void runToEndOfTasks() {
        for (int guard = 0; guard < 100000; guard++) {
            long next = looper.getQueue().nextWhen();
            if (next < 0) return;
            long now = SystemClock.uptimeMillis();
            if (next > now) Clock.advanceNanos((next - now) * 1_000_000L);
            looper.runDue();
        }
    }
    public void runToNextTask() {
        long next = looper.getQueue().nextWhen();
        if (next < 0) return;
        long now = SystemClock.uptimeMillis();
        if (next > now) Clock.advanceNanos((next - now) * 1_000_000L);
        looper.runOne();
    }
    public boolean isIdle() { return looper.getQueue().isIdle(); }
    public Duration getNextScheduledTaskTime() { long n = looper.getQueue().nextWhen(); return n < 0 ? Duration.ZERO : Duration.ofMillis(n); }
    public Duration getLastScheduledTaskTime() { return getNextScheduledTaskTime(); }
    public MessageQueue getQueue() { return looper.getQueue(); }
}
