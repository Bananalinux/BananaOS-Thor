package android.animation;

import java.util.ArrayList;

public abstract class Animator implements Cloneable {
    public static final long DURATION_INFINITE = -1;

    public interface AnimatorListener {
        default void onAnimationStart(Animator animation, boolean isReverse) { onAnimationStart(animation); }
        void onAnimationStart(Animator animation);
        default void onAnimationEnd(Animator animation, boolean isReverse) { onAnimationEnd(animation); }
        void onAnimationEnd(Animator animation);
        void onAnimationCancel(Animator animation);
        void onAnimationRepeat(Animator animation);
    }
    public interface AnimatorPauseListener { void onAnimationPause(Animator animation); void onAnimationResume(Animator animation); }

    ArrayList<AnimatorListener> mListeners;

    public Animator() {}

    public void start() {}
    public void cancel() {}
    public void end() {}
    public void pause() {}
    public void resume() {}
    public boolean isPaused() { return false; }
    public long getStartDelay() { return 0; }
    public void setStartDelay(long startDelay) {}
    public abstract Animator setDuration(long duration);
    public abstract long getDuration();
    public long getTotalDuration() { return getStartDelay() + getDuration(); }
    public abstract void setInterpolator(TimeInterpolator value);
    public TimeInterpolator getInterpolator() { return null; }
    public abstract boolean isRunning();
    public boolean isStarted() { return isRunning(); }
    public void addListener(AnimatorListener listener) { if (mListeners == null) mListeners = new ArrayList<>(); mListeners.add(listener); }
    public void removeListener(AnimatorListener listener) { if (mListeners != null) mListeners.remove(listener); }
    public ArrayList<AnimatorListener> getListeners() { return mListeners; }
    public void removeAllListeners() { if (mListeners != null) mListeners.clear(); }
    public void addPauseListener(AnimatorPauseListener listener) {}
    public void setTarget(Object target) {}
    public void setupStartValues() {}
    public void setupEndValues() {}
    @Override public Animator clone() { try { Animator a = (Animator) super.clone(); if (mListeners != null) a.mListeners = new ArrayList<>(mListeners); return a; } catch (CloneNotSupportedException e) { throw new AssertionError(); } }

    ArrayList<AnimatorListener> listenersCopy() { return mListeners == null ? new ArrayList<>() : new ArrayList<>(mListeners); }
}
