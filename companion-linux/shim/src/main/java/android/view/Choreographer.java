package android.view;

import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;

import java.util.ArrayList;
import java.util.List;

/**
 * android.view.Choreographer: frame callbacks run together at the next frame. Frames come every frameDelay (the display's
 * refresh, 16.67 ms at 60 Hz). Under robolectric-compat the vsync is Robolectric 4.14's (ShadowDisplayEventReceiver):
 * unpaused (its default), scheduling a frame moves the manual clock on by the frame delay (1 ms) and the frame is due at
 * once; paused, a frame only sets the next vsync time (now + the delay, unless one is pending) and the vsync comes when the
 * test moves the clock past it (one vsync per pending time, its frame run by the next idle). Animation callbacks
 * run before traversals (the view root's measure/layout/draw).
 */
public final class Choreographer {
    public interface FrameCallback { void doFrame(long frameTimeNanos); }

    public static final int CALLBACK_INPUT = 0, CALLBACK_ANIMATION = 1, CALLBACK_INSETS_ANIMATION = 2, CALLBACK_TRAVERSAL = 3, CALLBACK_COMMIT = 4;

    private static final ThreadLocal<Choreographer> instances = new ThreadLocal<>();
    private static volatile long frameDelayNanos = 16_666_667L;
    private static volatile boolean aligned = true;
    /** robolectric-compat's vsync: null on a device; else whether Robolectric's ShadowChoreographer is paused */
    private static volatile Boolean testPaused;
    private static long nextVsyncMillis;   // paused: the pending vsync's time, 0 = none (guarded by Choreographer.class)
    private static final java.util.Set<Choreographer> waiting = new java.util.LinkedHashSet<>();
    static { android.shim.Clock.addListener(Choreographer::onClockAdvanced); }

    /** Robolectric's NativeDisplayEventReceiver.onClockAdvanced: the pending vsync once the clock reaches it */
    private static void onClockAdvanced() {
        java.util.List<Choreographer> due;
        synchronized (Choreographer.class) {
            if (nextVsyncMillis == 0 || SystemClock.uptimeMillis() < nextVsyncMillis) return;
            nextVsyncMillis = 0;
            due = new ArrayList<>(waiting);
            waiting.clear();
        }
        for (Choreographer c : due) c.handler.postAtTime(c.frame, SystemClock.uptimeMillis());
    }

    private final Handler handler;
    private final List<List<Object>> queues = new ArrayList<>();
    private boolean scheduled;
    private long lastFrameNanos;
    private final Runnable frame = this::doFrame;

    private Choreographer(Looper looper) {
        handler = new Handler(looper);
        for (int i = 0; i < 5; i++) queues.add(new ArrayList<>());
    }

    public static Choreographer getInstance() {
        Choreographer c = instances.get();
        if (c == null) {
            Looper l = Looper.myLooper();
            if (l == null) throw new IllegalStateException("The current thread must have a looper!");
            c = new Choreographer(l);
            instances.set(c);
        }
        return c;
    }

    /** robolectric-compat: frames 1 ms after posting (ShadowChoreographer's default), not aligned to vsync */
    public static void setFrameDelay(long nanos, boolean alignToVsync) { frameDelayNanos = nanos; aligned = alignToVsync; }
    public static long getFrameDelay() { return frameDelayNanos / 1_000_000L; }
    public static void resetForTest() { instances.remove(); synchronized (Choreographer.class) { nextVsyncMillis = 0; waiting.clear(); } }
    /** robolectric-compat: Robolectric's vsync (paused or not); null = a device's */
    public static void setTestVsync(Boolean paused) { testPaused = paused; }

    public long getFrameTimeNanos() { return lastFrameNanos; }
    public long getFrameTime() { return lastFrameNanos / 1_000_000L; }

    public void postFrameCallback(FrameCallback callback) { postFrameCallbackDelayed(callback, 0); }
    public void postFrameCallbackDelayed(FrameCallback callback, long delayMillis) {
        if (callback == null) throw new IllegalArgumentException("callback must not be null");
        if (delayMillis > 0) { handler.postDelayed(() -> post(CALLBACK_ANIMATION, callback), delayMillis); return; }
        post(CALLBACK_ANIMATION, callback);
    }
    public void removeFrameCallback(FrameCallback callback) { remove(CALLBACK_ANIMATION, callback); }

    public void postCallback(int type, Runnable action, Object token) { post(type, action); }
    public void postCallbackDelayed(int type, Runnable action, Object token, long delayMillis) {
        if (delayMillis > 0) handler.postDelayed(() -> post(type, action), delayMillis); else post(type, action);
    }
    public void removeCallbacks(int type, Runnable action, Object token) { remove(type, action); }

    private synchronized void post(int type, Object cb) {
        queues.get(type).add(cb);
        if (!scheduled) {
            scheduled = true;
            long now = SystemClock.uptimeNanos();
            long next;
            Boolean test = testPaused;
            if (test != null && !test) {
                // Robolectric unpaused: the clock moves on by the frame delay and the vsync comes now
                android.shim.Clock.advanceNanos(frameDelayNanos);
                handler.postAtTime(frame, SystemClock.uptimeMillis());
                return;
            } else if (test != null) {
                synchronized (Choreographer.class) {
                    long ms = SystemClock.uptimeMillis();
                    if (nextVsyncMillis < ms) nextVsyncMillis = ms + frameDelayNanos / 1_000_000L;
                    waiting.add(this);
                }
                return;
            } else if (aligned) {
                long base = lastFrameNanos == 0 ? now : lastFrameNanos;
                next = base + frameDelayNanos;
                while (next <= now) next += frameDelayNanos;
            } else next = now + frameDelayNanos;
            handler.postAtTime(frame, (next + 999_999L) / 1_000_000L);
        }
    }

    private synchronized void remove(int type, Object cb) { queues.get(type).remove(cb); }

    private void doFrame() {
        long now = SystemClock.uptimeNanos();
        List<List<Object>> run = new ArrayList<>();
        synchronized (this) {
            scheduled = false;
            lastFrameNanos = now;
            for (List<Object> q : queues) { run.add(new ArrayList<>(q)); q.clear(); }
        }
        for (List<Object> q : run) for (Object cb : q) {
            if (cb instanceof FrameCallback f) f.doFrame(now);
            else ((Runnable) cb).run();
        }
    }
}
