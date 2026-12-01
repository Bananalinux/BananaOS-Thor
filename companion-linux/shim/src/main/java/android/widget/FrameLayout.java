package android.widget;

import android.content.Context;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;

import java.util.ArrayList;

/** android.widget.FrameLayout: AOSP's measure (match-parent children re-measured exactly) and gravity layout. */
public class FrameLayout extends ViewGroup {
    private static final int DEFAULT_CHILD_GRAVITY = Gravity.TOP | Gravity.START;
    private boolean measureAllChildren;
    private final ArrayList<View> matchParentChildren = new ArrayList<>(1);

    public static class LayoutParams extends MarginLayoutParams {
        public static final int UNSPECIFIED_GRAVITY = -1;
        public int gravity = UNSPECIFIED_GRAVITY;
        public LayoutParams(int width, int height) { super(width, height); }
        public LayoutParams(int width, int height, int gravity) { super(width, height); this.gravity = gravity; }
        public LayoutParams(ViewGroup.LayoutParams source) { super(source); }
        public LayoutParams(MarginLayoutParams source) { super(source); }
        public LayoutParams(LayoutParams source) { super(source); gravity = source.gravity; }
        public LayoutParams(Context c, android.util.AttributeSet attrs) { super(c, attrs); }
        protected LayoutParams() {}
    }

    protected FrameLayout() { super(); }
    public FrameLayout(Context context) { super(context); }
    public FrameLayout(Context context, android.util.AttributeSet attrs) { super(context); }
    public FrameLayout(Context context, android.util.AttributeSet attrs, int defStyleAttr) { super(context); }

    public void setMeasureAllChildren(boolean measureAll) { measureAllChildren = measureAll; }
    public boolean getMeasureAllChildren() { return measureAllChildren; }
    public void setForegroundGravity(int foregroundGravity) {}

