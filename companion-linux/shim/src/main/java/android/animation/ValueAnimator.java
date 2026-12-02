package android.animation;

import android.view.Choreographer;
import android.view.animation.AccelerateDecelerateInterpolator;

import java.util.ArrayList;

/**
 * ValueAnimator on the Choreographer, as AOSP's: start() reports start and the value at fraction 0 at once; the first frame after
 * it is the start time; each frame computes the fraction from the frame time; the end runs the last update then onAnimationEnd.
 * Float and int values (ofFloat / ofInt / ofArgb); default 300 ms with AccelerateDecelerateInterpolator.
 */
public class ValueAnimator extends Animator {
    public static final int RESTART = 1, REVERSE = 2, INFINITE = -1;

    public interface AnimatorUpdateListener { void onAnimationUpdate(ValueAnimator animation); }

    private static float sDurationScale = 1.0f;
    private static final TimeInterpolator DEFAULT = new AccelerateDecelerateInterpolator();

    private float[] floatValues;
    private int[] intValues;
    private boolean argb;
    private long duration = 300, startDelay;
    private TimeInterpolator interpolator = DEFAULT;
    private int repeatCount, repeatMode = RESTART;
    private final ArrayList<AnimatorUpdateListener> updateListeners = new ArrayList<>();
    private boolean running, started;
    private long startTimeNanos = -1;
    private float fraction, seekFraction = -1;
    private Object animatedValue;
    private int iteration;
    private final Choreographer.FrameCallback frame = this::doFrame;

    public ValueAnimator() {}

    public static ValueAnimator ofFloat(float... values) { ValueAnimator a = new ValueAnimator(); a.setFloatValues(values); return a; }
    public static ValueAnimator ofInt(int... values) { ValueAnimator a = new ValueAnimator(); a.setIntValues(values); return a; }
    public static ValueAnimator ofArgb(int... values) { ValueAnimator a = ofInt(values); a.argb = true; return a; }
    public void setFloatValues(float... values) { floatValues = values.clone(); intValues = null; }
    public void setIntValues(int... values) { intValues = values.clone(); floatValues = null; }

    public static float getDurationScale() { return sDurationScale; }
    public static void setDurationScale(float scale) { sDurationScale = scale; }
    public static boolean areAnimatorsEnabled() { return sDurationScale != 0f; }

    @Override public ValueAnimator setDuration(long duration) { if (duration < 0) throw new IllegalArgumentException("Animators cannot have negative duration: " + duration); this.duration = duration; return this; }
    @Override public long getDuration() { return duration; }
    @Override public long getStartDelay() { return startDelay; }
    @Override public void setStartDelay(long d) { startDelay = Math.max(0, d); }
    @Override public void setInterpolator(TimeInterpolator value) { interpolator = value == null ? new android.view.animation.LinearInterpolator() : value; }
    @Override public TimeInterpolator getInterpolator() { return interpolator; }
    /** robolectric-compat: Robolectric's ShadowValueAnimator, which repeats an INFINITE animator once (an idle would never end) */
    public static volatile boolean robolectricRepeats;
    public void setRepeatCount(int value) { repeatCount = robolectricRepeats && value == INFINITE ? 1 : value; }
    public int getRepeatCount() { return repeatCount; }
    public void setRepeatMode(int value) { repeatMode = value; }
    public int getRepeatMode() { return repeatMode; }
    public void addUpdateListener(AnimatorUpdateListener listener) { updateListeners.add(listener); }
    public void removeUpdateListener(AnimatorUpdateListener listener) { updateListeners.remove(listener); }
    public void removeAllUpdateListeners() { updateListeners.clear(); }
    @Override public boolean isRunning() { return running; }
    @Override public boolean isStarted() { return started; }
    public float getAnimatedFraction() { return fraction; }
    public Object getAnimatedValue() { return animatedValue; }
    public long getCurrentPlayTime() { return startTimeNanos < 0 ? 0 : (Choreographer.getInstance().getFrameTimeNanos() - startTimeNanos) / 1_000_000L; }
    public void setCurrentPlayTime(long playTime) { setCurrentFraction(duration > 0 ? playTime / (float) scaledDuration() : 1f); }
    private long scaledDuration() { return (long) (duration * sDurationScale); }

    public void setCurrentFraction(float f) {
        if (f < 0) f = 0;
        seekFraction = f;
        if (running && startTimeNanos >= 0) startTimeNanos = android.os.SystemClock.uptimeNanos() - (long) (f * scaledDuration() * 1_000_000L);
        animateValue(f >= 1f && repeatCount == 0 ? 1f : f % 1f == 0 && f > 0 ? 1f : f % 1f);
    }

