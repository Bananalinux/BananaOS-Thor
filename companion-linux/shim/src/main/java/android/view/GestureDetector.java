package android.view;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.os.Message;

/** android.view.GestureDetector as AOSP's: show press, single tap up / confirmed, double tap, long press, scroll past the slop, fling. */
public class GestureDetector {
    public interface OnGestureListener {
        boolean onDown(MotionEvent e);
        void onShowPress(MotionEvent e);
        boolean onSingleTapUp(MotionEvent e);
        boolean onScroll(MotionEvent e1, MotionEvent e2, float distanceX, float distanceY);
        void onLongPress(MotionEvent e);
        boolean onFling(MotionEvent e1, MotionEvent e2, float velocityX, float velocityY);
    }
    public interface OnDoubleTapListener {
        boolean onSingleTapConfirmed(MotionEvent e);
        boolean onDoubleTap(MotionEvent e);
        boolean onDoubleTapEvent(MotionEvent e);
    }
    public interface OnContextClickListener { boolean onContextClick(MotionEvent e); }
    public static class SimpleOnGestureListener implements OnGestureListener, OnDoubleTapListener, OnContextClickListener {
        public SimpleOnGestureListener() {}
        public boolean onSingleTapUp(MotionEvent e) { return false; }
        public void onLongPress(MotionEvent e) {}
        public boolean onScroll(MotionEvent e1, MotionEvent e2, float distanceX, float distanceY) { return false; }
        public boolean onFling(MotionEvent e1, MotionEvent e2, float velocityX, float velocityY) { return false; }
        public void onShowPress(MotionEvent e) {}
        public boolean onDown(MotionEvent e) { return false; }
        public boolean onDoubleTap(MotionEvent e) { return false; }
        public boolean onDoubleTapEvent(MotionEvent e) { return false; }
        public boolean onSingleTapConfirmed(MotionEvent e) { return false; }
        public boolean onContextClick(MotionEvent e) { return false; }
    }

    private static final int SHOW_PRESS = 1, LONG_PRESS = 2, TAP = 3;
    private final int touchSlopSquare, doubleTapTouchSlopSquare, doubleTapSlopSquare, minFling, maxFling;
    private final OnGestureListener listener;
    private OnDoubleTapListener doubleTapListener;
    private final Handler handler;
    private boolean stillDown, deferConfirmSingleTap, inLongPress, alwaysInTapRegion, alwaysInBiggerTapRegion, ignoreNextUpEvent, isDoubleTapping, longpressEnabled = true;
    private MotionEvent currentDownEvent, currentMotionEvent, previousUpEvent;
    private float lastFocusX, lastFocusY, downFocusX, downFocusY;
    private VelocityTracker velocityTracker;

    public GestureDetector(OnGestureListener listener) { this(null, listener, null); }
    public GestureDetector(Context context, OnGestureListener listener) { this(context, listener, null); }
    public GestureDetector(Context context, OnGestureListener listener, Handler h) {
        this.listener = listener;
        if (listener instanceof OnDoubleTapListener d) doubleTapListener = d;
        Looper looper = h != null ? h.getLooper() : Looper.myLooper() != null ? Looper.myLooper() : Looper.getMainLooper();
        handler = new Handler(looper) {
            @Override public void handleMessage(Message msg) {
                switch (msg.what) {
                    case SHOW_PRESS: GestureDetector.this.listener.onShowPress(currentDownEvent); break;
                    case LONG_PRESS: dispatchLongPress(); break;
                    case TAP:
                        if (doubleTapListener != null) { if (!stillDown) doubleTapListener.onSingleTapConfirmed(currentDownEvent); else deferConfirmSingleTap = true; }
                        break;
                    default: break;
                }
            }
        };
        ViewConfiguration c = context == null ? new ViewConfiguration() : ViewConfiguration.get(context);
        int touchSlop = c.getScaledTouchSlop(), doubleTapTouchSlop = touchSlop, doubleTapSlop = c.getScaledDoubleTapSlop();
        touchSlopSquare = touchSlop * touchSlop;
        doubleTapTouchSlopSquare = doubleTapTouchSlop * doubleTapTouchSlop;
        doubleTapSlopSquare = doubleTapSlop * doubleTapSlop;
        minFling = c.getScaledMinimumFlingVelocity();
        maxFling = c.getScaledMaximumFlingVelocity();
    }

