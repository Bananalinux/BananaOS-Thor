package android.view;

import android.content.Context;
import android.content.res.Resources;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.Outline;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.Drawable;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.SystemClock;

import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.CopyOnWriteArrayList;

/**
 * android.view.View as AOSP's: the measure cache (onMeasure only when forced or the spec changed), layout and onSizeChanged,
 * the software draw path (background, onDraw, dispatchDraw; a child translated by its frame and scroll, transformed by its
 * translation/scale/rotation about the pivot, clipped to its bounds, saveLayerAlpha'd when translucent), the click / long-press
 * touch logic (pressed state delayed inside scrolling containers, the click posted), and the run queue of a detached view.
 */
public class View implements Drawable.Callback, KeyEvent.Callback {
    public static final int NO_ID = -1;
    public static final int VISIBLE = 0x0, INVISIBLE = 0x4, GONE = 0x8;
    static final int VISIBILITY_MASK = 0xC;
    public static final int NOT_FOCUSABLE = 0x0, FOCUSABLE = 0x1, FOCUSABLE_AUTO = 0x10;
    public static final int LAYER_TYPE_NONE = 0, LAYER_TYPE_SOFTWARE = 1, LAYER_TYPE_HARDWARE = 2;
    public static final int IMPORTANT_FOR_ACCESSIBILITY_AUTO = 0, IMPORTANT_FOR_ACCESSIBILITY_YES = 1, IMPORTANT_FOR_ACCESSIBILITY_NO = 2,
        IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS = 4;
    public static final int IMPORTANT_FOR_AUTOFILL_AUTO = 0, IMPORTANT_FOR_AUTOFILL_YES = 1, IMPORTANT_FOR_AUTOFILL_NO = 2,
        IMPORTANT_FOR_AUTOFILL_YES_EXCLUDE_DESCENDANTS = 4, IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS = 8;
    public static final int MEASURED_SIZE_MASK = 0x00ffffff, MEASURED_STATE_MASK = 0xff000000, MEASURED_HEIGHT_STATE_SHIFT = 16,
        MEASURED_STATE_TOO_SMALL = 0x01000000;
    public static final int OVER_SCROLL_ALWAYS = 0, OVER_SCROLL_IF_CONTENT_SCROLLS = 1, OVER_SCROLL_NEVER = 2;
    public static final int SCROLLBARS_INSIDE_OVERLAY = 0;
    public static final int FOCUS_BACKWARD = 1, FOCUS_FORWARD = 2, FOCUS_LEFT = 17, FOCUS_UP = 33, FOCUS_RIGHT = 66, FOCUS_DOWN = 130;
    public static final int TEXT_ALIGNMENT_INHERIT = 0, TEXT_ALIGNMENT_GRAVITY = 1, TEXT_ALIGNMENT_CENTER = 4;
    public static final int LAYOUT_DIRECTION_LTR = 0, LAYOUT_DIRECTION_RTL = 1;
    public static final int SYSTEM_UI_FLAG_VISIBLE = 0, SYSTEM_UI_FLAG_LOW_PROFILE = 1, SYSTEM_UI_FLAG_HIDE_NAVIGATION = 2, SYSTEM_UI_FLAG_FULLSCREEN = 4,
        SYSTEM_UI_FLAG_LAYOUT_STABLE = 0x100, SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION = 0x200, SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN = 0x400,
        SYSTEM_UI_FLAG_IMMERSIVE = 0x800, SYSTEM_UI_FLAG_IMMERSIVE_STICKY = 0x1000;
    public static final int HAPTIC_FEEDBACK_ENABLED = 0x10000000;
    public static final int DRAWING_CACHE_QUALITY_AUTO = 0;
    public static final int AUTOFILL_TYPE_NONE = 0;
    public static final float ALPHA_EPS = 0f;

    public interface OnClickListener { void onClick(View v); }
    public interface OnLongClickListener { boolean onLongClick(View v); }
    public interface OnTouchListener { boolean onTouch(View v, MotionEvent event); }
    public interface OnKeyListener { boolean onKey(View v, int keyCode, KeyEvent event); }
    public interface OnGenericMotionListener { boolean onGenericMotion(View v, MotionEvent event); }
    public interface OnFocusChangeListener { void onFocusChange(View v, boolean hasFocus); }
    public interface OnLayoutChangeListener {
        void onLayoutChange(View v, int left, int top, int right, int bottom, int oldLeft, int oldTop, int oldRight, int oldBottom);
    }
    public interface OnScrollChangeListener { void onScrollChange(View v, int scrollX, int scrollY, int oldScrollX, int oldScrollY); }
    public interface OnAttachStateChangeListener { void onViewAttachedToWindow(View v); void onViewDetachedFromWindow(View v); }
    public interface OnSystemUiVisibilityChangeListener { void onSystemUiVisibilityChange(int visibility); }
    public interface OnApplyWindowInsetsListener { WindowInsets onApplyWindowInsets(View v, WindowInsets insets); }

    public static class MeasureSpec {
        private static final int MODE_SHIFT = 30, MODE_MASK = 0x3 << MODE_SHIFT;
        public static final int UNSPECIFIED = 0, EXACTLY = 1 << MODE_SHIFT, AT_MOST = 2 << MODE_SHIFT;
        public MeasureSpec() {}
        public static int makeMeasureSpec(int size, int mode) { return (size & ~MODE_MASK) | (mode & MODE_MASK); }
        public static int makeSafeMeasureSpec(int size, int mode) { return mode == UNSPECIFIED ? 0 : makeMeasureSpec(size, mode); }
        public static int getMode(int measureSpec) { return measureSpec & MODE_MASK; }
        public static int getSize(int measureSpec) { return measureSpec & ~MODE_MASK; }
        public static String toString(int measureSpec) {
            int mode = getMode(measureSpec), size = getSize(measureSpec);
            return "MeasureSpec: " + (mode == UNSPECIFIED ? "UNSPECIFIED " : mode == EXACTLY ? "EXACTLY " : mode == AT_MOST ? "AT_MOST " : mode + " ") + size;
        }
    }

    /** what a view shares with its window (Android's View.AttachInfo) */
    static final class AttachInfo {
        final ViewRootImpl root;
        final Handler handler;
        final ViewTreeObserver treeObserver = new ViewTreeObserver();
        final IBinder windowToken = new android.shim.Token();
        int windowVisibility = VISIBLE;
        long drawingTime;
        boolean hasWindowFocus = true;
        boolean inTouchMode = true;
        AttachInfo(ViewRootImpl root, Handler handler) { this.root = root; this.handler = handler; }
    }

    // private flags (AOSP's PFLAG_*)
    static final int PFLAG_FORCE_LAYOUT = 0x1000, PFLAG_LAYOUT_REQUIRED = 0x2000, PFLAG_MEASURED_DIMENSION_SET = 0x800, PFLAG_PRESSED = 0x4000,
        PFLAG_PREPRESSED = 0x2000000, PFLAG_INVALIDATED = 0x80000000, PFLAG_DIRTY = 0x200000, PFLAG_SELECTED = 0x4, PFLAG_ACTIVATED = 0x40000000,
        PFLAG_FOCUSED = 0x2, PFLAG_IS_LAID_OUT = 0x4,
        PFLAG_HAS_BOUNDS = 0x10, PFLAG_DRAWN = 0x20;