    void animateValue(float rawFraction) {
        fraction = interpolator.getInterpolation(rawFraction);
        if (floatValues != null) animatedValue = interp(floatValues, fraction);
        else if (intValues != null) animatedValue = argb ? argbInterp(intValues, fraction) : (int) Math.round(interp(toFloats(intValues), fraction));
        for (AnimatorUpdateListener l : new ArrayList<>(updateListeners)) l.onAnimationUpdate(this);
    }

    private static float[] toFloats(int[] v) { float[] f = new float[v.length]; for (int i = 0; i < v.length; i++) f[i] = v[i]; return f; }
    private static float interp(float[] v, float f) {
        if (v.length == 1) return v[0] * f;
        if (f <= 0f) return v[0] + (v[1] - v[0]) * f;
        if (f >= 1f) return v[v.length - 2] + (v[v.length - 1] - v[v.length - 2]) * (1f + (f - 1f) * (v.length - 1));
        float pos = f * (v.length - 1);
        int i = Math.min((int) pos, v.length - 2);
        float local = pos - i;
        return v[i] + (v[i + 1] - v[i]) * local;
    }
    private static int argbInterp(int[] v, float f) {
        if (v.length == 1) return v[0];
        float pos = Math.max(0f, Math.min(1f, f)) * (v.length - 1);
        int i = Math.min((int) pos, v.length - 2);
        float t = pos - i;
        int s = v[i], e = v[i + 1];
        int a = (int) ((s >>> 24) + ((e >>> 24) - (s >>> 24)) * t);
        int r = (int) (((s >> 16) & 0xFF) + (((e >> 16) & 0xFF) - ((s >> 16) & 0xFF)) * t);
        int g = (int) (((s >> 8) & 0xFF) + (((e >> 8) & 0xFF) - ((s >> 8) & 0xFF)) * t);
        int b = (int) ((s & 0xFF) + ((e & 0xFF) - (s & 0xFF)) * t);
        return (a << 24) | (r << 16) | (g << 8) | b;
    }

    @Override public void start() {
        if (started) cancelSilently();
        started = true; running = startDelay == 0; startTimeNanos = -1; iteration = 0;
        Choreographer.getInstance().postFrameCallbackDelayed(frame, startDelay);
        for (AnimatorListener l : listenersCopy()) l.onAnimationStart(this, false);
        float f = seekFraction >= 0 ? seekFraction : 0f;
        if (startDelay == 0) animateValue(f);
    }

    private void cancelSilently() { Choreographer.getInstance().removeFrameCallback(frame); started = false; running = false; }

    private void doFrame(long frameTimeNanos) {
        if (!started) return;
        running = true;
        long dur = scaledDuration();
        if (startTimeNanos < 0) {
            startTimeNanos = frameTimeNanos - (seekFraction >= 0 ? (long) (seekFraction * dur * 1_000_000L) : 0);
            seekFraction = -1;
        }
        float f = dur > 0 ? (frameTimeNanos - startTimeNanos) / (dur * 1_000_000f) : 1f;
        boolean done = false;
        if (f >= 1f) {
            if (repeatCount == INFINITE || iteration < repeatCount) {
                int add = (int) f;
                iteration += add;
                startTimeNanos += (long) add * dur * 1_000_000L;
                f -= add;
                for (AnimatorListener l : listenersCopy()) l.onAnimationRepeat(this);
            } else { f = 1f; done = true; }
        }
        float out = (repeatMode == REVERSE && (iteration & 1) == 1) ? 1f - f : f;
        animateValue(out);
        if (done) endAnimation();
        else Choreographer.getInstance().postFrameCallback(frame);
    }

    private void endAnimation() {
        Choreographer.getInstance().removeFrameCallback(frame);
        started = false; running = false; startTimeNanos = -1; seekFraction = -1;
        for (AnimatorListener l : listenersCopy()) l.onAnimationEnd(this, false);
    }

    @Override public void cancel() {
        if (!started) return;
        for (AnimatorListener l : listenersCopy()) l.onAnimationCancel(this);
        endAnimation();
    }

    @Override public void end() {
        if (!started) { started = true; for (AnimatorListener l : listenersCopy()) l.onAnimationStart(this, false); }
        animateValue(repeatMode == REVERSE && ((repeatCount & 1) == 1) ? 0f : 1f);
        endAnimation();
    }

    public void reverse() { start(); }

    @Override public ValueAnimator clone() {
        ValueAnimator a = (ValueAnimator) super.clone();
        a.started = false; a.running = false; a.startTimeNanos = -1;
        return a;
    }
}