    public void setOnDoubleTapListener(OnDoubleTapListener l) { doubleTapListener = l; }
    public void setIsLongpressEnabled(boolean enabled) { longpressEnabled = enabled; }
    public boolean isLongpressEnabled() { return longpressEnabled; }
    public void setContextClickListener(OnContextClickListener l) {}

    public boolean onTouchEvent(MotionEvent ev) {
        int action = ev.getAction();
        if (currentMotionEvent != null) currentMotionEvent.recycle();
        currentMotionEvent = MotionEvent.obtain(ev);
        if (velocityTracker == null) velocityTracker = VelocityTracker.obtain();
        velocityTracker.addMovement(ev);
        boolean pointerUp = (action & MotionEvent.ACTION_MASK) == MotionEvent.ACTION_POINTER_UP;
        int skipIndex = pointerUp ? ev.getActionIndex() : -1;
        float sumX = 0, sumY = 0;
        int count = ev.getPointerCount();
        for (int i = 0; i < count; i++) { if (skipIndex == i) continue; sumX += ev.getX(i); sumY += ev.getY(i); }
        int div = pointerUp ? count - 1 : count;
        float focusX = sumX / div, focusY = sumY / div;
        boolean handled = false;
        switch (action & MotionEvent.ACTION_MASK) {
            case MotionEvent.ACTION_POINTER_DOWN:
                downFocusX = lastFocusX = focusX; downFocusY = lastFocusY = focusY;
                cancelTaps();
                break;
            case MotionEvent.ACTION_POINTER_UP:
                downFocusX = lastFocusX = focusX; downFocusY = lastFocusY = focusY;
                break;
            case MotionEvent.ACTION_DOWN:
                if (doubleTapListener != null) {
                    boolean hadTapMessage = handler.hasMessages(TAP);
                    if (hadTapMessage) handler.removeMessages(TAP);
                    if (currentDownEvent != null && previousUpEvent != null && hadTapMessage && isConsideredDoubleTap(currentDownEvent, previousUpEvent, ev)) {
                        isDoubleTapping = true;
                        handled |= doubleTapListener.onDoubleTap(currentDownEvent);
                        handled |= doubleTapListener.onDoubleTapEvent(ev);
                    } else handler.sendEmptyMessageDelayed(TAP, ViewConfiguration.getDoubleTapTimeout());
                }
                downFocusX = lastFocusX = focusX; downFocusY = lastFocusY = focusY;
                currentDownEvent = MotionEvent.obtain(ev);
                alwaysInTapRegion = true; alwaysInBiggerTapRegion = true; stillDown = true; inLongPress = false; deferConfirmSingleTap = false;
                if (longpressEnabled) { handler.removeMessages(LONG_PRESS); handler.sendEmptyMessageAtTime(LONG_PRESS, currentDownEvent.getDownTime() + ViewConfiguration.getLongPressTimeout()); }
                handler.sendEmptyMessageAtTime(SHOW_PRESS, currentDownEvent.getDownTime() + ViewConfiguration.getTapTimeout());
                handled |= listener.onDown(ev);
                break;
            case MotionEvent.ACTION_MOVE:
                if (inLongPress) break;
                float scrollX = lastFocusX - focusX, scrollY = lastFocusY - focusY;
                if (isDoubleTapping) handled |= doubleTapListener.onDoubleTapEvent(ev);
                else if (alwaysInTapRegion) {
                    int deltaX = (int) (focusX - downFocusX), deltaY = (int) (focusY - downFocusY);
                    int distance = deltaX * deltaX + deltaY * deltaY;
                    if (distance > touchSlopSquare) {
                        handled = listener.onScroll(currentDownEvent, ev, scrollX, scrollY);
                        lastFocusX = focusX; lastFocusY = focusY;
                        alwaysInTapRegion = false;
                        handler.removeMessages(TAP); handler.removeMessages(SHOW_PRESS); handler.removeMessages(LONG_PRESS);
                    }
                    if (distance > doubleTapTouchSlopSquare) alwaysInBiggerTapRegion = false;
                } else if ((Math.abs(scrollX) >= 1) || (Math.abs(scrollY) >= 1)) {
                    handled = listener.onScroll(currentDownEvent, ev, scrollX, scrollY);
                    lastFocusX = focusX; lastFocusY = focusY;
                }
                break;
            case MotionEvent.ACTION_UP:
                stillDown = false;
                MotionEvent currentUpEvent = MotionEvent.obtain(ev);
                if (isDoubleTapping) handled |= doubleTapListener.onDoubleTapEvent(ev);
                else if (inLongPress) { handler.removeMessages(TAP); inLongPress = false; }
                else if (alwaysInTapRegion && !ignoreNextUpEvent) {
                    handled = listener.onSingleTapUp(ev);
                    if (deferConfirmSingleTap && doubleTapListener != null) doubleTapListener.onSingleTapConfirmed(ev);
                } else if (!ignoreNextUpEvent) {
                    int pointerId = ev.getPointerId(0);
                    velocityTracker.computeCurrentVelocity(1000, maxFling);
                    float vy = velocityTracker.getYVelocity(pointerId), vx = velocityTracker.getXVelocity(pointerId);
                    if ((Math.abs(vy) > minFling) || (Math.abs(vx) > minFling)) handled = listener.onFling(currentDownEvent, ev, vx, vy);
                }
                previousUpEvent = currentUpEvent;
                if (velocityTracker != null) { velocityTracker.recycle(); velocityTracker = null; }
                isDoubleTapping = false; deferConfirmSingleTap = false; ignoreNextUpEvent = false;
                handler.removeMessages(SHOW_PRESS); handler.removeMessages(LONG_PRESS);
                break;
            case MotionEvent.ACTION_CANCEL:
                cancel();
                break;
            default: break;
        }
        return handled;
    }