    protected Context mContext;
    ViewParent mParent;
    AttachInfo mAttachInfo;
    int mPrivateFlags, mPrivateFlags3;
    protected int mLeft, mTop, mRight, mBottom;
    int mMeasuredWidth, mMeasuredHeight;
    int mOldWidthMeasureSpec = Integer.MIN_VALUE, mOldHeightMeasureSpec = Integer.MIN_VALUE;
    protected int mPaddingLeft, mPaddingTop, mPaddingRight, mPaddingBottom;
    int mMinWidth, mMinHeight;
    protected int mScrollX, mScrollY;
    ViewGroup.LayoutParams mLayoutParams;
    int mVisibility = VISIBLE;
    boolean mEnabled = true, mClickable, mLongClickable, mContextClickable, mFocusable, mFocusableInTouchMode, mWillNotDraw, mHapticEnabled = true,
        mSoundEnabled = true, mDuplicateParentState, mKeepScreenOn, mFitsSystemWindows, mHorizontalScroll, mVerticalScroll, mSaveEnabled = true;
    float mTranslationX, mTranslationY, mTranslationZ, mElevation, mScaleX = 1f, mScaleY = 1f, mRotation, mRotationX, mRotationY, mAlpha = 1f, mTransitionAlpha = 1f;
    float mPivotX, mPivotY;
    boolean mPivotExplicit;
    Drawable mBackground;
    Drawable mForeground;
    Rect mClipBounds;
    boolean mClipToOutline;
    ViewOutlineProvider mOutlineProvider = ViewOutlineProvider.BACKGROUND;
    int mLayerType = LAYER_TYPE_NONE;
    Paint mLayerPaint;
    int mId = NO_ID;
    Object mTag;
    java.util.HashMap<Integer, Object> mKeyedTags;
    CharSequence mContentDescription;
    int mImportantForAccessibility, mImportantForAutofill, mOverScrollMode = OVER_SCROLL_IF_CONTENT_SCROLLS, mSystemUiVisibility, mLayoutDirection, mTextAlignment;
    OnClickListener mOnClickListener;
    OnLongClickListener mOnLongClickListener;
    OnTouchListener mOnTouchListener;
    OnKeyListener mOnKeyListener;
    OnGenericMotionListener mOnGenericMotionListener;
    OnFocusChangeListener mOnFocusChangeListener;
    OnScrollChangeListener mOnScrollChangeListener;
    OnApplyWindowInsetsListener mOnApplyWindowInsetsListener;
    final CopyOnWriteArrayList<OnLayoutChangeListener> mOnLayoutChangeListeners = new CopyOnWriteArrayList<>();
    final CopyOnWriteArrayList<OnAttachStateChangeListener> mOnAttachStateChangeListeners = new CopyOnWriteArrayList<>();
    /** posts made while detached, run at attach (AOSP's HandlerActionQueue) */
    private List<Object[]> mRunQueue;
    private ViewTreeObserver mFloatingTreeObserver;
    private ViewPropertyAnimator mAnimator;
    private boolean mHasPerformedLongPress;
    private CheckForLongPress mPendingCheckForLongPress;
    private CheckForTap mPendingCheckForTap;
    private PerformClick mPerformClick;
    private UnsetPressedState mUnsetPressedState;
    private float mLastTouchDownX, mLastTouchDownY;
    private final int mTouchSlop;
    private Matrix mMatrix;
    private boolean mMatrixDirty = true;

    /** for generated framework subclasses only */
    protected View() { this((Context) null); }

    public View(Context context) {
        mContext = context;
        mTouchSlop = context == null ? 8 : ViewConfiguration.get(context).getScaledTouchSlop();
    }
    public View(Context context, android.util.AttributeSet attrs) { this(context); }
    public View(Context context, android.util.AttributeSet attrs, int defStyleAttr) { this(context); }

    // ------------------------------------------------------------------ basics
    public final Context getContext() { return mContext; }
    public Resources getResources() { return mContext == null ? null : mContext.getResources(); }
    public final ViewParent getParent() { return mParent; }
    void assignParent(ViewParent parent) { mParent = parent; }
    public View getRootView() {
        if (mAttachInfo != null && mAttachInfo.root.mView != null) return mAttachInfo.root.mView;
        View v = this;
        while (v.mParent instanceof View p) v = p;
        return v;
    }
    public int getId() { return mId; }
    public void setId(int id) { mId = id; }
    public static int generateViewId() { return sNextId++; }
    private static int sNextId = 1;
    public Object getTag() { return mTag; }
    public void setTag(Object tag) { mTag = tag; }
    public Object getTag(int key) { return mKeyedTags == null ? null : mKeyedTags.get(key); }
    public void setTag(int key, Object tag) { if (mKeyedTags == null) mKeyedTags = new java.util.HashMap<>(); mKeyedTags.put(key, tag); }
    public <T extends View> T findViewById(int id) { return findViewTraversal(id); }
    @SuppressWarnings("unchecked")
    <T extends View> T findViewTraversal(int id) { return id == mId ? (T) this : null; }
    public <T extends View> T findViewWithTag(Object tag) { return findViewWithTagTraversal(tag); }
    @SuppressWarnings("unchecked")
    <T extends View> T findViewWithTagTraversal(Object tag) { return tag != null && tag.equals(mTag) ? (T) this : null; }
    public CharSequence getContentDescription() { return mContentDescription; }
    public void setContentDescription(CharSequence d) { mContentDescription = d; }
    public Display getDisplay() { return mAttachInfo != null ? mAttachInfo.root.display : null; }
    public IBinder getWindowToken() { return mAttachInfo != null ? mAttachInfo.windowToken : null; }
    public IBinder getApplicationWindowToken() { return getWindowToken(); }
    public boolean isAttachedToWindow() { return mAttachInfo != null; }
    public Handler getHandler() { return mAttachInfo != null ? mAttachInfo.handler : null; }
    public ViewTreeObserver getViewTreeObserver() {
        if (mAttachInfo != null) return mAttachInfo.treeObserver;
        if (mFloatingTreeObserver == null) mFloatingTreeObserver = new ViewTreeObserver();
        return mFloatingTreeObserver;
    }
    public boolean isInEditMode() { return false; }
    public boolean isHardwareAccelerated() { return false; }
    public boolean isInTouchMode() { return mAttachInfo == null || mAttachInfo.inTouchMode; }
    public boolean hasWindowFocus() { return mAttachInfo != null && mAttachInfo.hasWindowFocus; }
    public int getWindowVisibility() { return mAttachInfo != null ? mAttachInfo.windowVisibility : GONE; }
    public long getDrawingTime() { return mAttachInfo != null && mAttachInfo.drawingTime != 0 ? mAttachInfo.drawingTime : SystemClock.uptimeMillis(); }
    public WindowInsets getRootWindowInsets() { return null; }
    public WindowInsetsController getWindowInsetsController() { return mAttachInfo != null ? mAttachInfo.root.insetsController : null; }
    public void setOnApplyWindowInsetsListener(OnApplyWindowInsetsListener l) { mOnApplyWindowInsetsListener = l; }
    public WindowInsets onApplyWindowInsets(WindowInsets insets) { return insets; }
    public WindowInsets dispatchApplyWindowInsets(WindowInsets insets) {
        return mOnApplyWindowInsetsListener != null ? mOnApplyWindowInsetsListener.onApplyWindowInsets(this, insets) : onApplyWindowInsets(insets);
    }
    public void requestApplyInsets() {}
    public void setFitsSystemWindows(boolean f) { mFitsSystemWindows = f; }
    public boolean getFitsSystemWindows() { return mFitsSystemWindows; }
    public void setSystemUiVisibility(int v) { mSystemUiVisibility = v; }
    public int getSystemUiVisibility() { return mSystemUiVisibility; }
    public void setKeepScreenOn(boolean keepScreenOn) { mKeepScreenOn = keepScreenOn; }
    public boolean getKeepScreenOn() { return mKeepScreenOn; }
    public void setLayoutDirection(int d) { mLayoutDirection = d; }
    public int getLayoutDirection() { return LAYOUT_DIRECTION_LTR; }
    public boolean isLayoutRtl() { return false; }
    public void setTextAlignment(int a) { mTextAlignment = a; }
    public int getTextAlignment() { return mTextAlignment; }
    public void setSaveEnabled(boolean enabled) { mSaveEnabled = enabled; }
    public void setTooltipText(CharSequence t) {}
    public void setDrawingCacheEnabled(boolean e) {}
    public void setHorizontalScrollBarEnabled(boolean e) { mHorizontalScroll = e; }
    public void setVerticalScrollBarEnabled(boolean e) { mVerticalScroll = e; }
    public boolean isHorizontalScrollBarEnabled() { return mHorizontalScroll; }
    public boolean isVerticalScrollBarEnabled() { return mVerticalScroll; }
    public void setScrollBarStyle(int style) {}
    public void setScrollbarFadingEnabled(boolean e) {}
    public void setVerticalFadingEdgeEnabled(boolean e) {}
    public void setHorizontalFadingEdgeEnabled(boolean e) {}
    public void setFadingEdgeLength(int length) {}
    public int getOverScrollMode() { return mOverScrollMode; }
    public void setOverScrollMode(int mode) { mOverScrollMode = mode; }
    public void setNestedScrollingEnabled(boolean e) {}
    public void setSoundEffectsEnabled(boolean e) { mSoundEnabled = e; }
    public boolean isSoundEffectsEnabled() { return mSoundEnabled; }
    public void playSoundEffect(int soundConstant) {}
    public void setHapticFeedbackEnabled(boolean e) { mHapticEnabled = e; }
    public boolean isHapticFeedbackEnabled() { return mHapticEnabled; }
    public boolean performHapticFeedback(int feedbackConstant) { return performHapticFeedback(feedbackConstant, 0); }
    public boolean performHapticFeedback(int feedbackConstant, int flags) { return android.shim.Haptics.perform(this, feedbackConstant); }
    public CharSequence getAccessibilityClassName() { return View.class.getName(); }
    public void announceForAccessibility(CharSequence text) {}
    public void sendAccessibilityEvent(int eventType) {}
    public int getImportantForAccessibility() { return mImportantForAccessibility; }
    public void setImportantForAccessibility(int mode) { mImportantForAccessibility = mode; }
    public boolean isImportantForAccessibility() { return mImportantForAccessibility != IMPORTANT_FOR_ACCESSIBILITY_NO && mImportantForAccessibility != IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS; }
    public int getImportantForAutofill() { return mImportantForAutofill; }
    public void setImportantForAutofill(int mode) { mImportantForAutofill = mode; }
    public final boolean isImportantForAutofill() { return mImportantForAutofill != IMPORTANT_FOR_AUTOFILL_NO && mImportantForAutofill != IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS; }
    public void setAccessibilityDelegate(Object delegate) {}
    public void setAccessibilityLiveRegion(int mode) {}

