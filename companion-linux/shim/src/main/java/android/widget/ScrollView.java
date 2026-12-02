package android.widget;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Rect;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.VelocityTracker;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.ViewGroup;

/**
 * android.widget.ScrollView: one child measured with an unbounded height (or the viewport's when fillViewport), scrolled by
 * drag past the touch slop (intercepted from its children), flings, smoothScrollTo, keys, and requestChildRectangleOnScreen.
 */
public class ScrollView extends FrameLayout {
    private boolean fillViewport, smoothScrollingEnabled = true, dragging;
    private float lastY, downY;
    private int activePointerId = -1;
    private final int touchSlop;
    private VelocityTracker velocity;
    private float flingVelocity;
    private long lastFrame;
    private int animTarget = -1;

    protected ScrollView() { super(); touchSlop = 8; }
    public ScrollView(Context context) { this(context, null); }
    public ScrollView(Context context, android.util.AttributeSet attrs) {
        super(context);
        touchSlop = ViewConfiguration.get(context).getScaledTouchSlop();
        setFocusable(true);
        setDescendantFocusability(FOCUS_AFTER_DESCENDANTS);
        setWillNotDraw(false);
        setVerticalScrollBarEnabled(true);
    }

    @Override public void addView(View child) { if (getChildCount() > 0) throw new IllegalStateException("ScrollView can host only one direct child"); super.addView(child); }
    @Override public void addView(View child, int index) { if (getChildCount() > 0) throw new IllegalStateException("ScrollView can host only one direct child"); super.addView(child, index); }
    @Override public void addView(View child, ViewGroup.LayoutParams params) { if (getChildCount() > 0) throw new IllegalStateException("ScrollView can host only one direct child"); super.addView(child, params); }
    @Override public void addView(View child, int index, ViewGroup.LayoutParams params) { if (getChildCount() > 0) throw new IllegalStateException("ScrollView can host only one direct child"); super.addView(child, index, params); }

    public boolean isFillViewport() { return fillViewport; }
    public void setFillViewport(boolean fill) { if (fill != fillViewport) { fillViewport = fill; requestLayout(); } }
    public void setSmoothScrollingEnabled(boolean e) { smoothScrollingEnabled = e; }
    @Override public boolean shouldDelayChildPressedState() { return true; }

    private int scrollRange() {
        if (getChildCount() == 0) return 0;
        return Math.max(0, getChildAt(0).getHeight() - (getHeight() - getPaddingBottom() - getPaddingTop()));
    }
    @Override public boolean canScrollVertically(int direction) { return direction < 0 ? getScrollY() > 0 : getScrollY() < scrollRange(); }

    @Override protected void measureChild(View child, int parentWidthMeasureSpec, int parentHeightMeasureSpec) {
        ViewGroup.LayoutParams lp = child.getLayoutParams();
        int cw = getChildMeasureSpec(parentWidthMeasureSpec, getPaddingLeft() + getPaddingRight(), lp.width);
        int verticalPadding = getPaddingTop() + getPaddingBottom();
        int ch = MeasureSpec.makeSafeMeasureSpec(Math.max(0, MeasureSpec.getSize(parentHeightMeasureSpec) - verticalPadding), MeasureSpec.UNSPECIFIED);
        child.measure(cw, ch);
    }
    @Override protected void measureChildWithMargins(View child, int parentWidthMeasureSpec, int widthUsed, int parentHeightMeasureSpec, int heightUsed) {
        MarginLayoutParams lp = (MarginLayoutParams) child.getLayoutParams();
        int cw = getChildMeasureSpec(parentWidthMeasureSpec, getPaddingLeft() + getPaddingRight() + lp.leftMargin + lp.rightMargin + widthUsed, lp.width);
        int usedTotal = getPaddingTop() + getPaddingBottom() + lp.topMargin + lp.bottomMargin + heightUsed;
        int ch = MeasureSpec.makeSafeMeasureSpec(Math.max(0, MeasureSpec.getSize(parentHeightMeasureSpec) - usedTotal), MeasureSpec.UNSPECIFIED);
        child.measure(cw, ch);
    }

