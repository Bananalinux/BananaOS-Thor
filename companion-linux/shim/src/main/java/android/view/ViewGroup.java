package android.view;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.Rect;
import android.graphics.RectF;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/**
 * android.view.ViewGroup as AOSP's: children drawn in Z order (then index), clipped to the group by default; touch dispatched
 * through touch targets with onInterceptTouchEvent, requestDisallowInterceptTouchEvent and split multi-touch; a child's touch
 * coordinates offset by scroll and frame and mapped through its inverse transform; getChildMeasureSpec as Android's.
 */
public abstract class ViewGroup extends View implements ViewParent, ViewManager {
    public static final int FOCUS_BEFORE_DESCENDANTS = 0x20000, FOCUS_AFTER_DESCENDANTS = 0x40000, FOCUS_BLOCK_DESCENDANTS = 0x60000;
    public static final int PERSISTENT_NO_CACHE = 0, LAYOUT_MODE_CLIP_BOUNDS = 0;

    public static class LayoutParams {
        public static final int FILL_PARENT = -1, MATCH_PARENT = -1, WRAP_CONTENT = -2;
        public int width, height;
        public LayoutParams(int width, int height) { this.width = width; this.height = height; }
        public LayoutParams(LayoutParams source) { this.width = source.width; this.height = source.height; }
        public LayoutParams(Context c, android.util.AttributeSet attrs) { this(WRAP_CONTENT, WRAP_CONTENT); }
        protected LayoutParams() {}
        public void resolveLayoutDirection(int layoutDirection) {}
        @Override public String toString() { return getClass().getSimpleName() + "{width=" + width + ", height=" + height + "}"; }
    }

    public static class MarginLayoutParams extends LayoutParams {
        public int leftMargin, topMargin, rightMargin, bottomMargin;
        private int startMargin = Integer.MIN_VALUE, endMargin = Integer.MIN_VALUE;
        protected MarginLayoutParams() {}
        public MarginLayoutParams(int width, int height) { super(width, height); }
        public MarginLayoutParams(MarginLayoutParams source) {
            super(source);
            leftMargin = source.leftMargin; topMargin = source.topMargin; rightMargin = source.rightMargin; bottomMargin = source.bottomMargin;
        }
        public MarginLayoutParams(LayoutParams source) { super(source); }
        public MarginLayoutParams(Context c, android.util.AttributeSet attrs) { super(c, attrs); }
        public void setMargins(int left, int top, int right, int bottom) { leftMargin = left; topMargin = top; rightMargin = right; bottomMargin = bottom; }
        public void setMarginStart(int start) { startMargin = start; leftMargin = start; }
        public void setMarginEnd(int end) { endMargin = end; rightMargin = end; }
        public int getMarginStart() { return startMargin != Integer.MIN_VALUE ? startMargin : leftMargin; }
        public int getMarginEnd() { return endMargin != Integer.MIN_VALUE ? endMargin : rightMargin; }
        public void setLayoutDirection(int d) {}
    }

    public interface OnHierarchyChangeListener {
        void onChildViewAdded(View parent, View child);
        void onChildViewRemoved(View parent, View child);
    }

    final ArrayList<View> mChildren = new ArrayList<>();
    private boolean mClipChildren = true, mClipToPadding = true;
    private boolean mDisallowIntercept;
    private boolean mSplitMotionEvents = true;
    private boolean mChildrenDrawingOrder;
    private int mDescendantFocusability = FOCUS_BEFORE_DESCENDANTS;
    private View mFocused;
    private OnHierarchyChangeListener mHierarchyListener;
    private boolean mSuppressLayout;

    /** a child receiving a pointer stream (AOSP's TouchTarget) */
    private static final class TouchTarget {
        View child; int pointerIdBits; TouchTarget next;
        TouchTarget(View c, int bits) { child = c; pointerIdBits = bits; }
    }
    private TouchTarget mFirstTouchTarget;

    protected ViewGroup() { this((Context) null); }

    public ViewGroup(Context context) {
        super(context);
        setWillNotDraw(true);
    }
    public ViewGroup(Context context, android.util.AttributeSet attrs) { this(context); }
    public ViewGroup(Context context, android.util.AttributeSet attrs, int defStyleAttr) { this(context); }