    @Override public boolean shouldDelayChildPressedState() { return false; }
    @Override protected LayoutParams generateDefaultLayoutParams() { return new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT); }
    @Override protected boolean checkLayoutParams(ViewGroup.LayoutParams p) { return p instanceof LayoutParams; }
    @Override protected ViewGroup.LayoutParams generateLayoutParams(ViewGroup.LayoutParams lp) {
        if (lp instanceof LayoutParams l) return new LayoutParams(l);
        if (lp instanceof MarginLayoutParams m) return new LayoutParams(m);
        return new LayoutParams(lp);
    }
    @Override public LayoutParams generateLayoutParams(android.util.AttributeSet attrs) { return new LayoutParams(getContext(), attrs); }

    @Override protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        int count = getChildCount();
        boolean measureMatchParentChildren = MeasureSpec.getMode(widthMeasureSpec) != MeasureSpec.EXACTLY || MeasureSpec.getMode(heightMeasureSpec) != MeasureSpec.EXACTLY;
        matchParentChildren.clear();
        int maxHeight = 0, maxWidth = 0, childState = 0;
        for (int i = 0; i < count; i++) {
            View child = getChildAt(i);
            if (measureAllChildren || child.getVisibility() != GONE) {
                measureChildWithMargins(child, widthMeasureSpec, 0, heightMeasureSpec, 0);
                LayoutParams lp = (LayoutParams) child.getLayoutParams();
                maxWidth = Math.max(maxWidth, child.getMeasuredWidth() + lp.leftMargin + lp.rightMargin);
                maxHeight = Math.max(maxHeight, child.getMeasuredHeight() + lp.topMargin + lp.bottomMargin);
                childState = combineMeasuredStates(childState, child.getMeasuredState());
                if (measureMatchParentChildren && (lp.width == LayoutParams.MATCH_PARENT || lp.height == LayoutParams.MATCH_PARENT)) matchParentChildren.add(child);
            }
        }
        maxWidth += getPaddingLeft() + getPaddingRight();
        maxHeight += getPaddingTop() + getPaddingBottom();
        maxHeight = Math.max(maxHeight, getSuggestedMinimumHeight());
        maxWidth = Math.max(maxWidth, getSuggestedMinimumWidth());
        setMeasuredDimension(resolveSizeAndState(maxWidth, widthMeasureSpec, childState),
            resolveSizeAndState(maxHeight, heightMeasureSpec, childState << MEASURED_HEIGHT_STATE_SHIFT));
        count = matchParentChildren.size();
        if (count > 1) {
            for (View child : matchParentChildren) {
                MarginLayoutParams lp = (MarginLayoutParams) child.getLayoutParams();
                int childWidthMeasureSpec, childHeightMeasureSpec;
                if (lp.width == LayoutParams.MATCH_PARENT) {
                    int width = Math.max(0, getMeasuredWidth() - getPaddingLeft() - getPaddingRight() - lp.leftMargin - lp.rightMargin);
                    childWidthMeasureSpec = MeasureSpec.makeMeasureSpec(width, MeasureSpec.EXACTLY);
                } else childWidthMeasureSpec = getChildMeasureSpec(widthMeasureSpec, getPaddingLeft() + getPaddingRight() + lp.leftMargin + lp.rightMargin, lp.width);
                if (lp.height == LayoutParams.MATCH_PARENT) {
                    int height = Math.max(0, getMeasuredHeight() - getPaddingTop() - getPaddingBottom() - lp.topMargin - lp.bottomMargin);
                    childHeightMeasureSpec = MeasureSpec.makeMeasureSpec(height, MeasureSpec.EXACTLY);
                } else childHeightMeasureSpec = getChildMeasureSpec(heightMeasureSpec, getPaddingTop() + getPaddingBottom() + lp.topMargin + lp.bottomMargin, lp.height);
                child.measure(childWidthMeasureSpec, childHeightMeasureSpec);
            }
        }
    }

    @Override protected void onLayout(boolean changed, int left, int top, int right, int bottom) { layoutChildren(left, top, right, bottom); }

    void layoutChildren(int left, int top, int right, int bottom) {
        int count = getChildCount();
        int parentLeft = getPaddingLeft(), parentRight = right - left - getPaddingRight();
        int parentTop = getPaddingTop(), parentBottom = bottom - top - getPaddingBottom();
        for (int i = 0; i < count; i++) {
            View child = getChildAt(i);
            if (child.getVisibility() == GONE) continue;
            LayoutParams lp = (LayoutParams) child.getLayoutParams();
            int width = child.getMeasuredWidth(), height = child.getMeasuredHeight();
            int gravity = lp.gravity;
            if (gravity == -1) gravity = DEFAULT_CHILD_GRAVITY;
            int absoluteGravity = Gravity.getAbsoluteGravity(gravity, getLayoutDirection());
            int verticalGravity = gravity & Gravity.VERTICAL_GRAVITY_MASK;
            int childLeft, childTop;
            switch (absoluteGravity & Gravity.HORIZONTAL_GRAVITY_MASK) {
                case Gravity.CENTER_HORIZONTAL: childLeft = parentLeft + (parentRight - parentLeft - width) / 2 + lp.leftMargin - lp.rightMargin; break;
                case Gravity.RIGHT: childLeft = parentRight - width - lp.rightMargin; break;
                default: childLeft = parentLeft + lp.leftMargin;
            }
            switch (verticalGravity) {
                case Gravity.CENTER_VERTICAL: childTop = parentTop + (parentBottom - parentTop - height) / 2 + lp.topMargin - lp.bottomMargin; break;
                case Gravity.BOTTOM: childTop = parentBottom - height - lp.bottomMargin; break;
                default: childTop = parentTop + lp.topMargin;
            }
            child.layout(childLeft, childTop, childLeft + width, childTop + height);
        }
    }

    @Override public CharSequence getAccessibilityClassName() { return FrameLayout.class.getName(); }
}