    // ------------------------------------------------------------------ flags
    public int getVisibility() { return mVisibility; }
    public void setVisibility(int visibility) {
        int old = mVisibility;
        if (old == visibility) return;
        mVisibility = visibility;
        if (old == GONE || visibility == GONE) requestLayout();
        if (visibility == VISIBLE) { mPrivateFlags |= PFLAG_DRAWN; invalidate(); }   // AOSP: shown again, drawn again
        invalidateParent();
        if (mParent instanceof ViewGroup vg) vg.onChildVisibilityChanged(this, old, visibility);
        dispatchVisibilityChanged(this, visibility);
        if (mAttachInfo != null && mParent instanceof View pv && pv.isShown() == (pv.isShown())) {
            boolean visibleNow = visibility == VISIBLE && pv.isShownInternal();
            boolean wasVisible = old == VISIBLE && pv.isShownInternal();
            if (visibleNow != wasVisible) dispatchVisibilityAggregated(visibleNow);
        }
    }
    void dispatchVisibilityChanged(View changedView, int visibility) { onVisibilityChanged(changedView, visibility); }
    protected void onVisibilityChanged(View changedView, int visibility) {}
    boolean dispatchVisibilityAggregated(boolean isVisible) {
        boolean thisVisible = mVisibility == VISIBLE;
        if (thisVisible || !isVisible) onVisibilityAggregated(isVisible);
        return thisVisible && isVisible;
    }
    public void onVisibilityAggregated(boolean isVisible) {
        if (mBackground != null && mBackground.isVisible() != isVisible) mBackground.setVisible(isVisible, false);
    }
    protected void onWindowVisibilityChanged(int visibility) {}
    void dispatchWindowVisibilityChanged(int visibility) { onWindowVisibilityChanged(visibility); }
    public void onWindowFocusChanged(boolean hasWindowFocus) {}
    void dispatchWindowFocusChanged(boolean hasFocus) { onWindowFocusChanged(hasFocus); }
    public boolean isShown() { return mAttachInfo != null && isShownInternal(); }
    boolean isShownInternal() {
        View current = this;
        do {
            if (current.mVisibility != VISIBLE) return false;
            ViewParent parent = current.mParent;
            if (parent == null) return false;
            if (!(parent instanceof View)) return true;
            current = (View) parent;
        } while (current != null);
        return false;
    }
    public boolean isEnabled() { return mEnabled; }
    public void setEnabled(boolean enabled) { if (mEnabled == enabled) return; mEnabled = enabled; refreshDrawableState(); invalidate(); if (!enabled) cancelPendingInputEvents(); }
    public boolean isClickable() { return mClickable; }
    public void setClickable(boolean clickable) { mClickable = clickable; }
    public boolean isLongClickable() { return mLongClickable; }
    public void setLongClickable(boolean longClickable) { mLongClickable = longClickable; }
    public boolean isContextClickable() { return mContextClickable; }
    public void setContextClickable(boolean c) { mContextClickable = c; }
    public final boolean isFocusable() { return mFocusable; }
    public int getFocusable() { return mFocusable ? FOCUSABLE : NOT_FOCUSABLE; }
    public void setFocusable(boolean focusable) { mFocusable = focusable; if (!focusable) mFocusableInTouchMode = false; }
    public void setFocusable(int focusable) { setFocusable(focusable != NOT_FOCUSABLE); }
    public final boolean isFocusableInTouchMode() { return mFocusableInTouchMode; }
    public void setFocusableInTouchMode(boolean f) { mFocusableInTouchMode = f; if (f) mFocusable = true; }
    public void setWillNotDraw(boolean willNotDraw) { mWillNotDraw = willNotDraw; }
    public boolean willNotDraw() { return mWillNotDraw; }
    public void setWillNotCacheDrawing(boolean b) {}
    public void setDuplicateParentStateEnabled(boolean enabled) { mDuplicateParentState = enabled; }
    public boolean isPressed() { return (mPrivateFlags & PFLAG_PRESSED) != 0; }
    public void setPressed(boolean pressed) {
        boolean changed = pressed != isPressed();
        if (pressed) mPrivateFlags |= PFLAG_PRESSED; else mPrivateFlags &= ~PFLAG_PRESSED;
        if (changed) refreshDrawableState();
        dispatchSetPressed(pressed);
    }
    protected void dispatchSetPressed(boolean pressed) {}
    public boolean isSelected() { return (mPrivateFlags & PFLAG_SELECTED) != 0; }
    public void setSelected(boolean selected) {
        if (selected == isSelected()) return;
        if (selected) mPrivateFlags |= PFLAG_SELECTED; else mPrivateFlags &= ~PFLAG_SELECTED;
        invalidate(); refreshDrawableState(); dispatchSetSelected(selected);
    }
    protected void dispatchSetSelected(boolean selected) {}
    public boolean isActivated() { return (mPrivateFlags & PFLAG_ACTIVATED) != 0; }
    public void setActivated(boolean activated) {
        if (activated == isActivated()) return;
        if (activated) mPrivateFlags |= PFLAG_ACTIVATED; else mPrivateFlags &= ~PFLAG_ACTIVATED;
        invalidate(); refreshDrawableState(); dispatchSetActivated(activated);
    }
    public void dispatchSetActivated(boolean activated) {}
    public void refreshDrawableState() { drawableStateChanged(); if (mParent != null) mParent.childDrawableStateChanged(this); }
    protected void drawableStateChanged() { if (mBackground != null && mBackground.isStateful()) { mBackground.setState(getDrawableState()); invalidate(); } }
    public final int[] getDrawableState() {
        List<Integer> s = new ArrayList<>();
        if (isPressed()) s.add(16842919);
        if (mEnabled) s.add(16842910);
        if (isSelected()) s.add(16842913);
        if (isActivated()) s.add(16843518);
        if (isFocused()) s.add(16842908);
        int[] r = new int[s.size()];
        for (int i = 0; i < r.length; i++) r[i] = s.get(i);
        return r;
    }
    public void jumpDrawablesToCurrentState() { if (mBackground != null) mBackground.jumpToCurrentState(); }

    // ------------------------------------------------------------------ focus
    public boolean isFocused() { return (mPrivateFlags & PFLAG_FOCUSED) != 0; }
    public boolean hasFocus() { return isFocused(); }
    public boolean hasFocusable() { return mVisibility == VISIBLE && mFocusable; }
    public View findFocus() { return isFocused() ? this : null; }
    public final boolean requestFocus() { return requestFocus(FOCUS_DOWN); }
    public final boolean requestFocus(int direction) { return requestFocus(direction, null); }
    public boolean requestFocus(int direction, Rect previouslyFocusedRect) {
        if (!mFocusable || mVisibility != VISIBLE || (isInTouchMode() && !mFocusableInTouchMode)) return false;
        handleFocusGainInternal(direction, previouslyFocusedRect);
        return true;
    }
    public final boolean requestFocusFromTouch() { return requestFocus(); }
    void handleFocusGainInternal(int direction, Rect previouslyFocusedRect) {
        if (isFocused()) return;
        View root = getRootView();
        View old = root.findFocus();
        if (old != null && old != this) old.clearFocusInternal();
        mPrivateFlags |= PFLAG_FOCUSED;
        if (mParent != null) mParent.requestChildFocus(this, this);
        onFocusChanged(true, direction, previouslyFocusedRect);
        refreshDrawableState();
    }
    public void clearFocus() { clearFocusInternal(); }
    void clearFocusInternal() {
        if (!isFocused()) return;
        mPrivateFlags &= ~PFLAG_FOCUSED;
        if (mParent != null) mParent.clearChildFocus(this);
        onFocusChanged(false, 0, null);
        refreshDrawableState();
    }
    protected void onFocusChanged(boolean gainFocus, int direction, Rect previouslyFocusedRect) {
        if (mOnFocusChangeListener != null) mOnFocusChangeListener.onFocusChange(this, gainFocus);
    }
    public void setOnFocusChangeListener(OnFocusChangeListener l) { mOnFocusChangeListener = l; }
    public OnFocusChangeListener getOnFocusChangeListener() { return mOnFocusChangeListener; }
    public View focusSearch(int direction) { return mParent instanceof ViewGroup vg ? vg.focusSearch(this, direction) : null; }
    public void setNextFocusDownId(int id) {}
    public void setNextFocusUpId(int id) {}
    public void setNextFocusLeftId(int id) {}
    public void setNextFocusRightId(int id) {}
    public void setDefaultFocusHighlightEnabled(boolean e) {}

