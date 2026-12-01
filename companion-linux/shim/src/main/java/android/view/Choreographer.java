package android.view;

import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;

import java.util.ArrayList;
import java.util.List;

/**
 * android.view.Choreographer: frame callbacks run together at the next frame. Frames come every frameDelay (the display's
 * refresh, 16.67 ms at 60 Hz) or, under robolectric-compat, 1 ms after a callback is posted, as Robolectric's paused
 * Choreographer. Animation callbacks run before traversals (the view root's measure/layout/draw).
 */
public final class Choreographer {
    public interface FrameCallback { void doFrame(long frameTimeNanos); }

    public static final int CALLBACK_INPUT = 0, CALLBACK_ANIMATION = 1, CALLBACK_INSETS_ANIMATION = 2, CALLBACK_TRAVERSAL = 3, CALLBACK_COMMIT = 4;

    private static final ThreadLocal<Choreographer> instances = new ThreadLocal<>();
    private static volatile long frameDelayNanos = 16_666_667L;
    private static volatile boolean aligned = true;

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
    public static void resetForTest() { instances.remove(); }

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
            if (aligned) {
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