    @Override protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        super.onMeasure(widthMeasureSpec, heightMeasureSpec);
        if (!fillViewport) return;
        if (MeasureSpec.getMode(heightMeasureSpec) == MeasureSpec.UNSPECIFIED) return;
        if (getChildCount() > 0) {
            View child = getChildAt(0);
            FrameLayout.LayoutParams lp = (FrameLayout.LayoutParams) child.getLayoutParams();
            int desiredHeight = getMeasuredHeight() - getPaddingTop() - getPaddingBottom() - lp.topMargin - lp.bottomMargin;
            if (child.getMeasuredHeight() < desiredHeight) {
                int cw = getChildMeasureSpec(widthMeasureSpec, getPaddingLeft() + getPaddingRight() + lp.leftMargin + lp.rightMargin, lp.width);
                child.measure(cw, MeasureSpec.makeMeasureSpec(desiredHeight, MeasureSpec.EXACTLY));
            }
        }
    }

    @Override protected void onLayout(boolean changed, int l, int t, int r, int b) {
        super.onLayout(changed, l, t, r, b);
        scrollTo(getScrollX(), getScrollY());
    }

    @Override public void scrollTo(int x, int y) {
        if (getChildCount() > 0) {
            View child = getChildAt(0);
            x = clamp(x, getWidth() - getPaddingRight() - getPaddingLeft(), child.getWidth());
            y = clamp(y, getHeight() - getPaddingBottom() - getPaddingTop(), child.getHeight());
            if (x != getScrollX() || y != getScrollY()) super.scrollTo(x, y);
        }
    }
    private static int clamp(int n, int my, int child) {
        if (my >= child || n < 0) return 0;
        if ((my + n) > child) return child - my;
        return n;
    }
    public final void smoothScrollBy(int dx, int dy) { smoothScrollTo(getScrollX() + dx, getScrollY() + dy); }
    public final void smoothScrollTo(int x, int y) {
        if (!smoothScrollingEnabled || !isAttachedToWindow()) { scrollTo(x, y); return; }
        animTarget = Math.max(0, Math.min(y, scrollRange()));
        lastFrame = android.os.SystemClock.uptimeMillis();
        postOnAnimation(this::animStep);
    }
    private void animStep() {
        if (animTarget < 0) return;
        int cur = getScrollY();
        int step = (int) Math.ceil(Math.abs(animTarget - cur) * 0.35);
        int next = cur + Integer.signum(animTarget - cur) * Math.max(1, step);
        if (Math.abs(animTarget - next) <= 1) { scrollTo(getScrollX(), animTarget); animTarget = -1; return; }
        scrollTo(getScrollX(), next);
        postOnAnimation(this::animStep);
    }
    public boolean fullScroll(int direction) { scrollTo(getScrollX(), direction == FOCUS_UP ? 0 : scrollRange()); return true; }
    public boolean pageScroll(int direction) { int h = getHeight(); scrollTo(getScrollX(), getScrollY() + (direction == FOCUS_UP ? -h : h)); return true; }
    public boolean arrowScroll(int direction) { int d = Math.max(1, getHeight() / 10); scrollTo(getScrollX(), getScrollY() + (direction == FOCUS_UP ? -d : d)); return true; }
    public void fling(int velocityY) { flingVelocity = velocityY; lastFrame = android.os.SystemClock.uptimeMillis(); postOnAnimation(this::flingStep); }
    private void flingStep() {
        if (flingVelocity == 0) return;
        long now = android.os.SystemClock.uptimeMillis();
        float dt = Math.max(1, now - lastFrame) / 1000f;
        lastFrame = now;
        int before = getScrollY();
        scrollTo(getScrollX(), before + Math.round(flingVelocity * dt));
        flingVelocity *= (float) Math.pow(0.05, dt);
        if (Math.abs(flingVelocity) < 20 || getScrollY() == before) { flingVelocity = 0; return; }
        postOnAnimation(this::flingStep);
    }

    @Override public boolean requestChildRectangleOnScreen(View child, Rect rectangle, boolean immediate) {
        rectangle.offset(child.getLeft() - child.getScrollX(), child.getTop() - child.getScrollY());
        int height = getHeight(), screenTop = getScrollY(), screenBottom = screenTop + height;
        int delta = 0;
        if (rectangle.bottom > screenBottom && rectangle.top > screenTop) delta = Math.min(rectangle.height() > height ? rectangle.top - screenTop : rectangle.bottom - screenBottom, scrollRange() - screenTop);
        else if (rectangle.top < screenTop && rectangle.bottom < screenBottom) delta = Math.max(rectangle.height() > height ? -(screenBottom - rectangle.bottom) : -(screenTop - rectangle.top), -getScrollY());
        if (delta != 0) { if (immediate) scrollBy(0, delta); else smoothScrollBy(0, delta); return true; }
        return false;
    }
    @Override public void requestDisallowInterceptTouchEvent(boolean disallowIntercept) { super.requestDisallowInterceptTouchEvent(disallowIntercept); }
    @Override public void requestLayout() { super.requestLayout(); }

    @Override public boolean onInterceptTouchEvent(MotionEvent ev) {
        switch (ev.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                activePointerId = ev.getPointerId(0);
                downY = lastY = ev.getY();
                dragging = flingVelocity != 0;
                flingVelocity = 0; animTarget = -1;
                return dragging;
            case MotionEvent.ACTION_MOVE: {
                int i = ev.findPointerIndex(activePointerId);
                if (i < 0) return false;
                float y = ev.getY(i);
                if (Math.abs(y - downY) > touchSlop && scrollRange() > 0) { dragging = true; lastY = y; if (getParent() != null) getParent().requestDisallowInterceptTouchEvent(true); return true; }
                return false;
            }
            default:
                if (ev.getActionMasked() == MotionEvent.ACTION_UP || ev.getActionMasked() == MotionEvent.ACTION_CANCEL) dragging = false;
                return false;
        }
    }

    @Override public boolean onTouchEvent(MotionEvent ev) {
        if (velocity == null) velocity = VelocityTracker.obtain();
        velocity.addMovement(ev);
        switch (ev.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                if (getChildCount() == 0) return false;
                activePointerId = ev.getPointerId(0);
                downY = lastY = ev.getY();
                flingVelocity = 0;
                return true;
            case MotionEvent.ACTION_MOVE: {
                int i = ev.findPointerIndex(activePointerId);
                if (i < 0) return true;
                float y = ev.getY(i);
                if (!dragging && Math.abs(y - downY) > touchSlop) { dragging = true; lastY = y; if (getParent() != null) getParent().requestDisallowInterceptTouchEvent(true); }
                if (dragging) { int dy = (int) (lastY - y); scrollTo(getScrollX(), getScrollY() + dy); lastY = y; }
                return true;
            }
            case MotionEvent.ACTION_UP:
                if (dragging) {
                    velocity.computeCurrentVelocity(1000, ViewConfiguration.get(getContext()).getScaledMaximumFlingVelocity());
                    float v = -velocity.getYVelocity();
                    if (Math.abs(v) > ViewConfiguration.get(getContext()).getScaledMinimumFlingVelocity()) fling((int) v);
                }
                dragging = false;
                velocity.recycle(); velocity = null;
                return true;
            case MotionEvent.ACTION_CANCEL:
                dragging = false;
                if (velocity != null) { velocity.recycle(); velocity = null; }
                return true;
            default:
                return true;
        }
    }

    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        if (super.dispatchKeyEvent(event)) return true;
        if (event.getAction() != KeyEvent.ACTION_DOWN) return false;
        switch (event.getKeyCode()) {
            case KeyEvent.KEYCODE_DPAD_UP: return arrowScroll(FOCUS_UP);
            case KeyEvent.KEYCODE_DPAD_DOWN: return arrowScroll(FOCUS_DOWN);
            case KeyEvent.KEYCODE_PAGE_UP: return pageScroll(FOCUS_UP);
            case KeyEvent.KEYCODE_PAGE_DOWN: return pageScroll(FOCUS_DOWN);
            default: return false;
        }
    }

    @Override public void draw(Canvas canvas) { super.draw(canvas); }
}