    // ------------------------------------------------------------------ geometry
    public final int getLeft() { return mLeft; }
    public final int getTop() { return mTop; }
    public final int getRight() { return mRight; }
    public final int getBottom() { return mBottom; }
    public final int getWidth() { return mRight - mLeft; }
    public final int getHeight() { return mBottom - mTop; }
    public final void setLeft(int left) { if (left != mLeft) { int ow = getWidth(); mLeft = left; sizeChange(getWidth(), getHeight(), ow, getHeight()); invalidateParent(); } }
    public final void setTop(int top) { if (top != mTop) { int oh = getHeight(); mTop = top; sizeChange(getWidth(), getHeight(), getWidth(), oh); invalidateParent(); } }
    public final void setRight(int right) { if (right != mRight) { int ow = getWidth(); mRight = right; sizeChange(getWidth(), getHeight(), ow, getHeight()); invalidateParent(); } }
    public final void setBottom(int bottom) { if (bottom != mBottom) { int oh = getHeight(); mBottom = bottom; sizeChange(getWidth(), getHeight(), getWidth(), oh); invalidateParent(); } }
    public void setLeftTopRightBottom(int l, int t, int r, int b) { setFrame(l, t, r, b); }
    public void offsetLeftAndRight(int offset) { if (offset != 0) { mLeft += offset; mRight += offset; invalidateParent(); } }
    public void offsetTopAndBottom(int offset) { if (offset != 0) { mTop += offset; mBottom += offset; invalidateParent(); } }
    public float getX() { return mLeft + mTranslationX; }
    public float getY() { return mTop + mTranslationY; }
    public float getZ() { return mElevation + mTranslationZ; }
    public void setX(float x) { setTranslationX(x - mLeft); }
    public void setY(float y) { setTranslationY(y - mTop); }
    public void setZ(float z) { setTranslationZ(z - mElevation); }
    public void getDrawingRect(Rect outRect) { outRect.set(mScrollX, mScrollY, mScrollX + getWidth(), mScrollY + getHeight()); }
    public void getHitRect(Rect outRect) {
        if (hasIdentityMatrix()) outRect.set(mLeft, mTop, mRight, mBottom);
        else {
            RectF r = new RectF(0, 0, getWidth(), getHeight());
            getMatrix().mapRect(r);
            outRect.set((int) r.left + mLeft, (int) r.top + mTop, (int) r.right + mLeft, (int) r.bottom + mTop);
        }
    }
    public final int getPaddingLeft() { return mPaddingLeft; }
    public final int getPaddingTop() { return mPaddingTop; }
    public final int getPaddingRight() { return mPaddingRight; }
    public final int getPaddingBottom() { return mPaddingBottom; }
    public final int getPaddingStart() { return mPaddingLeft; }
    public final int getPaddingEnd() { return mPaddingRight; }
    public void setPadding(int left, int top, int right, int bottom) {
        if (left != mPaddingLeft || top != mPaddingTop || right != mPaddingRight || bottom != mPaddingBottom) {
            mPaddingLeft = left; mPaddingTop = top; mPaddingRight = right; mPaddingBottom = bottom;
            requestLayout(); invalidateOutline();
        }
    }
    public void setPaddingRelative(int start, int top, int end, int bottom) { setPadding(start, top, end, bottom); }
    public int getMinimumWidth() { return mMinWidth; }
    public int getMinimumHeight() { return mMinHeight; }
    public void setMinimumWidth(int minWidth) { mMinWidth = minWidth; requestLayout(); }
    public void setMinimumHeight(int minHeight) { mMinHeight = minHeight; requestLayout(); }
    public final int getScrollX() { return mScrollX; }
    public final int getScrollY() { return mScrollY; }
    public void setScrollX(int value) { scrollTo(value, mScrollY); }
    public void setScrollY(int value) { scrollTo(mScrollX, value); }
    public void scrollTo(int x, int y) {
        if (mScrollX != x || mScrollY != y) {
            int oldX = mScrollX, oldY = mScrollY;
            mScrollX = x; mScrollY = y;
            onScrollChanged(mScrollX, mScrollY, oldX, oldY);
            invalidate();
        }
    }
    public void scrollBy(int x, int y) { scrollTo(mScrollX + x, mScrollY + y); }
    protected void onScrollChanged(int l, int t, int oldl, int oldt) {
        if (mOnScrollChangeListener != null) mOnScrollChangeListener.onScrollChange(this, l, t, oldl, oldt);
        if (mAttachInfo != null) for (ViewTreeObserver.OnScrollChangedListener s : mAttachInfo.treeObserver.scroll) s.onScrollChanged();
    }
    public void setOnScrollChangeListener(OnScrollChangeListener l) { mOnScrollChangeListener = l; }
    public boolean canScrollVertically(int direction) { return false; }
    public boolean canScrollHorizontally(int direction) { return false; }
    public void computeScroll() {}
    protected int computeVerticalScrollRange() { return getHeight(); }
    protected int computeVerticalScrollOffset() { return mScrollY; }
    protected int computeVerticalScrollExtent() { return getHeight(); }
    protected boolean awakenScrollBars() { return false; }
    protected boolean overScrollBy(int deltaX, int deltaY, int scrollX, int scrollY, int scrollRangeX, int scrollRangeY, int maxOverScrollX, int maxOverScrollY, boolean isTouchEvent) {
        int newScrollX = scrollX + deltaX, newScrollY = scrollY + deltaY;
        int left = -maxOverScrollX, right = maxOverScrollX + scrollRangeX, top = -maxOverScrollY, bottom = maxOverScrollY + scrollRangeY;
        boolean clampedX = false, clampedY = false;
        if (newScrollX > right) { newScrollX = right; clampedX = true; } else if (newScrollX < left) { newScrollX = left; clampedX = true; }
        if (newScrollY > bottom) { newScrollY = bottom; clampedY = true; } else if (newScrollY < top) { newScrollY = top; clampedY = true; }
        onOverScrolled(newScrollX, newScrollY, clampedX, clampedY);
        return clampedX || clampedY;
    }
    protected void onOverScrolled(int scrollX, int scrollY, boolean clampedX, boolean clampedY) {}