    private void cancel() {
        handler.removeMessages(SHOW_PRESS); handler.removeMessages(LONG_PRESS); handler.removeMessages(TAP);
        if (velocityTracker != null) { velocityTracker.recycle(); velocityTracker = null; }
        isDoubleTapping = false; stillDown = false; alwaysInTapRegion = false; alwaysInBiggerTapRegion = false; deferConfirmSingleTap = false;
        if (inLongPress) inLongPress = false;
    }
    private void cancelTaps() {
        handler.removeMessages(SHOW_PRESS); handler.removeMessages(LONG_PRESS); handler.removeMessages(TAP);
        isDoubleTapping = false; alwaysInTapRegion = false; alwaysInBiggerTapRegion = false; deferConfirmSingleTap = false;
        if (inLongPress) inLongPress = false;
    }
    private boolean isConsideredDoubleTap(MotionEvent firstDown, MotionEvent firstUp, MotionEvent secondDown) {
        if (!alwaysInBiggerTapRegion) return false;
        long deltaTime = secondDown.getEventTime() - firstUp.getEventTime();
        if (deltaTime > ViewConfiguration.getDoubleTapTimeout() || deltaTime < ViewConfiguration.getDoubleTapMinTime()) return false;
        int deltaX = (int) firstDown.getX() - (int) secondDown.getX(), deltaY = (int) firstDown.getY() - (int) secondDown.getY();
        return (deltaX * deltaX + deltaY * deltaY < doubleTapSlopSquare);
    }
    private void dispatchLongPress() {
        handler.removeMessages(TAP);
        deferConfirmSingleTap = false;
        inLongPress = true;
        listener.onLongPress(currentDownEvent);
    }
}
