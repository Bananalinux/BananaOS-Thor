package android.widget;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.drawable.Drawable;
import android.text.Editable;
import android.text.TextWatcher;
import android.view.MotionEvent;
import android.view.VelocityTracker;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.ViewGroup;
import android.view.ViewTreeObserver;

/**
 * The scrolling list base: a vertical offset into the adapter's rows, drag scrolling past the touch slop (intercepting from
 * children as Android's), a fling that decays on animation frames, scroll listeners, transcript mode and stack-from-bottom.
 */
public abstract class AbsListView extends AdapterView<ListAdapter> implements Filter.FilterListener, TextWatcher,
        ViewTreeObserver.OnGlobalLayoutListener, ViewTreeObserver.OnTouchModeChangeListener {
    public static final int TRANSCRIPT_MODE_DISABLED = 0, TRANSCRIPT_MODE_NORMAL = 1, TRANSCRIPT_MODE_ALWAYS_SCROLL = 2;
    public static final int CHOICE_MODE_NONE = 0, CHOICE_MODE_SINGLE = 1, CHOICE_MODE_MULTIPLE = 2;

    public interface OnScrollListener {
        int SCROLL_STATE_IDLE = 0, SCROLL_STATE_TOUCH_SCROLL = 1, SCROLL_STATE_FLING = 2;
        void onScrollStateChanged(AbsListView view, int scrollState);
        void onScroll(AbsListView view, int firstVisibleItem, int visibleItemCount, int totalItemCount);
    }

    public static class LayoutParams extends ViewGroup.LayoutParams {
        int viewType;
        public LayoutParams(int w, int h) { super(w, h); }
        public LayoutParams(int w, int h, int viewType) { super(w, h); this.viewType = viewType; }
        public LayoutParams(ViewGroup.LayoutParams source) { super(source); }
        public LayoutParams(Context c, android.util.AttributeSet attrs) { super(c, attrs); }
    }

    int mTranscriptMode = TRANSCRIPT_MODE_DISABLED;
    boolean mStackFromBottom;
    private Drawable mSelector;
    OnScrollListener mOnScrollListener;
    int mScrollState = OnScrollListener.SCROLL_STATE_IDLE;
    private boolean mSmoothScrollbar = true, mFastScroll, mScrollingCacheEnabled;
    private int mTouchSlop;
    private float mDownY, mLastY;
    private boolean mDragging;
    private int mActivePointerId = -1;
    private VelocityTracker mVelocity;
    private float mFlingVelocity;
    private long mLastFlingFrame;
    private int mChoiceMode;

    protected AbsListView() { super(); }
    public AbsListView(Context context) {
        super(context);
        setClickable(true);
        setFocusableInTouchMode(true);
        setWillNotDraw(false);
        setClipToPadding(true);
        mTouchSlop = ViewConfiguration.get(context).getScaledTouchSlop();
    }

    public void setTranscriptMode(int mode) { mTranscriptMode = mode; }
    public int getTranscriptMode() { return mTranscriptMode; }
    public void setStackFromBottom(boolean stackFromBottom) { if (mStackFromBottom != stackFromBottom) { mStackFromBottom = stackFromBottom; requestLayout(); } }
    public boolean isStackFromBottom() { return mStackFromBottom; }
    public void setSelector(int resID) { mSelector = null; }
    public void setSelector(Drawable sel) { mSelector = sel; }
    public Drawable getSelector() { return mSelector; }
    public void setDrawSelectorOnTop(boolean onTop) {}
    public void setOnScrollListener(OnScrollListener l) { mOnScrollListener = l; invokeOnItemScrollListener(); }
    public void setSmoothScrollbarEnabled(boolean enabled) { mSmoothScrollbar = enabled; }
    public void setFastScrollEnabled(boolean enabled) { mFastScroll = enabled; }
    public void setScrollingCacheEnabled(boolean enabled) { mScrollingCacheEnabled = enabled; }
    public void setCacheColorHint(int color) {}
    public void setChoiceMode(int choiceMode) { mChoiceMode = choiceMode; }
    public int getChoiceMode() { return mChoiceMode; }
    public void setFriction(float friction) {}
    public void setTextFilterEnabled(boolean textFilterEnabled) {}
    @Override public void onFilterComplete(int count) {}
    @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
    @Override public void onTextChanged(CharSequence s, int start, int before, int count) {}
    @Override public void afterTextChanged(Editable s) {}
    @Override public void onGlobalLayout() {}
    @Override public void onTouchModeChanged(boolean isInTouchMode) {}
    @Override public void draw(Canvas canvas) { super.draw(canvas); }

    // ---- the scroll model, provided by ListView
    abstract int maxScroll();
    abstract int scrollPos();
    abstract void scrollToPos(int pos);
    void invokeOnItemScrollListener() { if (mOnScrollListener != null) mOnScrollListener.onScroll(this, mFirstPosition, getChildCount(), getCount()); }
    void reportScrollStateChange(int newState) {
        if (newState != mScrollState && mOnScrollListener != null) { mScrollState = newState; mOnScrollListener.onScrollStateChanged(this, newState); }
        else mScrollState = newState;
    }
    public void scrollListBy(int y) { scrollToPos(scrollPos() + y); }
    @Override public boolean canScrollVertically(int direction) { return direction < 0 ? scrollPos() > 0 : scrollPos() < maxScroll(); }

    @Override public boolean onInterceptTouchEvent(MotionEvent ev) {
        switch (ev.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                mActivePointerId = ev.getPointerId(0);
                mDownY = mLastY = ev.getY();
                mDragging = mFlingVelocity != 0;
                mFlingVelocity = 0;
                return mDragging;
            case MotionEvent.ACTION_MOVE: {
                int i = ev.findPointerIndex(mActivePointerId);
                if (i < 0) return false;
                float y = ev.getY(i);
                if (Math.abs(y - mDownY) > mTouchSlop) { mDragging = true; mLastY = y; if (getParent() != null) getParent().requestDisallowInterceptTouchEvent(true); reportScrollStateChange(OnScrollListener.SCROLL_STATE_TOUCH_SCROLL); return true; }
                return false;
            }
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                mDragging = false;
                return false;
            default:
                return false;
        }
    }

    @Override public boolean onTouchEvent(MotionEvent ev) {
        if (!isEnabled()) return isClickable() || isLongClickable();
        if (mVelocity == null) mVelocity = VelocityTracker.obtain();
        mVelocity.addMovement(ev);
        switch (ev.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                mActivePointerId = ev.getPointerId(0);
                mDownY = mLastY = ev.getY();
                mFlingVelocity = 0;
                return true;
            case MotionEvent.ACTION_MOVE: {
                int i = ev.findPointerIndex(mActivePointerId);
                if (i < 0) return true;
                float y = ev.getY(i);
                if (!mDragging && Math.abs(y - mDownY) > mTouchSlop) { mDragging = true; mLastY = y; reportScrollStateChange(OnScrollListener.SCROLL_STATE_TOUCH_SCROLL); if (getParent() != null) getParent().requestDisallowInterceptTouchEvent(true); }
                if (mDragging) { int dy = (int) (mLastY - y); if (dy != 0) { scrollToPos(scrollPos() + dy); mLastY -= -dy; mLastY = y; } }
                return true;
            }
            case MotionEvent.ACTION_UP: {
                if (mDragging) {
                    mVelocity.computeCurrentVelocity(1000, ViewConfiguration.get(getContext()).getScaledMaximumFlingVelocity());
                    float v = -mVelocity.getYVelocity(mActivePointerId);
                    if (Math.abs(v) > ViewConfiguration.get(getContext()).getScaledMinimumFlingVelocity()) startFling(v);
                    else reportScrollStateChange(OnScrollListener.SCROLL_STATE_IDLE);
                } else {
                    View child = childAtY((int) ev.getY());
                    if (child != null) {
                        int pos = mFirstPosition + indexOfChild(child);
                        ListAdapter a = getAdapter();
                        if (a != null && pos < a.getCount() && a.isEnabled(pos)) performItemClick(child, pos, a.getItemId(pos));
                    }
                }
                mDragging = false;
                mVelocity.recycle(); mVelocity = null;
                return true;
            }
            case MotionEvent.ACTION_CANCEL:
                mDragging = false;
                if (mVelocity != null) { mVelocity.recycle(); mVelocity = null; }
                reportScrollStateChange(OnScrollListener.SCROLL_STATE_IDLE);
                return true;
            default:
                return true;
        }
    }

    private View childAtY(int y) {
        for (int i = 0; i < getChildCount(); i++) { View c = getChildAt(i); if (y >= c.getTop() && y < c.getBottom()) return c; }
        return null;
    }

    private void startFling(float velocity) {
        mFlingVelocity = velocity;
        mLastFlingFrame = android.os.SystemClock.uptimeMillis();
        reportScrollStateChange(OnScrollListener.SCROLL_STATE_FLING);
        postOnAnimation(this::flingStep);
    }

    private void flingStep() {
        if (mFlingVelocity == 0) return;
        long now = android.os.SystemClock.uptimeMillis();
        float dt = Math.max(1, now - mLastFlingFrame) / 1000f;
        mLastFlingFrame = now;
        int before = scrollPos();
        scrollToPos(before + Math.round(mFlingVelocity * dt));
        mFlingVelocity *= (float) Math.pow(0.05, dt);   // decays to ~5 % a second
        if (Math.abs(mFlingVelocity) < 20 || scrollPos() == before) { mFlingVelocity = 0; reportScrollStateChange(OnScrollListener.SCROLL_STATE_IDLE); return; }
        postOnAnimation(this::flingStep);
    }

    @Override public void requestDisallowInterceptTouchEvent(boolean disallowIntercept) { super.requestDisallowInterceptTouchEvent(disallowIntercept); }
    @Override public void requestLayout() { super.requestLayout(); }
}
