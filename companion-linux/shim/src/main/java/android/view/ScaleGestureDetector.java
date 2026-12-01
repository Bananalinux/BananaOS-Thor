package android.view;

import android.content.Context;
import android.os.Handler;

/** android.view.ScaleGestureDetector (AOSP's span-based scaling with the span slop; no quick scale). */
public class ScaleGestureDetector {
    public interface OnScaleGestureListener {
        boolean onScale(ScaleGestureDetector detector);
        boolean onScaleBegin(ScaleGestureDetector detector);
        void onScaleEnd(ScaleGestureDetector detector);
    }
    public static class SimpleOnScaleGestureListener implements OnScaleGestureListener {
        public SimpleOnScaleGestureListener() {}
        public boolean onScale(ScaleGestureDetector detector) { return false; }
        public boolean onScaleBegin(ScaleGestureDetector detector) { return true; }
        public void onScaleEnd(ScaleGestureDetector detector) {}
    }

    private final OnScaleGestureListener listener;
    private float focusX, focusY, currSpan, prevSpan, initialSpan, currSpanX, currSpanY, prevSpanX, prevSpanY;
    private long currTime, prevTime;
    private boolean inProgress, quickScaleEnabled;
    private final int spanSlop, minSpan;

    public ScaleGestureDetector(Context context, OnScaleGestureListener listener) { this(context, listener, null); }
    public ScaleGestureDetector(Context context, OnScaleGestureListener listener, Handler handler) {
        this.listener = listener;
        ViewConfiguration c = ViewConfiguration.get(context);
        spanSlop = c.getScaledTouchSlop() * 2;
        minSpan = 0;
    }

    public void setQuickScaleEnabled(boolean scales) { quickScaleEnabled = scales; }
    public boolean isQuickScaleEnabled() { return quickScaleEnabled; }
    public void setStylusScaleEnabled(boolean scales) {}

    public boolean onTouchEvent(MotionEvent event) {
        currTime = event.getEventTime();
        int action = event.getActionMasked();
        boolean streamComplete = action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL;
        if (action == MotionEvent.ACTION_DOWN || streamComplete) {
            if (inProgress) { listener.onScaleEnd(this); inProgress = false; initialSpan = 0; }
            if (streamComplete) return true;
        }
        boolean configChanged = action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_UP || action == MotionEvent.ACTION_POINTER_DOWN;
        boolean pointerUp = action == MotionEvent.ACTION_POINTER_UP;
        int skipIndex = pointerUp ? event.getActionIndex() : -1;
        float sumX = 0, sumY = 0;
        int count = event.getPointerCount();
        int div = pointerUp ? count - 1 : count;
        for (int i = 0; i < count; i++) { if (skipIndex == i) continue; sumX += event.getX(i); sumY += event.getY(i); }
        float fx = sumX / div, fy = sumY / div;
        float devSumX = 0, devSumY = 0;
        for (int i = 0; i < count; i++) { if (skipIndex == i) continue; devSumX += Math.abs(event.getX(i) - fx); devSumY += Math.abs(event.getY(i) - fy); }
        float devX = devSumX / div, devY = devSumY / div;
        float spanX = devX * 2, spanY = devY * 2;
        float span = (float) Math.hypot(spanX, spanY);
        boolean wasInProgress = inProgress;
        focusX = fx; focusY = fy;
        if (inProgress && (span < minSpan || configChanged)) { listener.onScaleEnd(this); inProgress = false; initialSpan = span; }
        if (configChanged) { prevSpanX = currSpanX = spanX; prevSpanY = currSpanY = spanY; initialSpan = prevSpan = currSpan = span; }
        int minSpanNow = minSpan;
        if (!inProgress && span >= minSpanNow && count >= 2 && (wasInProgress || Math.abs(span - initialSpan) > spanSlop)) {
            prevSpanX = currSpanX = spanX; prevSpanY = currSpanY = spanY; prevSpan = currSpan = span;
            prevTime = currTime;
            inProgress = listener.onScaleBegin(this);
        }
        if (action == MotionEvent.ACTION_MOVE) {
            currSpanX = spanX; currSpanY = spanY; currSpan = span;
            boolean updatePrev = true;
            if (inProgress) updatePrev = listener.onScale(this);
            if (updatePrev) { prevSpanX = currSpanX; prevSpanY = currSpanY; prevSpan = currSpan; prevTime = currTime; }
        }
        return true;
    }

    public boolean isInProgress() { return inProgress; }
    public float getFocusX() { return focusX; }
    public float getFocusY() { return focusY; }
    public float getCurrentSpan() { return currSpan; }
    public float getCurrentSpanX() { return currSpanX; }
    public float getCurrentSpanY() { return currSpanY; }
    public float getPreviousSpan() { return prevSpan; }
    public float getPreviousSpanX() { return prevSpanX; }
    public float getPreviousSpanY() { return prevSpanY; }
    public float getScaleFactor() { return prevSpan > 0 ? currSpan / prevSpan : 1; }
    public long getTimeDelta() { return currTime - prevTime; }
    public long getEventTime() { return currTime; }
}
