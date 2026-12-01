package android.view;

import android.animation.Animator;
import android.animation.TimeInterpolator;
import android.animation.ValueAnimator;

import java.util.LinkedHashMap;
import java.util.Map;

/** View.animate(): properties gathered until the next animation frame (AOSP posts its starter), then one ValueAnimator. */
public class ViewPropertyAnimator {
    private enum P { TX, TY, TZ, SX, SY, ROT, ALPHA, X, Y }
    private final View view;
    private final Map<P, Float> pending = new LinkedHashMap<>();
    private long duration = -1, startDelay;
    private TimeInterpolator interpolator;
    private Animator.AnimatorListener listener;
    private ValueAnimator.AnimatorUpdateListener updateListener;
    private Runnable endAction, startAction;
    private ValueAnimator running;
    private final Runnable starter = this::startAnimation;
    private boolean starterPosted;

    ViewPropertyAnimator(View view) { this.view = view; }

    public ViewPropertyAnimator setDuration(long d) { if (d < 0) throw new IllegalArgumentException(); duration = d; return this; }
    public long getDuration() { return duration >= 0 ? duration : new ValueAnimator().getDuration(); }
    public ViewPropertyAnimator setStartDelay(long d) { startDelay = d; return this; }
    public long getStartDelay() { return startDelay; }
    public ViewPropertyAnimator setInterpolator(TimeInterpolator i) { interpolator = i; return this; }
    public TimeInterpolator getInterpolator() { return interpolator != null ? interpolator : new ValueAnimator().getInterpolator(); }
    public ViewPropertyAnimator setListener(Animator.AnimatorListener l) { listener = l; return this; }
    public ViewPropertyAnimator setUpdateListener(ValueAnimator.AnimatorUpdateListener l) { updateListener = l; return this; }
    public ViewPropertyAnimator withEndAction(Runnable r) { endAction = r; return this; }
    public ViewPropertyAnimator withStartAction(Runnable r) { startAction = r; return this; }
    public ViewPropertyAnimator withLayer() { return this; }

    private ViewPropertyAnimator to(P p, float v) { pending.put(p, v); schedule(); return this; }
    private ViewPropertyAnimator by(P p, float d) { pending.put(p, get(p) + d); schedule(); return this; }
    public ViewPropertyAnimator alpha(float v) { return to(P.ALPHA, v); }
    public ViewPropertyAnimator alphaBy(float v) { return by(P.ALPHA, v); }
    public ViewPropertyAnimator translationX(float v) { return to(P.TX, v); }
    public ViewPropertyAnimator translationY(float v) { return to(P.TY, v); }
    public ViewPropertyAnimator translationZ(float v) { return to(P.TZ, v); }
    public ViewPropertyAnimator translationXBy(float v) { return by(P.TX, v); }
    public ViewPropertyAnimator translationYBy(float v) { return by(P.TY, v); }
    public ViewPropertyAnimator scaleX(float v) { return to(P.SX, v); }
    public ViewPropertyAnimator scaleY(float v) { return to(P.SY, v); }
    public ViewPropertyAnimator rotation(float v) { return to(P.ROT, v); }
    public ViewPropertyAnimator x(float v) { return to(P.X, v); }
    public ViewPropertyAnimator y(float v) { return to(P.Y, v); }

    private float get(P p) {
        return switch (p) { case TX -> view.getTranslationX(); case TY -> view.getTranslationY(); case TZ -> view.getTranslationZ(); case SX -> view.getScaleX();
            case SY -> view.getScaleY(); case ROT -> view.getRotation(); case ALPHA -> view.getAlpha(); case X -> view.getX(); case Y -> view.getY(); };
    }
    private void set(P p, float v) {
        switch (p) { case TX -> view.setTranslationX(v); case TY -> view.setTranslationY(v); case TZ -> view.setTranslationZ(v); case SX -> view.setScaleX(v);
            case SY -> view.setScaleY(v); case ROT -> view.setRotation(v); case ALPHA -> view.setAlpha(v); case X -> view.setX(v); case Y -> view.setY(v); }
    }

    private void schedule() {
        if (starterPosted) return;
        starterPosted = true;
        view.removeCallbacks(starter);
        view.postOnAnimation(starter);
    }

    public void start() { view.removeCallbacks(starter); startAnimation(); }

    public void cancel() {
        view.removeCallbacks(starter);
        starterPosted = false;
        pending.clear();
        if (running != null) { ValueAnimator r = running; running = null; r.cancel(); }
    }

    private void startAnimation() {
        starterPosted = false;
        if (pending.isEmpty()) return;
        if (running != null) { ValueAnimator r = running; running = null; r.cancel(); }
        Map<P, float[]> props = new LinkedHashMap<>();
        for (Map.Entry<P, Float> e : pending.entrySet()) props.put(e.getKey(), new float[]{get(e.getKey()), e.getValue()});
        pending.clear();
        ValueAnimator a = ValueAnimator.ofFloat(1.0f);
        if (duration >= 0) a.setDuration(duration);
        if (interpolator != null) a.setInterpolator(interpolator);
        a.setStartDelay(startDelay);
        Animator.AnimatorListener l = listener;
        ValueAnimator.AnimatorUpdateListener ul = updateListener;
        Runnable end = endAction, st = startAction;
        endAction = null; startAction = null;
        a.addUpdateListener(an -> {
            float f = an.getAnimatedFraction();
            float interp = f;
            for (Map.Entry<P, float[]> e : props.entrySet()) set(e.getKey(), e.getValue()[0] + (e.getValue()[1] - e.getValue()[0]) * interp);
            if (ul != null) ul.onAnimationUpdate(an);
        });
        a.addListener(new Animator.AnimatorListener() {
            @Override public void onAnimationStart(Animator an) { if (st != null) st.run(); if (l != null) l.onAnimationStart(an); }
            @Override public void onAnimationEnd(Animator an) { if (running == a) running = null; if (l != null) l.onAnimationEnd(an); if (end != null) end.run(); }
            @Override public void onAnimationCancel(Animator an) { if (l != null) l.onAnimationCancel(an); }
            @Override public void onAnimationRepeat(Animator an) { if (l != null) l.onAnimationRepeat(an); }
        });
        running = a;
        a.start();
    }
}
