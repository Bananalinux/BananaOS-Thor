package android.view;

import java.util.ArrayDeque;
import java.util.Deque;

/** VelocityTracker: least-squares-free estimate from the last 100 ms of samples (enough for flings). */
public final class VelocityTracker {
    private final Deque<float[]> samples = new ArrayDeque<>();
    private float vx, vy;
    private VelocityTracker() {}
    public static VelocityTracker obtain() { return new VelocityTracker(); }
    public void recycle() { samples.clear(); }
    public void clear() { samples.clear(); vx = vy = 0; }
    public void addMovement(MotionEvent ev) {
        if (ev.getActionMasked() == MotionEvent.ACTION_DOWN) samples.clear();
        samples.addLast(new float[]{ev.getEventTime(), ev.getRawX(), ev.getRawY()});
        while (samples.size() > 1 && ev.getEventTime() - samples.peekFirst()[0] > 100) samples.removeFirst();
    }
    public void computeCurrentVelocity(int units) { computeCurrentVelocity(units, Float.MAX_VALUE); }
    public void computeCurrentVelocity(int units, float maxVelocity) {
        if (samples.size() < 2) { vx = vy = 0; return; }
        float[] a = samples.peekFirst(), b = samples.peekLast();
        float dt = b[0] - a[0];
        if (dt <= 0) { vx = vy = 0; return; }
        vx = Math.max(-maxVelocity, Math.min(maxVelocity, (b[1] - a[1]) / dt * units));
        vy = Math.max(-maxVelocity, Math.min(maxVelocity, (b[2] - a[2]) / dt * units));
    }
    public float getXVelocity() { return vx; }
    public float getYVelocity() { return vy; }
    public float getXVelocity(int id) { return vx; }
    public float getYVelocity(int id) { return vy; }
}