    // ------------------------------------------------------------------ children
    public int getChildCount() { return mChildren.size(); }
    public View getChildAt(int index) { return index < 0 || index >= mChildren.size() ? null : mChildren.get(index); }
    public int indexOfChild(View child) { return mChildren.indexOf(child); }

    public void addView(View child) { addView(child, -1); }
    public void addView(View child, int index) {
        if (child == null) throw new IllegalArgumentException("Cannot add a null child view to a ViewGroup");
        LayoutParams params = child.getLayoutParams();
        if (params == null) {
            params = generateDefaultLayoutParams();
            if (params == null) throw new IllegalArgumentException("generateDefaultLayoutParams() cannot return null");
        }
        addView(child, index, params);
    }
    public void addView(View child, int width, int height) {
        LayoutParams params = generateDefaultLayoutParams();
        params.width = width; params.height = height;
        addView(child, -1, params);
    }
    @Override public void addView(View child, LayoutParams params) { addView(child, -1, params); }
    public void addView(View child, int index, LayoutParams params) {
        requestLayout();
        invalidate();
        addViewInner(child, index, params, false);
    }
    protected boolean addViewInLayout(View child, int index, LayoutParams params) { return addViewInLayout(child, index, params, false); }
    protected boolean addViewInLayout(View child, int index, LayoutParams params, boolean preventRequestLayout) {
        child.mParent = null;
        addViewInner(child, index, params, preventRequestLayout);
        return true;
    }
    private void addViewInner(View child, int index, LayoutParams params, boolean preventRequestLayout) {
        if (child.getParent() != null)
            throw new IllegalStateException("The specified child already has a parent. You must call removeView() on the child's parent first.");
        if (!checkLayoutParams(params)) params = generateLayoutParams(params);
        child.mLayoutParams = params;
        if (index < 0) index = mChildren.size();
        mChildren.add(index, child);
        child.mParent = this;
        if (!preventRequestLayout) child.mPrivateFlags |= PFLAG_FORCE_LAYOUT;
        if (child.hasFocus()) requestChildFocus(child, child.findFocus());
        if (mAttachInfo != null) child.dispatchAttachedToWindow(mAttachInfo, mVisibility);
        onViewAdded(child);
        if (mHierarchyListener != null) mHierarchyListener.onChildViewAdded(this, child);
    }
    protected void onViewAdded(View child) {}
    protected void onViewRemoved(View child) {}
    public void setOnHierarchyChangeListener(OnHierarchyChangeListener listener) { mHierarchyListener = listener; }

    @Override public void removeView(View view) { if (removeViewInternal(view)) { requestLayout(); invalidate(); } }
    public void removeViewInLayout(View view) { removeViewInternal(view); }
    public void removeViewAt(int index) { View v = getChildAt(index); if (v != null) removeView(v); }
    public void removeViews(int start, int count) { for (int i = start + count - 1; i >= start; i--) removeViewInternal(mChildren.get(i)); requestLayout(); invalidate(); }
    public void removeAllViews() { removeAllViewsInLayout(); requestLayout(); invalidate(); }
    public void removeAllViewsInLayout() { for (int i = mChildren.size() - 1; i >= 0; i--) removeViewInternal(mChildren.get(i)); }
    public void removeViewsInLayout(int start, int count) { for (int i = start + count - 1; i >= start; i--) removeViewInternal(mChildren.get(i)); }
    public void detachViewFromParent(View child) { mChildren.remove(child); child.mParent = null; }
    public void attachViewToParent(View child, int index, LayoutParams params) {
        child.mLayoutParams = params; if (index < 0) index = mChildren.size(); mChildren.add(index, child); child.mParent = this;
    }
    private boolean removeViewInternal(View view) {
        int index = mChildren.indexOf(view);
        if (index < 0) return false;
        if (mFocused == view) { view.clearFocusInternal(); mFocused = null; }
        cancelTouchTarget(view);
        if (view.mAttachInfo != null) view.dispatchDetachedFromWindow();
        mChildren.remove(index);
        view.mParent = null;
        onViewRemoved(view);
        if (mHierarchyListener != null) mHierarchyListener.onChildViewRemoved(this, view);
        return true;
    }
    @Override public void bringChildToFront(View child) {
        int index = mChildren.indexOf(child);
        if (index >= 0) { mChildren.remove(index); mChildren.add(child); requestLayout(); invalidate(); }
    }
    @Override public void updateViewLayout(View view, LayoutParams params) { view.setLayoutParams(params); }
    void onSetLayoutParams(View child, LayoutParams params) {}
    void onChildVisibilityChanged(View child, int oldVisibility, int newVisibility) {
        if (newVisibility != VISIBLE && mFocused == child) child.clearFocus();
    }