    public void getLocationOnScreen(int[] outLocation) {
        getLocationInWindow(outLocation);
        if (mAttachInfo != null) { outLocation[0] += mAttachInfo.root.windowLeft; outLocation[1] += mAttachInfo.root.windowTop; }
    }
    public void getLocationInWindow(int[] outLocation) {
        float[] p = {0, 0};
        transformFromViewToWindowSpace(p);
        outLocation[0] = (int) (p[0] + 0.5f);
        outLocation[1] = (int) (p[1] + 0.5f);
    }
    void transformFromViewToWindowSpace(float[] p) {
        // AOSP: "when the view is not attached to a window, this method does not make sense": a detached view is at (0, 0)
        if (mAttachInfo == null) { p[0] = p[1] = 0f; return; }
        if (!hasIdentityMatrix()) getMatrix().mapPoints(p);
        p[0] += mLeft; p[1] += mTop;
        ViewParent vp = mParent;
        while (vp instanceof View view) {
            p[0] -= view.mScrollX; p[1] -= view.mScrollY;
            if (!view.hasIdentityMatrix()) view.getMatrix().mapPoints(p);
            p[0] += view.mLeft; p[1] += view.mTop;
            vp = view.mParent;
        }
    }
    public boolean getGlobalVisibleRect(Rect r) { return getGlobalVisibleRect(r, null); }
    public boolean getGlobalVisibleRect(Rect r, android.graphics.Point globalOffset) {
        int w = getWidth(), h = getHeight();
        if (w <= 0 || h <= 0) return false;
        RectF rf = new RectF(0, 0, w, h);
        if (!hasIdentityMatrix()) getMatrix().mapRect(rf);
        rf.offset(mLeft, mTop);
        ViewParent vp = mParent;
        while (vp instanceof View view) {
            rf.offset(-view.mScrollX, -view.mScrollY);
            if (!rf.intersect(0, 0, view.getWidth(), view.getHeight())) return false;
            if (!view.hasIdentityMatrix()) view.getMatrix().mapRect(rf);
            rf.offset(view.mLeft, view.mTop);
            vp = view.mParent;
        }
        r.set((int) Math.floor(rf.left), (int) Math.floor(rf.top), (int) Math.ceil(rf.right), (int) Math.ceil(rf.bottom));
        if (globalOffset != null) { int[] l = new int[2]; getLocationInWindow(l); globalOffset.set(l[0] - mScrollX, l[1] - mScrollY); }
        return !r.isEmpty();
    }
    public final boolean getLocalVisibleRect(Rect r) {
        if (!getGlobalVisibleRect(r)) return false;
        int[] l = new int[2]; getLocationInWindow(l);
        r.offset(-l[0] + mScrollX, -l[1] + mScrollY);
        return true;
    }
    public boolean requestRectangleOnScreen(Rect rectangle) { return requestRectangleOnScreen(rectangle, false); }
    public boolean requestRectangleOnScreen(Rect rectangle, boolean immediate) {
        if (mParent == null) return false;
        Rect r = new Rect(rectangle);
        View child = this;
        ViewParent parent = mParent;
        boolean scrolled = false;
        while (parent != null) {
            r.offset(child.getLeft() - child.getScrollX(), child.getTop() - child.getScrollY());
            scrolled |= parent.requestChildRectangleOnScreen(child, r, immediate);
            if (!(parent instanceof View)) break;
            child = (View) parent;
            parent = child.getParent();
        }
        return scrolled;
    }

    // ------------------------------------------------------------------ transform
    public float getTranslationX() { return mTranslationX; }
    public float getTranslationY() { return mTranslationY; }
    public float getTranslationZ() { return mTranslationZ; }
    public float getElevation() { return mElevation; }
    public float getScaleX() { return mScaleX; }
    public float getScaleY() { return mScaleY; }
    public float getRotation() { return mRotation; }
    public float getRotationX() { return mRotationX; }
    public float getRotationY() { return mRotationY; }
    public float getPivotX() { return mPivotExplicit ? mPivotX : getWidth() / 2f; }
    public float getPivotY() { return mPivotExplicit ? mPivotY : getHeight() / 2f; }
    public boolean isPivotSet() { return mPivotExplicit; }
    public void resetPivot() { mPivotExplicit = false; transformChanged(); }
    private void transformChanged() { mMatrixDirty = true; invalidateParent(); }
    public void setTranslationX(float v) { if (v != mTranslationX) { mTranslationX = v; transformChanged(); } }
    public void setTranslationY(float v) { if (v != mTranslationY) { mTranslationY = v; transformChanged(); } }
    public void setTranslationZ(float v) { if (v != mTranslationZ) { mTranslationZ = v; invalidateParent(); } }
    public void setElevation(float v) { if (v != mElevation) { mElevation = v; invalidateParent(); } }
    public void setScaleX(float v) { if (v != mScaleX) { mScaleX = v; transformChanged(); } }
    public void setScaleY(float v) { if (v != mScaleY) { mScaleY = v; transformChanged(); } }
    public void setRotation(float v) { if (v != mRotation) { mRotation = v; transformChanged(); } }
    public void setRotationX(float v) { mRotationX = v; transformChanged(); }
    public void setRotationY(float v) { mRotationY = v; transformChanged(); }
    public void setPivotX(float v) { mPivotX = v; mPivotExplicit = true; transformChanged(); }
    public void setPivotY(float v) { mPivotY = v; mPivotExplicit = true; transformChanged(); }
    public void setCameraDistance(float distance) {}
    public boolean hasIdentityMatrix() { return mTranslationX == 0 && mTranslationY == 0 && mScaleX == 1 && mScaleY == 1 && mRotation == 0; }
    /** RenderProperties::updateMatrix: translate, then rotate and scale about the pivot */
    public Matrix getMatrix() {
        if (mMatrix == null) mMatrix = new Matrix();
        mMatrix.reset();
        if (!hasIdentityMatrix()) {
            float px = getPivotX(), py = getPivotY();
            mMatrix.setTranslate(mTranslationX, mTranslationY);
            mMatrix.preRotate(mRotation, px, py);
            mMatrix.preScale(mScaleX, mScaleY, px, py);
        }
        return mMatrix;
    }
    Matrix getInverseMatrix() { Matrix inv = new Matrix(); getMatrix().invert(inv); return inv; }
    public float getAlpha() { return mAlpha; }
    public void setAlpha(float alpha) { if (alpha != mAlpha) { mAlpha = alpha; invalidateParent(); } }
    public float getTransitionAlpha() { return mTransitionAlpha; }
    public void setTransitionAlpha(float alpha) { mTransitionAlpha = alpha; invalidateParent(); }
    public boolean hasOverlappingRendering() { return true; }
    protected boolean onSetAlpha(int alpha) { return false; }
    public void setLayerType(int layerType, Paint paint) { mLayerType = layerType; mLayerPaint = paint; invalidate(); }
    public int getLayerType() { return mLayerType; }
    public void setLayerPaint(Paint paint) { mLayerPaint = paint; invalidate(); }
    public Rect getClipBounds() { return mClipBounds == null ? null : new Rect(mClipBounds); }
    public boolean getClipBounds(Rect out) { if (mClipBounds == null) return false; out.set(mClipBounds); return true; }
    public void setClipBounds(Rect clipBounds) { mClipBounds = clipBounds == null ? null : new Rect(clipBounds); invalidate(); }
    public final boolean getClipToOutline() { return mClipToOutline; }
    public void setClipToOutline(boolean clipToOutline) { mClipToOutline = clipToOutline; invalidate(); }
    public ViewOutlineProvider getOutlineProvider() { return mOutlineProvider; }
    public void setOutlineProvider(ViewOutlineProvider provider) { mOutlineProvider = provider; invalidateOutline(); }
    public void invalidateOutline() { invalidate(); }
    public void setOutlineAmbientShadowColor(int c) {}
    public void setOutlineSpotShadowColor(int c) {}

    // ------------------------------------------------------------------ background
    public Drawable getBackground() { return mBackground; }
    public void setBackground(Drawable background) {
        if (background == mBackground) return;
        if (mBackground != null) mBackground.setCallback(null);
        mBackground = background;
        if (background != null) {
            background.setCallback(this);
            if (background.isStateful()) background.setState(getDrawableState());
            background.setVisible(mVisibility == VISIBLE, false);
            android.graphics.Rect pad = new android.graphics.Rect();
            if (background.getPadding(pad)) setPadding(pad.left, pad.top, pad.right, pad.bottom);
        }
        requestLayout();
        invalidate();
    }
    @Deprecated public void setBackgroundDrawable(Drawable background) { setBackground(background); }
    public void setBackgroundColor(int color) {
        if (mBackground instanceof ColorDrawable cd) { cd.mutate(); cd.setColor(color); invalidate(); }
        else setBackground(new ColorDrawable(color));
    }
    public void setBackgroundResource(int resid) { if (resid == 0) setBackground(null); }
    public Drawable getForeground() { return mForeground; }
    public void setForeground(Drawable foreground) { mForeground = foreground; invalidate(); }
    @Override public void invalidateDrawable(Drawable drawable) { if (drawable == mBackground || drawable == mForeground || verifyDrawable(drawable)) invalidate(); }
    @Override public void scheduleDrawable(Drawable who, Runnable what, long when) { postDelayed(what, when - SystemClock.uptimeMillis()); }
    @Override public void unscheduleDrawable(Drawable who, Runnable what) { removeCallbacks(what); }
    protected boolean verifyDrawable(Drawable who) { return who == mBackground || who == mForeground; }