    protected LayoutParams generateDefaultLayoutParams() { return new LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT); }
    protected LayoutParams generateLayoutParams(LayoutParams p) { return p; }
    public LayoutParams generateLayoutParams(android.util.AttributeSet attrs) { return generateDefaultLayoutParams(); }
    protected boolean checkLayoutParams(LayoutParams p) { return p != null; }

    @Override <T extends View> T findViewTraversal(int id) {
        if (id == mId) { @SuppressWarnings("unchecked") T t = (T) this; return t; }
        for (View v : mChildren) { T r = v.findViewTraversal(id); if (r != null) return r; }
        return null;
    }
    @Override <T extends View> T findViewWithTagTraversal(Object tag) {
        if (tag != null && tag.equals(mTag)) { @SuppressWarnings("unchecked") T t = (T) this; return t; }
        for (View v : mChildren) { T r = v.findViewWithTagTraversal(tag); if (r != null) return r; }
        return null;
    }

    // ------------------------------------------------------------------ flags
    public boolean getClipChildren() { return mClipChildren; }
    public void setClipChildren(boolean clipChildren) { mClipChildren = clipChildren; invalidate(); }
    public boolean getClipToPadding() { return mClipToPadding; }
    public void setClipToPadding(boolean clipToPadding) { mClipToPadding = clipToPadding; invalidate(); }
    public void setMotionEventSplittingEnabled(boolean split) { mSplitMotionEvents = split; }
    public boolean isMotionEventSplittingEnabled() { return mSplitMotionEvents; }
    protected void setChildrenDrawingOrderEnabled(boolean enabled) { mChildrenDrawingOrder = enabled; }
    protected boolean isChildrenDrawingOrderEnabled() { return mChildrenDrawingOrder; }
    protected int getChildDrawingOrder(int childCount, int drawingPosition) { return drawingPosition; }
    public final int getChildDrawingOrder(int drawingPosition) { return getChildDrawingOrder(getChildCount(), drawingPosition); }
    public void setDescendantFocusability(int focusability) { mDescendantFocusability = focusability; }
    public int getDescendantFocusability() { return mDescendantFocusability; }
    public boolean shouldDelayChildPressedState() { return true; }
    public void setAddStatesFromChildren(boolean addsStates) {}
    public void suppressLayout(boolean suppress) { mSuppressLayout = suppress; if (!suppress) requestLayout(); }
    public boolean isLayoutSuppressed() { return mSuppressLayout; }
    public void setTouchscreenBlocksFocus(boolean b) {}
    public void setLayoutMode(int layoutMode) {}
    public void setPersistentDrawingCache(int drawingCacheToKeep) {}
    public void setAlwaysDrawnWithCacheEnabled(boolean always) {}
    public void setTransitionGroup(boolean isTransitionGroup) {}

    // ------------------------------------------------------------------ attach / state propagation
    @Override void dispatchAttachedToWindow(AttachInfo info, int visibility) {
        super.dispatchAttachedToWindow(info, visibility);
        for (View c : new ArrayList<>(mChildren)) c.dispatchAttachedToWindow(info, combineVisibility(visibility, c.getVisibility()));
    }
    @Override void dispatchDetachedFromWindow() {
        cancelAndClearTouchTargets();
        for (View c : new ArrayList<>(mChildren)) c.dispatchDetachedFromWindow();
        super.dispatchDetachedFromWindow();
    }
    private static int combineVisibility(int a, int b) { return Math.max(a, b); }
    @Override boolean dispatchVisibilityAggregated(boolean isVisible) {
        isVisible = super.dispatchVisibilityAggregated(isVisible);
        for (View c : mChildren) if (c.getVisibility() == VISIBLE) c.dispatchVisibilityAggregated(isVisible);
        return isVisible;
    }
    @Override void dispatchVisibilityChanged(View changedView, int visibility) {
        super.dispatchVisibilityChanged(changedView, visibility);
        for (View c : new ArrayList<>(mChildren)) c.dispatchVisibilityChanged(changedView, visibility);
    }
    @Override void dispatchWindowVisibilityChanged(int visibility) {
        super.dispatchWindowVisibilityChanged(visibility);
        for (View c : new ArrayList<>(mChildren)) c.dispatchWindowVisibilityChanged(visibility);
    }
    @Override void dispatchWindowFocusChanged(boolean hasFocus) {
        super.dispatchWindowFocusChanged(hasFocus);
        for (View c : new ArrayList<>(mChildren)) c.dispatchWindowFocusChanged(hasFocus);
    }
    @Override void dispatchConfigurationChanged(android.content.res.Configuration c) {
        super.dispatchConfigurationChanged(c);
        for (View v : new ArrayList<>(mChildren)) v.dispatchConfigurationChanged(c);
    }
    @Override protected void dispatchSetPressed(boolean pressed) { for (View c : mChildren) if (!pressed || (!c.isClickable() && !c.isLongClickable())) if (c.mDuplicateParentState) c.setPressed(pressed); }
    @Override protected void dispatchSetSelected(boolean selected) { for (View c : mChildren) c.setSelected(selected); }
    @Override public void dispatchSetActivated(boolean activated) { for (View c : mChildren) c.setActivated(activated); }
    @Override public void jumpDrawablesToCurrentState() { super.jumpDrawablesToCurrentState(); for (View c : mChildren) c.jumpDrawablesToCurrentState(); }
    @Override public void setEnabled(boolean enabled) { super.setEnabled(enabled); }

    // ------------------------------------------------------------------ focus
    @Override public boolean hasFocus() { return isFocused() || mFocused != null; }
    @Override public View findFocus() { if (isFocused()) return this; return mFocused != null ? mFocused.findFocus() : null; }
    public View getFocusedChild() { return mFocused; }
    @Override public void requestChildFocus(View child, View focused) {
        if (mDescendantFocusability == FOCUS_BLOCK_DESCENDANTS) return;
        if (isFocused()) { mPrivateFlags &= ~PFLAG_FOCUSED; onFocusChanged(false, 0, null); }
        if (mFocused != child) { if (mFocused != null) mFocused.clearFocusInternal(); mFocused = child; }
        if (mParent != null) mParent.requestChildFocus(this, focused);
    }
    @Override public void clearChildFocus(View child) { mFocused = null; if (mParent != null) mParent.clearChildFocus(this); }
    @Override public void clearFocus() { if (mFocused == null) super.clearFocus(); else { View f = mFocused; mFocused = null; f.clearFocus(); } }
    @Override void clearFocusInternal() { if (mFocused != null) { View f = mFocused; mFocused = null; f.clearFocusInternal(); } super.clearFocusInternal(); }
    @Override public boolean requestFocus(int direction, Rect previouslyFocusedRect) {
        switch (mDescendantFocusability) {
            case FOCUS_BLOCK_DESCENDANTS: return super.requestFocus(direction, previouslyFocusedRect);
            case FOCUS_BEFORE_DESCENDANTS: return super.requestFocus(direction, previouslyFocusedRect) || onRequestFocusInDescendants(direction, previouslyFocusedRect);
            default: return onRequestFocusInDescendants(direction, previouslyFocusedRect) || super.requestFocus(direction, previouslyFocusedRect);
        }
    }
    protected boolean onRequestFocusInDescendants(int direction, Rect previouslyFocusedRect) {
        for (View c : mChildren) if (c.getVisibility() == VISIBLE && c.requestFocus(direction, previouslyFocusedRect)) return true;
        return false;
    }
    public View focusSearch(View focused, int direction) { return mParent instanceof ViewGroup vg ? vg.focusSearch(focused, direction) : null; }
    @Override public boolean hasFocusable() {
        if (mVisibility != VISIBLE) return false;
        if (isFocusable()) return true;
        for (View c : mChildren) if (c.hasFocusable()) return true;
        return false;
    }

    // ------------------------------------------------------------------ layout
    @Override public final void layout(int l, int t, int r, int b) {
        if (!mSuppressLayout) super.layout(l, t, r, b);
        else mPrivateFlags |= PFLAG_LAYOUT_REQUIRED;
    }
    @Override protected abstract void onLayout(boolean changed, int l, int t, int r, int b);

    protected void measureChildren(int widthMeasureSpec, int heightMeasureSpec) {
        for (View c : mChildren) if (c.getVisibility() != GONE) measureChild(c, widthMeasureSpec, heightMeasureSpec);
    }
    protected void measureChild(View child, int parentWidthMeasureSpec, int parentHeightMeasureSpec) {
        LayoutParams lp = child.getLayoutParams();
        int cw = getChildMeasureSpec(parentWidthMeasureSpec, mPaddingLeft + mPaddingRight, lp.width);
        int ch = getChildMeasureSpec(parentHeightMeasureSpec, mPaddingTop + mPaddingBottom, lp.height);
        child.measure(cw, ch);
    }
    protected void measureChildWithMargins(View child, int parentWidthMeasureSpec, int widthUsed, int parentHeightMeasureSpec, int heightUsed) {
        MarginLayoutParams lp = (MarginLayoutParams) child.getLayoutParams();
        int cw = getChildMeasureSpec(parentWidthMeasureSpec, mPaddingLeft + mPaddingRight + lp.leftMargin + lp.rightMargin + widthUsed, lp.width);
        int ch = getChildMeasureSpec(parentHeightMeasureSpec, mPaddingTop + mPaddingBottom + lp.topMargin + lp.bottomMargin + heightUsed, lp.height);
        child.measure(cw, ch);
    }
    public static int getChildMeasureSpec(int spec, int padding, int childDimension) {
        int specMode = MeasureSpec.getMode(spec), specSize = MeasureSpec.getSize(spec);
        int size = Math.max(0, specSize - padding);
        int resultSize = 0, resultMode = 0;
        switch (specMode) {
            case MeasureSpec.EXACTLY:
                if (childDimension >= 0) { resultSize = childDimension; resultMode = MeasureSpec.EXACTLY; }
                else if (childDimension == LayoutParams.MATCH_PARENT) { resultSize = size; resultMode = MeasureSpec.EXACTLY; }
                else if (childDimension == LayoutParams.WRAP_CONTENT) { resultSize = size; resultMode = MeasureSpec.AT_MOST; }
                break;
            case MeasureSpec.AT_MOST:
                if (childDimension >= 0) { resultSize = childDimension; resultMode = MeasureSpec.EXACTLY; }
                else if (childDimension == LayoutParams.MATCH_PARENT) { resultSize = size; resultMode = MeasureSpec.AT_MOST; }
                else if (childDimension == LayoutParams.WRAP_CONTENT) { resultSize = size; resultMode = MeasureSpec.AT_MOST; }
                break;
            case MeasureSpec.UNSPECIFIED:
                if (childDimension >= 0) { resultSize = childDimension; resultMode = MeasureSpec.EXACTLY; }
                else if (childDimension == LayoutParams.MATCH_PARENT) { resultSize = size; resultMode = MeasureSpec.UNSPECIFIED; }
                else if (childDimension == LayoutParams.WRAP_CONTENT) { resultSize = size; resultMode = MeasureSpec.UNSPECIFIED; }
                break;
        }
        return MeasureSpec.makeMeasureSpec(resultSize, resultMode);
    }

    @Override public void requestLayout() { super.requestLayout(); }
    @Override public void onDescendantInvalidated(View child, View target) { invalidate(); }
    @Override public void invalidateChild(View child, Rect dirty) { invalidate(); }
    @Override public boolean requestChildRectangleOnScreen(View child, Rect rectangle, boolean immediate) { return false; }
    @Override public void childDrawableStateChanged(View child) {}
    @Override public void recomputeViewAttributes(View child) {}
    @Override public void focusableViewAvailable(View v) {}
    @Override public boolean getChildVisibleRect(View child, Rect r, android.graphics.Point offset) { return true; }

    public final void offsetDescendantRectToMyCoords(View descendant, Rect rect) { offsetRectBetweenParentAndChild(descendant, rect, true); }
    public final void offsetRectIntoDescendantCoords(View descendant, Rect rect) { offsetRectBetweenParentAndChild(descendant, rect, false); }
    void offsetRectBetweenParentAndChild(View descendant, Rect rect, boolean offsetFromChildToParent) {
        if (descendant == this) return;
        ViewParent theParent = descendant.mParent;
        while (theParent instanceof View && theParent != this) {
            if (offsetFromChildToParent) rect.offset(descendant.mLeft - descendant.mScrollX, descendant.mTop - descendant.mScrollY);
            else rect.offset(descendant.mScrollX - descendant.mLeft, descendant.mScrollY - descendant.mTop);
            descendant = (View) theParent;
            theParent = descendant.mParent;
        }
        if (theParent == this) {
            if (offsetFromChildToParent) rect.offset(descendant.mLeft - descendant.mScrollX, descendant.mTop - descendant.mScrollY);
            else rect.offset(descendant.mScrollX - descendant.mLeft, descendant.mScrollY - descendant.mTop);
        } else throw new IllegalArgumentException("parameter must be a descendant of this view");
    }

    // ------------------------------------------------------------------ draw
    /** children in drawing order: by Z (elevation + translationZ), then the custom order or the index */
    List<View> orderedChildren() {
        int n = mChildren.size();
        boolean anyZ = false;
        for (View c : mChildren) if (c.getZ() != 0f) { anyZ = true; break; }
        if (!anyZ && !mChildrenDrawingOrder) return mChildren;
        List<View> l = new ArrayList<>(n);
        for (int i = 0; i < n; i++) l.add(mChildren.get(mChildrenDrawingOrder ? getChildDrawingOrder(n, i) : i));
        if (anyZ) {
            List<View> sorted = new ArrayList<>(l);
            // stable insertion by Z, as buildOrderedChildList
            Collections.sort(sorted, (a, b) -> Float.compare(a.getZ(), b.getZ()));
            return sorted;
        }
        return l;
    }

    @Override protected void dispatchDraw(Canvas canvas) {
        boolean clipToPadding = mClipToPadding && (mPaddingLeft | mPaddingTop | mPaddingRight | mPaddingBottom) != 0;
        int saveCount = 0;
        if (clipToPadding) {
            saveCount = canvas.save();
            canvas.clipRect(mScrollX + mPaddingLeft, mScrollY + mPaddingTop, mScrollX + mRight - mLeft - mPaddingRight, mScrollY + mBottom - mTop - mPaddingBottom);
        }
        long drawingTime = getDrawingTime();
        for (View child : new ArrayList<>(orderedChildren())) {
            if (child.getVisibility() == VISIBLE) drawChild(canvas, child, drawingTime);
        }
        if (clipToPadding) canvas.restoreToCount(saveCount);
    }
    protected boolean drawChild(Canvas canvas, View child, long drawingTime) { return child.draw(canvas, this, drawingTime); }

    // ------------------------------------------------------------------ touch
    public boolean onInterceptTouchEvent(MotionEvent ev) { return false; }
    @Override public void requestDisallowInterceptTouchEvent(boolean disallowIntercept) {
        if (disallowIntercept == mDisallowIntercept) return;
        mDisallowIntercept = disallowIntercept;
        if (mParent != null) mParent.requestDisallowInterceptTouchEvent(disallowIntercept);
    }

    @Override public boolean dispatchTouchEvent(MotionEvent ev) {
        boolean handled = false;
        int action = ev.getAction();
        int actionMasked = action & MotionEvent.ACTION_MASK;
        if (actionMasked == MotionEvent.ACTION_DOWN) {
            cancelAndClearTouchTargets(ev);
            mDisallowIntercept = false;
        }
        boolean intercepted;
        if (actionMasked == MotionEvent.ACTION_DOWN || mFirstTouchTarget != null) {
            if (!mDisallowIntercept) { intercepted = onInterceptTouchEvent(ev); ev.setAction(action); }
            else intercepted = false;
        } else intercepted = true;
        boolean canceled = actionMasked == MotionEvent.ACTION_CANCEL;
        boolean split = mSplitMotionEvents;
        TouchTarget newTouchTarget = null;
        boolean alreadyDispatchedToNewTouchTarget = false;
        if (!canceled && !intercepted) {
            if (actionMasked == MotionEvent.ACTION_DOWN || (split && actionMasked == MotionEvent.ACTION_POINTER_DOWN)) {
                int actionIndex = ev.getActionIndex();
                int idBitsToAssign = split ? 1 << ev.getPointerId(actionIndex) : -1;
                removePointersFromTouchTargets(idBitsToAssign);
                int childrenCount = mChildren.size();
                if (childrenCount != 0) {
                    float x = ev.getX(actionIndex), y = ev.getY(actionIndex);
                    List<View> order = new ArrayList<>(orderedChildren());
                    for (int i = order.size() - 1; i >= 0; i--) {
                        View child = order.get(i);
                        if (child.getVisibility() != VISIBLE) continue;
                        if (!isTransformedTouchPointInView(x, y, child)) continue;
                        newTouchTarget = getTouchTarget(child);
                        if (newTouchTarget != null) { newTouchTarget.pointerIdBits |= idBitsToAssign; break; }
                        if (dispatchTransformedTouchEvent(ev, false, child, idBitsToAssign)) {
                            newTouchTarget = addTouchTarget(child, idBitsToAssign);
                            alreadyDispatchedToNewTouchTarget = true;
                            break;
                        }
                    }
                }
                if (newTouchTarget == null && mFirstTouchTarget != null) {
                    newTouchTarget = mFirstTouchTarget;
                    while (newTouchTarget.next != null) newTouchTarget = newTouchTarget.next;
                    newTouchTarget.pointerIdBits |= idBitsToAssign;
                }
            }
        }
        if (mFirstTouchTarget == null) {
            handled = dispatchTransformedTouchEvent(ev, canceled, null, -1);
        } else {
            TouchTarget predecessor = null;
            TouchTarget target = mFirstTouchTarget;
            while (target != null) {
                TouchTarget next = target.next;
                if (alreadyDispatchedToNewTouchTarget && target == newTouchTarget) handled = true;
                else {
                    boolean cancelChild = intercepted;
                    if (dispatchTransformedTouchEvent(ev, cancelChild, target.child, target.pointerIdBits)) handled = true;
                    if (cancelChild) {
                        if (predecessor == null) mFirstTouchTarget = next; else predecessor.next = next;
                        target = next;
                        continue;
                    }
                }
                predecessor = target;
                target = next;
            }
        }
        if (canceled || actionMasked == MotionEvent.ACTION_UP) {
            resetTouchState();
        } else if (split && actionMasked == MotionEvent.ACTION_POINTER_UP) {
            removePointersFromTouchTargets(1 << ev.getPointerId(ev.getActionIndex()));
        }
        return handled;
    }

    private void resetTouchState() { clearTouchTargets(); mDisallowIntercept = false; }
    private TouchTarget getTouchTarget(View child) { for (TouchTarget t = mFirstTouchTarget; t != null; t = t.next) if (t.child == child) return t; return null; }
    private TouchTarget addTouchTarget(View child, int bits) { TouchTarget t = new TouchTarget(child, bits); t.next = mFirstTouchTarget; mFirstTouchTarget = t; return t; }
    private void clearTouchTargets() { mFirstTouchTarget = null; }
    private void removePointersFromTouchTargets(int bits) {
        TouchTarget predecessor = null, target = mFirstTouchTarget;
        while (target != null) {
            TouchTarget next = target.next;
            if ((target.pointerIdBits & bits) != 0) {
                target.pointerIdBits &= ~bits;
                if (target.pointerIdBits == 0) {
                    if (predecessor == null) mFirstTouchTarget = next; else predecessor.next = next;
                    target = next;
                    continue;
                }
            }
            predecessor = target;
            target = next;
        }
    }
    private void cancelAndClearTouchTargets(MotionEvent event) {
        if (mFirstTouchTarget != null) {
            MotionEvent cancel = event == null ? MotionEvent.obtain(android.os.SystemClock.uptimeMillis(), android.os.SystemClock.uptimeMillis(), MotionEvent.ACTION_CANCEL, 0, 0, 0) : MotionEvent.obtain(event);
            cancel.setAction(MotionEvent.ACTION_CANCEL);
            for (TouchTarget t = mFirstTouchTarget; t != null; t = t.next) dispatchTransformedTouchEvent(cancel, true, t.child, t.pointerIdBits);
            clearTouchTargets();
        }
    }
    void cancelAndClearTouchTargets() { cancelAndClearTouchTargets(null); }
    private void cancelTouchTarget(View view) {
        TouchTarget predecessor = null, target = mFirstTouchTarget;
        while (target != null) {
            TouchTarget next = target.next;
            if (target.child == view) {
                if (predecessor == null) mFirstTouchTarget = next; else predecessor.next = next;
                long now = android.os.SystemClock.uptimeMillis();
                MotionEvent event = MotionEvent.obtain(now, now, MotionEvent.ACTION_CANCEL, 0.0f, 0.0f, 0);
                view.dispatchTouchEvent(event);
                return;
            }
            predecessor = target;
            target = next;
        }
    }

    protected boolean isTransformedTouchPointInView(float x, float y, View child) {
        float[] point = {x + mScrollX - child.mLeft, y + mScrollY - child.mTop};
        if (!child.hasIdentityMatrix()) child.getInverseMatrix().mapPoints(point);
        return child.pointInView(point[0], point[1], 0);
    }

    private boolean dispatchTransformedTouchEvent(MotionEvent event, boolean cancel, View child, int desiredPointerIdBits) {
        boolean handled;
        int oldAction = event.getAction();
        if (cancel || oldAction == MotionEvent.ACTION_CANCEL) {
            event.setAction(MotionEvent.ACTION_CANCEL);
            if (child == null) handled = super.dispatchTouchEvent(event);
            else {
                float ox = mScrollX - child.mLeft, oy = mScrollY - child.mTop;
                event.offsetLocation(ox, oy);
                handled = child.dispatchTouchEvent(event);
                event.offsetLocation(-ox, -oy);
            }
            event.setAction(oldAction);
            return handled;
        }
        int oldPointerIdBits = 0;
        for (int i = 0; i < event.getPointerCount(); i++) oldPointerIdBits |= 1 << event.getPointerId(i);
        int newPointerIdBits = oldPointerIdBits & desiredPointerIdBits;
        if (newPointerIdBits == 0) return false;
        MotionEvent transformed;
        if (newPointerIdBits == oldPointerIdBits) {
            if (child == null || child.hasIdentityMatrix()) {
                if (child == null) return super.dispatchTouchEvent(event);
                float ox = mScrollX - child.mLeft, oy = mScrollY - child.mTop;
                event.offsetLocation(ox, oy);
                handled = child.dispatchTouchEvent(event);
                event.offsetLocation(-ox, -oy);
                return handled;
            }
            transformed = MotionEvent.obtain(event);
        } else transformed = event.split(newPointerIdBits);
        if (child == null) handled = super.dispatchTouchEvent(transformed);
        else {
            transformed.offsetLocation(mScrollX - child.mLeft, mScrollY - child.mTop);
            if (!child.hasIdentityMatrix()) transformed.transform(child.getInverseMatrix());
            handled = child.dispatchTouchEvent(transformed);
        }
        return handled;
    }

    @Override public boolean dispatchGenericMotionEvent(MotionEvent event) {
        if (mFocused != null && mFocused.dispatchGenericMotionEvent(event)) return true;
        return super.dispatchGenericMotionEvent(event);
    }
    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        if (isFocused()) return super.dispatchKeyEvent(event);
        if (mFocused != null) return mFocused.dispatchKeyEvent(event);
        return false;
    }

    @Override public void setVisibility(int visibility) { super.setVisibility(visibility); }
}