    // ------------------------------------------------------------------ measure
    public final void measure(int widthMeasureSpec, int heightMeasureSpec) {
        boolean forceLayout = (mPrivateFlags & PFLAG_FORCE_LAYOUT) == PFLAG_FORCE_LAYOUT;
        boolean specChanged = widthMeasureSpec != mOldWidthMeasureSpec || heightMeasureSpec != mOldHeightMeasureSpec;
        boolean isSpecExactly = MeasureSpec.getMode(widthMeasureSpec) == MeasureSpec.EXACTLY && MeasureSpec.getMode(heightMeasureSpec) == MeasureSpec.EXACTLY;
        boolean matchesSpecSize = getMeasuredWidth() == MeasureSpec.getSize(widthMeasureSpec) && getMeasuredHeight() == MeasureSpec.getSize(heightMeasureSpec);
        boolean needsLayout = specChanged && (!isSpecExactly || !matchesSpecSize);
        if (forceLayout || needsLayout) {
            mPrivateFlags &= ~PFLAG_MEASURED_DIMENSION_SET;
            onMeasure(widthMeasureSpec, heightMeasureSpec);
            if ((mPrivateFlags & PFLAG_MEASURED_DIMENSION_SET) != PFLAG_MEASURED_DIMENSION_SET)
                throw new IllegalStateException(getClass().getName() + "#onMeasure() did not set the measured dimension by calling setMeasuredDimension()");
            mPrivateFlags |= PFLAG_LAYOUT_REQUIRED;
        }
        mOldWidthMeasureSpec = widthMeasureSpec;
        mOldHeightMeasureSpec = heightMeasureSpec;
    }
    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        setMeasuredDimension(getDefaultSize(getSuggestedMinimumWidth(), widthMeasureSpec), getDefaultSize(getSuggestedMinimumHeight(), heightMeasureSpec));
    }
    protected final void setMeasuredDimension(int measuredWidth, int measuredHeight) {
        mMeasuredWidth = measuredWidth; mMeasuredHeight = measuredHeight;
        mPrivateFlags |= PFLAG_MEASURED_DIMENSION_SET;
    }
    public final int getMeasuredWidth() { return mMeasuredWidth & MEASURED_SIZE_MASK; }
    public final int getMeasuredHeight() { return mMeasuredHeight & MEASURED_SIZE_MASK; }
    public final int getMeasuredWidthAndState() { return mMeasuredWidth; }
    public final int getMeasuredHeightAndState() { return mMeasuredHeight; }
    public final int getMeasuredState() { return (mMeasuredWidth & MEASURED_STATE_MASK) | ((mMeasuredHeight >> MEASURED_HEIGHT_STATE_SHIFT) & (MEASURED_STATE_MASK >> MEASURED_HEIGHT_STATE_SHIFT)); }
    public static int combineMeasuredStates(int curState, int newState) { return curState | newState; }
    public static int resolveSize(int size, int measureSpec) { return resolveSizeAndState(size, measureSpec, 0) & MEASURED_SIZE_MASK; }
    public static int resolveSizeAndState(int size, int measureSpec, int childMeasuredState) {
        int specMode = MeasureSpec.getMode(measureSpec), specSize = MeasureSpec.getSize(measureSpec);
        int result;
        switch (specMode) {
            case MeasureSpec.AT_MOST: result = specSize < size ? specSize | MEASURED_STATE_TOO_SMALL : size; break;
            case MeasureSpec.EXACTLY: result = specSize; break;
            default: result = size;
        }
        return result | (childMeasuredState & MEASURED_STATE_MASK);
    }
    public static int getDefaultSize(int size, int measureSpec) {
        int specMode = MeasureSpec.getMode(measureSpec), specSize = MeasureSpec.getSize(measureSpec);
        return specMode == MeasureSpec.AT_MOST || specMode == MeasureSpec.EXACTLY ? specSize : size;
    }
    protected int getSuggestedMinimumWidth() { return mBackground == null ? mMinWidth : Math.max(mMinWidth, mBackground.getMinimumWidth()); }
    protected int getSuggestedMinimumHeight() { return mBackground == null ? mMinHeight : Math.max(mMinHeight, mBackground.getMinimumHeight()); }
    public int getBaseline() { return -1; }

    // ------------------------------------------------------------------ layout
    public void layout(int l, int t, int r, int b) {
        int oldL = mLeft, oldT = mTop, oldB = mBottom, oldR = mRight;
        boolean changed = setFrame(l, t, r, b);
        if (changed || (mPrivateFlags & PFLAG_LAYOUT_REQUIRED) == PFLAG_LAYOUT_REQUIRED) {
            onLayout(changed, l, t, r, b);
            mPrivateFlags &= ~PFLAG_LAYOUT_REQUIRED;
            for (OnLayoutChangeListener li : mOnLayoutChangeListeners) li.onLayoutChange(this, l, t, r, b, oldL, oldT, oldR, oldB);
        }
        mPrivateFlags &= ~PFLAG_FORCE_LAYOUT;
        mPrivateFlags3 |= PFLAG_IS_LAID_OUT;
    }
    protected void onLayout(boolean changed, int left, int top, int right, int bottom) {}
    protected boolean setFrame(int left, int top, int right, int bottom) {
        boolean changed = false;
        if (mLeft != left || mRight != right || mTop != top || mBottom != bottom) {
            changed = true;
            int oldWidth = mRight - mLeft, oldHeight = mBottom - mTop;
            int newWidth = right - left, newHeight = bottom - top;
            boolean sizeChanged = newWidth != oldWidth || newHeight != oldHeight;
            int drawn = mPrivateFlags & PFLAG_DRAWN;
            invalidate();   // the old place (AOSP setFrame)
            mLeft = left; mTop = top; mRight = right; mBottom = bottom;
            mMatrixDirty = true;
            mPrivateFlags |= PFLAG_HAS_BOUNDS;
            if (sizeChanged) sizeChange(newWidth, newHeight, oldWidth, oldHeight);
            if (mVisibility == VISIBLE) { mPrivateFlags |= PFLAG_DRAWN; invalidate(); }   // the new place
            mPrivateFlags |= drawn;
        }
        return changed;
    }
    private void sizeChange(int newWidth, int newHeight, int oldWidth, int oldHeight) {
        onSizeChanged(newWidth, newHeight, oldWidth, oldHeight);
        if (mBackground != null) mBackground.setBounds(0, 0, newWidth, newHeight);
    }
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {}
    public boolean isLaidOut() { return (mPrivateFlags3 & PFLAG_IS_LAID_OUT) != 0; }
    public void requestLayout() {
        mPrivateFlags |= PFLAG_FORCE_LAYOUT;
        mPrivateFlags |= PFLAG_INVALIDATED;
        if (mParent != null && !mParent.isLayoutRequested()) mParent.requestLayout();
    }
    public void forceLayout() { mPrivateFlags |= PFLAG_FORCE_LAYOUT | PFLAG_INVALIDATED; }
    public boolean isLayoutRequested() { return (mPrivateFlags & PFLAG_FORCE_LAYOUT) == PFLAG_FORCE_LAYOUT; }
    public void addOnLayoutChangeListener(OnLayoutChangeListener l) { if (!mOnLayoutChangeListeners.contains(l)) mOnLayoutChangeListeners.add(l); }
    public void removeOnLayoutChangeListener(OnLayoutChangeListener l) { mOnLayoutChangeListeners.remove(l); }
    public ViewGroup.LayoutParams getLayoutParams() { return mLayoutParams; }
    public void setLayoutParams(ViewGroup.LayoutParams params) {
        if (params == null) throw new NullPointerException("Layout parameters cannot be null");
        mLayoutParams = params;
        if (mParent instanceof ViewGroup vg) vg.onSetLayoutParams(this, params);
        requestLayout();
    }

    // ------------------------------------------------------------------ invalidate
    /**
     * Android's invalidate on a hardware-accelerated window (View.invalidateInternal, then ViewGroup.onDescendantInvalidated up
     * to the root): it reaches the window only if this view was drawn since its last invalidate (or was never invalidated). A
     * view nobody drew (robolectric-compat's windows never draw, as under Robolectric) so gets no frame from an invalidate; one
     * a test drew by hand does.
     */
    public void invalidate() {
        if (mVisibility != VISIBLE) return;   // skipInvalidate (the shim has no view Animations)
        boolean drawnWithBounds = (mPrivateFlags & (PFLAG_DRAWN | PFLAG_HAS_BOUNDS)) == (PFLAG_DRAWN | PFLAG_HAS_BOUNDS);
        if (!drawnWithBounds && (mPrivateFlags & PFLAG_INVALIDATED) != 0) return;
        mPrivateFlags &= ~PFLAG_DRAWN;
        mPrivateFlags |= PFLAG_DIRTY | PFLAG_INVALIDATED;
        if (mAttachInfo == null) return;
        for (ViewParent p = mParent; p instanceof View pv; p = pv.mParent) pv.mPrivateFlags |= PFLAG_DIRTY;
        mAttachInfo.root.scheduleDraw();
    }
    public void invalidate(Rect dirty) { invalidate(); }
    public void invalidate(int l, int t, int r, int b) { invalidate(); }
    void invalidateParent() { if (mParent instanceof View p) p.invalidate(); else invalidate(); }
    public void postInvalidate() { post(this::invalidate); }
    public void postInvalidate(int left, int top, int right, int bottom) { postInvalidate(); }
    public void postInvalidateDelayed(long delayMilliseconds) { postDelayed(this::invalidate, delayMilliseconds); }
    public void postInvalidateOnAnimation() { postOnAnimation(this::invalidate); }
    public void postInvalidateOnAnimation(int l, int t, int r, int b) { postInvalidateOnAnimation(); }
    public boolean isDirty() { return (mPrivateFlags & PFLAG_DIRTY) != 0; }

    // ------------------------------------------------------------------ posting
    public boolean post(Runnable action) {
        if (mAttachInfo != null) return mAttachInfo.handler.post(action);
        runQueue().add(new Object[]{action, 0L});
        return true;
    }
    public boolean postDelayed(Runnable action, long delayMillis) {
        if (mAttachInfo != null) return mAttachInfo.handler.postDelayed(action, delayMillis);
        runQueue().add(new Object[]{action, delayMillis});
        return true;
    }
    public void postOnAnimation(Runnable action) {
        if (mAttachInfo != null) Choreographer.getInstance().postCallback(Choreographer.CALLBACK_ANIMATION, action, null);
        else runQueue().add(new Object[]{action, 0L});
    }
    public void postOnAnimationDelayed(Runnable action, long delayMillis) {
        if (mAttachInfo != null) Choreographer.getInstance().postCallbackDelayed(Choreographer.CALLBACK_ANIMATION, action, null, delayMillis);
        else runQueue().add(new Object[]{action, delayMillis});
    }
    public boolean removeCallbacks(Runnable action) {
        if (action != null) {
            if (mAttachInfo != null) {
                mAttachInfo.handler.removeCallbacks(action);
                Choreographer.getInstance().removeCallbacks(Choreographer.CALLBACK_ANIMATION, action, null);
            }
            if (mRunQueue != null) mRunQueue.removeIf(o -> o[0] == action);
        }
        return true;
    }
    private List<Object[]> runQueue() { if (mRunQueue == null) mRunQueue = new ArrayList<>(); return mRunQueue; }
    public void cancelPendingInputEvents() { removeTapCallback(); removeLongPressCallback(); }

    // ------------------------------------------------------------------ attach
    void dispatchAttachedToWindow(AttachInfo info, int visibility) {
        mAttachInfo = info;
        if (mFloatingTreeObserver != null) { info.treeObserver.merge(mFloatingTreeObserver); mFloatingTreeObserver = null; }
        if (mRunQueue != null) {
            List<Object[]> q = mRunQueue; mRunQueue = null;
            for (Object[] o : q) info.handler.postDelayed((Runnable) o[0], (Long) o[1]);
        }
        onAttachedToWindow();
        for (OnAttachStateChangeListener l : mOnAttachStateChangeListeners) l.onViewAttachedToWindow(this);
        int vis = info.windowVisibility;
        if (vis != GONE) onWindowVisibilityChanged(vis);
        if (isShownInternal()) onVisibilityAggregated(vis == VISIBLE);
        refreshDrawableState();
    }
    void dispatchDetachedFromWindow() {
        if (mAttachInfo != null) {
            int vis = mAttachInfo.windowVisibility;
            if (vis != GONE) { onWindowVisibilityChanged(GONE); if (isShownInternal()) onVisibilityAggregated(false); }
        }
        cancelPendingInputEvents();
        onDetachedFromWindow();
        for (OnAttachStateChangeListener l : mOnAttachStateChangeListeners) l.onViewDetachedFromWindow(this);
        if (mAnimator != null) mAnimator.cancel();
        mAttachInfo = null;
    }
    protected void onAttachedToWindow() {}
    protected void onDetachedFromWindow() {}
    public void addOnAttachStateChangeListener(OnAttachStateChangeListener l) { mOnAttachStateChangeListeners.add(l); }
    public void removeOnAttachStateChangeListener(OnAttachStateChangeListener l) { mOnAttachStateChangeListeners.remove(l); }
    protected void onFinishInflate() {}
    protected void onConfigurationChanged(android.content.res.Configuration newConfig) {}
    void dispatchConfigurationChanged(android.content.res.Configuration c) { onConfigurationChanged(c); }

    // ------------------------------------------------------------------ draw
    /** drawn: an invalidate reaches the window again (see invalidate()) */
    private void markDrawn() { mPrivateFlags = (mPrivateFlags & ~(PFLAG_DIRTY | PFLAG_INVALIDATED)) | PFLAG_DRAWN; }

    public void draw(Canvas canvas) {
        markDrawn();
        drawBackground(canvas);
        onDraw(canvas);
        dispatchDraw(canvas);
        onDrawForeground(canvas);
    }
    private void drawBackground(Canvas canvas) {
        Drawable bg = mBackground;
        if (bg == null) return;
        bg.setBounds(0, 0, getWidth(), getHeight());
        if ((mScrollX | mScrollY) == 0) bg.draw(canvas);
        else { canvas.translate(mScrollX, mScrollY); bg.draw(canvas); canvas.translate(-mScrollX, -mScrollY); }
    }
    public void onDrawForeground(Canvas canvas) {
        if (mForeground != null) { mForeground.setBounds(0, 0, getWidth(), getHeight()); mForeground.draw(canvas); }
    }
    protected void onDraw(Canvas canvas) {}
    protected void dispatchDraw(Canvas canvas) {}
    boolean skipDraw() { return mWillNotDraw && mBackground == null && mForeground == null; }

    /** a child drawn by its parent (AOSP's View.draw(Canvas, ViewGroup, long), software path) */
    boolean draw(Canvas canvas, ViewGroup parent, long drawingTime) {
        computeScroll();
        int sx = mScrollX, sy = mScrollY;
        int restoreTo = canvas.save();
        canvas.translate(mLeft - sx, mTop - sy);
        float alpha = mAlpha * mTransitionAlpha;
        if (!hasIdentityMatrix()) {
            canvas.translate(sx, sy);
            canvas.concat(getMatrix());
            canvas.translate(-sx, -sy);
        }
        if (alpha < 1f) {
            int multipliedAlpha = (int) (255 * alpha);
            if (!onSetAlpha(multipliedAlpha)) {
                if (alpha <= 0f) { canvas.restoreToCount(restoreTo); return false; }
                canvas.saveLayerAlpha(sx, sy, sx + getWidth(), sy + getHeight(), multipliedAlpha);
            }
        }
        if (parent.getClipChildren()) canvas.clipRect(sx, sy, sx + getWidth(), sy + getHeight());
        if (mClipBounds != null) canvas.clipRect(mClipBounds);
        if (mClipToOutline && mOutlineProvider != null) {
            Outline o = new Outline();
            mOutlineProvider.getOutline(this, o);
            if (!o.isEmpty()) { canvas.translate(sx, sy); android.graphics.Path p = o.toPath(); canvas.translate(-sx, -sy); canvas.save(); canvas.translate(sx, sy); canvas.clipPath(p); canvas.translate(-sx, -sy); }
        }
        if (mLayerType == LAYER_TYPE_SOFTWARE || mLayerType == LAYER_TYPE_HARDWARE) {
            if (mLayerPaint != null) canvas.saveLayer(sx, sy, sx + getWidth(), sy + getHeight(), mLayerPaint);
        }
        if (skipDraw()) { markDrawn(); dispatchDraw(canvas); }
        else draw(canvas);
        canvas.restoreToCount(restoreTo);
        return false;
    }

    // ------------------------------------------------------------------ input
    public boolean dispatchTouchEvent(MotionEvent event) {
        boolean result = false;
        int actionMasked = event.getActionMasked();
        if (actionMasked == MotionEvent.ACTION_DOWN) stopNestedScroll();
        if (mOnTouchListener != null && mEnabled && mOnTouchListener.onTouch(this, event)) result = true;
        if (!result && onTouchEvent(event)) result = true;
        return result;
    }
    public void stopNestedScroll() {}
    public boolean onTouchEvent(MotionEvent event) {
        float x = event.getX(), y = event.getY();
        int action = event.getActionMasked();
        boolean clickable = mClickable || mLongClickable || mContextClickable;
        if (!mEnabled) {
            if (action == MotionEvent.ACTION_UP && (mPrivateFlags & PFLAG_PRESSED) != 0) setPressed(false);
            mPrivateFlags &= ~PFLAG_PREPRESSED;
            return clickable;
        }
        if (!clickable) return false;
        switch (action) {
            case MotionEvent.ACTION_UP: {
                boolean prepressed = (mPrivateFlags & PFLAG_PREPRESSED) != 0;
                if ((mPrivateFlags & PFLAG_PRESSED) != 0 || prepressed) {
                    boolean focusTaken = false;
                    if (mFocusable && mFocusableInTouchMode && !isFocused()) focusTaken = requestFocus();
                    if (prepressed) setPressed(true);
                    if (!mHasPerformedLongPress) {
                        removeLongPressCallback();
                        if (!focusTaken) {
                            if (mPerformClick == null) mPerformClick = new PerformClick();
                            if (!post(mPerformClick)) performClick();
                        }
                    }
                    if (mUnsetPressedState == null) mUnsetPressedState = new UnsetPressedState();
                    if (prepressed) postDelayed(mUnsetPressedState, ViewConfiguration.getPressedStateDuration());
                    else if (!post(mUnsetPressedState)) mUnsetPressedState.run();
                    removeTapCallback();
                }
                break;
            }
            case MotionEvent.ACTION_DOWN: {
                mHasPerformedLongPress = false;
                mLastTouchDownX = x; mLastTouchDownY = y;
                if (isInScrollingContainer()) {
                    mPrivateFlags |= PFLAG_PREPRESSED;
                    if (mPendingCheckForTap == null) mPendingCheckForTap = new CheckForTap();
                    postDelayed(mPendingCheckForTap, ViewConfiguration.getTapTimeout());
                } else {
                    setPressed(true);
                    checkForLongClick(0);
                }
                break;
            }
            case MotionEvent.ACTION_CANCEL:
                setPressed(false);
                removeTapCallback();
                removeLongPressCallback();
                mHasPerformedLongPress = false;
                mPrivateFlags &= ~PFLAG_PREPRESSED;
                break;
            case MotionEvent.ACTION_MOVE:
                if (!pointInView(x, y, mTouchSlop)) {
                    removeTapCallback();
                    removeLongPressCallback();
                    if ((mPrivateFlags & PFLAG_PRESSED) != 0) setPressed(false);
                    mPrivateFlags &= ~PFLAG_PREPRESSED;
                }
                break;
            default: break;
        }
        return true;
    }
    public boolean pointInView(float localX, float localY, float slop) {
        return localX >= -slop && localY >= -slop && localX < ((mRight - mLeft) + slop) && localY < ((mBottom - mTop) + slop);
    }
    boolean isInScrollingContainer() {
        ViewParent p = mParent;
        while (p instanceof ViewGroup vg) {
            if (vg.shouldDelayChildPressedState()) return true;
            p = vg.getParent();
        }
        return false;
    }
    private void checkForLongClick(long delayOffset) {
        if (mLongClickable) {
            mHasPerformedLongPress = false;
            if (mPendingCheckForLongPress == null) mPendingCheckForLongPress = new CheckForLongPress();
            postDelayed(mPendingCheckForLongPress, ViewConfiguration.getLongPressTimeout() - delayOffset);
        }
    }
    private void removeLongPressCallback() { if (mPendingCheckForLongPress != null) removeCallbacks(mPendingCheckForLongPress); }
    private void removeTapCallback() { if (mPendingCheckForTap != null) { mPrivateFlags &= ~PFLAG_PREPRESSED; removeCallbacks(mPendingCheckForTap); } }
    private final class CheckForLongPress implements Runnable {
        @Override public void run() { if (isPressed() && mParent != null) { if (performLongClick()) mHasPerformedLongPress = true; } }
    }
    private final class CheckForTap implements Runnable {
        @Override public void run() { mPrivateFlags &= ~PFLAG_PREPRESSED; setPressed(true); checkForLongClick(ViewConfiguration.getTapTimeout()); }
    }
    private final class PerformClick implements Runnable { @Override public void run() { performClick(); } }
    private final class UnsetPressedState implements Runnable { @Override public void run() { setPressed(false); } }

    public boolean performClick() {
        if (mOnClickListener != null) { playSoundEffect(0); mOnClickListener.onClick(this); return true; }
        return false;
    }
    public boolean callOnClick() { if (mOnClickListener != null) { mOnClickListener.onClick(this); return true; } return false; }
    public boolean performLongClick() { return mOnLongClickListener != null && mOnLongClickListener.onLongClick(this); }
    public boolean performLongClick(float x, float y) { return performLongClick(); }
    public boolean performContextClick() { return false; }
    public void setOnClickListener(OnClickListener l) { if (!mClickable) mClickable = true; mOnClickListener = l; }
    public boolean hasOnClickListeners() { return mOnClickListener != null; }
    public void setOnLongClickListener(OnLongClickListener l) { if (!mLongClickable) mLongClickable = true; mOnLongClickListener = l; }
    public void setOnTouchListener(OnTouchListener l) { mOnTouchListener = l; }
    public void setOnKeyListener(OnKeyListener l) { mOnKeyListener = l; }
    public void setOnGenericMotionListener(OnGenericMotionListener l) { mOnGenericMotionListener = l; }
    public boolean onInterceptHoverEvent(MotionEvent event) { return false; }
    public boolean onHoverEvent(MotionEvent event) { return false; }
    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        if (mOnGenericMotionListener != null && mEnabled && mOnGenericMotionListener.onGenericMotion(this, event)) return true;
        return onGenericMotionEvent(event);
    }
    public boolean onGenericMotionEvent(MotionEvent event) { return false; }
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (mOnKeyListener != null && mEnabled && mOnKeyListener.onKey(this, event.getKeyCode(), event)) return true;
        return event.dispatch(this, null, this);
    }
    public boolean dispatchKeyEventPreIme(KeyEvent event) { return onKeyPreIme(event.getKeyCode(), event); }
    public boolean onKeyPreIme(int keyCode, KeyEvent event) { return false; }
    public boolean dispatchKeyShortcutEvent(KeyEvent event) { return false; }
    @Override public boolean onKeyDown(int keyCode, KeyEvent event) {
        if ((keyCode == KeyEvent.KEYCODE_DPAD_CENTER || keyCode == KeyEvent.KEYCODE_ENTER) && mEnabled && (mClickable || mLongClickable) && event.getRepeatCount() == 0) {
            setPressed(true);
            return true;
        }
        return false;
    }
    @Override public boolean onKeyLongPress(int keyCode, KeyEvent event) { return false; }
    @Override public boolean onKeyUp(int keyCode, KeyEvent event) {
        if ((keyCode == KeyEvent.KEYCODE_DPAD_CENTER || keyCode == KeyEvent.KEYCODE_ENTER) && mEnabled && isPressed()) {
            setPressed(false);
            return performClick();
        }
        return false;
    }
    @Override public boolean onKeyMultiple(int keyCode, int repeatCount, KeyEvent event) { return false; }
    public boolean onCheckIsTextEditor() { return false; }

    // ------------------------------------------------------------------ animation
    public ViewPropertyAnimator animate() { if (mAnimator == null) mAnimator = new ViewPropertyAnimator(this); return mAnimator; }
    public void clearAnimation() { if (mAnimator != null) mAnimator.cancel(); }

    // ------------------------------------------------------------------ misc
    public void bringToFront() { if (mParent != null) mParent.bringChildToFront(this); }
    public boolean dispatchNestedPreScroll(int dx, int dy, int[] consumed, int[] offsetInWindow) { return false; }
    public void setSystemGestureExclusionRects(List<Rect> rects) {}
    public void setAutofillHints(String... hints) {}
    public void setScrollContainer(boolean isScrollContainer) {}
    public void onWindowSystemUiVisibilityChanged(int visible) {}
    public void setOnSystemUiVisibilityChangeListener(OnSystemUiVisibilityChangeListener l) {}
    public boolean isOpaque() { return false; }
    public void setFilterTouchesWhenObscured(boolean enabled) {}
    public boolean showContextMenu() { return false; }
    protected android.os.Parcelable onSaveInstanceState() { return null; }
    protected void onRestoreInstanceState(android.os.Parcelable state) {}

    @Override public String toString() {
        return getClass().getName() + '{' + Integer.toHexString(System.identityHashCode(this)) + ' ' + (mVisibility == VISIBLE ? 'V' : mVisibility == INVISIBLE ? 'I' : 'G')
            + ' ' + mLeft + ',' + mTop + '-' + mRight + ',' + mBottom + (mId != NO_ID ? " #" + Integer.toHexString(mId) : "") + '}';
    }
}
