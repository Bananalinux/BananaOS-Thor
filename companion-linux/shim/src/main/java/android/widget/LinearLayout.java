package android.widget;

import android.content.Context;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;

/**
 * android.widget.LinearLayout as AOSP's (targetSdk >= M): the measure pass, the weight pass sharing the remaining space,
 * cross-axis match-parent children re-measured, gravity in both axes. No dividers, no baseline alignment (the companion uses
 * neither).
 */
public class LinearLayout extends ViewGroup {
    public static final int HORIZONTAL = 0, VERTICAL = 1;
    public static final int SHOW_DIVIDER_NONE = 0, SHOW_DIVIDER_BEGINNING = 1, SHOW_DIVIDER_MIDDLE = 2, SHOW_DIVIDER_END = 4;

    public static class LayoutParams extends MarginLayoutParams {
        public float weight;
        public int gravity = -1;
        public LayoutParams(int width, int height) { super(width, height); }
        public LayoutParams(int width, int height, float weight) { super(width, height); this.weight = weight; }
        public LayoutParams(ViewGroup.LayoutParams p) { super(p); }
        public LayoutParams(MarginLayoutParams source) { super(source); }
        public LayoutParams(LayoutParams source) { super(source); weight = source.weight; gravity = source.gravity; }
        public LayoutParams(Context c, android.util.AttributeSet attrs) { super(c, attrs); }
        protected LayoutParams() {}
    }

    private int orientation = HORIZONTAL;
    private int gravity = Gravity.START | Gravity.TOP;
    private float weightSum = -1f;
    private int totalLength;
    private boolean useLargestChild;

    protected LinearLayout() { super(); }
    public LinearLayout(Context context) { super(context); }
    public LinearLayout(Context context, android.util.AttributeSet attrs) { super(context); }
    public LinearLayout(Context context, android.util.AttributeSet attrs, int defStyleAttr) { super(context); }

    public void setOrientation(int o) { if (orientation != o) { orientation = o; requestLayout(); } }
    public int getOrientation() { return orientation; }
    public void setGravity(int g) {
        if (gravity != g) {
            if ((g & Gravity.RELATIVE_HORIZONTAL_GRAVITY_MASK) == 0) g |= Gravity.START;
            if ((g & Gravity.VERTICAL_GRAVITY_MASK) == 0) g |= Gravity.TOP;
            gravity = g;
            requestLayout();
        }
    }
    public int getGravity() { return gravity; }
    public void setHorizontalGravity(int h) { setGravity((gravity & ~Gravity.RELATIVE_HORIZONTAL_GRAVITY_MASK) | (h & Gravity.RELATIVE_HORIZONTAL_GRAVITY_MASK)); }
    public void setVerticalGravity(int v) { setGravity((gravity & ~Gravity.VERTICAL_GRAVITY_MASK) | (v & Gravity.VERTICAL_GRAVITY_MASK)); }
    public float getWeightSum() { return weightSum; }
    public void setWeightSum(float w) { weightSum = Math.max(0f, w); }
    public void setBaselineAligned(boolean b) {}
    public void setMeasureWithLargestChildEnabled(boolean enabled) { useLargestChild = enabled; }
    public void setShowDividers(int showDividers) {}
    public void setDividerDrawable(android.graphics.drawable.Drawable d) {}
    @Override public boolean shouldDelayChildPressedState() { return false; }

    @Override protected LayoutParams generateDefaultLayoutParams() {
        return orientation == HORIZONTAL ? new LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT) : new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT);
    }
    @Override protected boolean checkLayoutParams(ViewGroup.LayoutParams p) { return p instanceof LayoutParams; }
    @Override protected ViewGroup.LayoutParams generateLayoutParams(ViewGroup.LayoutParams lp) {
        if (lp instanceof LayoutParams l) return new LayoutParams(l);
        if (lp instanceof MarginLayoutParams m) return new LayoutParams(m);
        return new LayoutParams(lp);
    }
    @Override public LayoutParams generateLayoutParams(android.util.AttributeSet attrs) { return new LayoutParams(getContext(), attrs); }

    @Override protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        if (orientation == VERTICAL) measure(true, widthMeasureSpec, heightMeasureSpec);
        else measure(false, widthMeasureSpec, heightMeasureSpec);
    }

    /** measureVertical / measureHorizontal, written once for both axes ("main" = the orientation's axis) */
    private void measure(boolean vertical, int widthMeasureSpec, int heightMeasureSpec) {
        int mainSpec = vertical ? heightMeasureSpec : widthMeasureSpec, crossSpec = vertical ? widthMeasureSpec : heightMeasureSpec;
        totalLength = 0;
        int maxCross = 0, childState = 0, alternativeMaxCross = 0, weightedMaxCross = 0;
        boolean allFillParent = true;
        float totalWeight = 0;
        int count = getChildCount();
        int mainMode = MeasureSpec.getMode(mainSpec), crossMode = MeasureSpec.getMode(crossSpec);
        boolean matchCross = false, skippedMeasure = false;
        int largestChildLength = Integer.MIN_VALUE, consumedExcessSpace = 0;
        int padMain = vertical ? getPaddingTop() + getPaddingBottom() : getPaddingLeft() + getPaddingRight();

        for (int i = 0; i < count; i++) {
            View child = getChildAt(i);
            if (child == null || child.getVisibility() == GONE) continue;
            LayoutParams lp = (LayoutParams) child.getLayoutParams();
            int mainSize = vertical ? lp.height : lp.width, crossSize = vertical ? lp.width : lp.height;
            int mainMargins = vertical ? lp.topMargin + lp.bottomMargin : lp.leftMargin + lp.rightMargin;
            int crossMargins = vertical ? lp.leftMargin + lp.rightMargin : lp.topMargin + lp.bottomMargin;
            totalWeight += lp.weight;
            boolean useExcessSpace = mainSize == 0 && lp.weight > 0;
            if (mainMode == MeasureSpec.EXACTLY && useExcessSpace) {
                totalLength = Math.max(totalLength, totalLength + mainMargins);
                skippedMeasure = true;
            } else {
                if (useExcessSpace) { if (vertical) lp.height = LayoutParams.WRAP_CONTENT; else lp.width = LayoutParams.WRAP_CONTENT; }
                int usedMain = totalWeight == 0 ? totalLength : 0;
                if (vertical) measureChildWithMargins(child, widthMeasureSpec, 0, heightMeasureSpec, usedMain);
                else measureChildWithMargins(child, widthMeasureSpec, usedMain, heightMeasureSpec, 0);
                int childLength = vertical ? child.getMeasuredHeight() : child.getMeasuredWidth();
                if (useExcessSpace) {
                    if (vertical) lp.height = 0; else lp.width = 0;
                    consumedExcessSpace += childLength;
                }
                totalLength = Math.max(totalLength, totalLength + childLength + mainMargins);
                if (useLargestChild) largestChildLength = Math.max(childLength, largestChildLength);
            }
            boolean matchCrossLocally = false;
            if (crossMode != MeasureSpec.EXACTLY && crossSize == LayoutParams.MATCH_PARENT) { matchCross = true; matchCrossLocally = true; }
            int measuredCross = (vertical ? child.getMeasuredWidth() : child.getMeasuredHeight()) + crossMargins;
            maxCross = Math.max(maxCross, measuredCross);
            childState = combineMeasuredStates(childState, child.getMeasuredState());
            allFillParent = allFillParent && crossSize == LayoutParams.MATCH_PARENT;
            if (lp.weight > 0) weightedMaxCross = Math.max(weightedMaxCross, matchCrossLocally ? crossMargins : measuredCross);
            else alternativeMaxCross = Math.max(alternativeMaxCross, matchCrossLocally ? crossMargins : measuredCross);
        }

        if (useLargestChild && (mainMode == MeasureSpec.AT_MOST || mainMode == MeasureSpec.UNSPECIFIED)) {
            totalLength = 0;
            for (int i = 0; i < count; i++) {
                View child = getChildAt(i);
                if (child == null || child.getVisibility() == GONE) continue;
                LayoutParams lp = (LayoutParams) child.getLayoutParams();
                int mainMargins = vertical ? lp.topMargin + lp.bottomMargin : lp.leftMargin + lp.rightMargin;
                totalLength = Math.max(totalLength, totalLength + largestChildLength + mainMargins);
            }
        }

        totalLength += padMain;
        int mainLength = Math.max(totalLength, vertical ? getSuggestedMinimumHeight() : getSuggestedMinimumWidth());
        int mainSizeAndState = resolveSizeAndState(mainLength, mainSpec, 0);
        mainLength = mainSizeAndState & MEASURED_SIZE_MASK;
        int remainingExcess = mainLength - totalLength + consumedExcessSpace;
        if (skippedMeasure || (remainingExcess != 0 && totalWeight > 0.0f)) {
            float remainingWeightSum = weightSum > 0.0f ? weightSum : totalWeight;
            totalLength = 0;
            for (int i = 0; i < count; i++) {
                View child = getChildAt(i);
                if (child == null || child.getVisibility() == GONE) continue;
                LayoutParams lp = (LayoutParams) child.getLayoutParams();
                int mainSize = vertical ? lp.height : lp.width, crossSize = vertical ? lp.width : lp.height;
                int mainMargins = vertical ? lp.topMargin + lp.bottomMargin : lp.leftMargin + lp.rightMargin;
                int crossMargins = vertical ? lp.leftMargin + lp.rightMargin : lp.topMargin + lp.bottomMargin;
                float childWeight = lp.weight;
                if (childWeight > 0) {
                    int share = (int) (childWeight * remainingExcess / remainingWeightSum);
                    remainingExcess -= share;
                    remainingWeightSum -= childWeight;
                    int childLength;
                    if (useLargestChild && mainMode != MeasureSpec.EXACTLY) childLength = largestChildLength;
                    else if (mainSize == 0) childLength = share;
                    else childLength = (vertical ? child.getMeasuredHeight() : child.getMeasuredWidth()) + share;
                    int childMainSpec = MeasureSpec.makeMeasureSpec(Math.max(0, childLength), MeasureSpec.EXACTLY);
                    int padCross = vertical ? getPaddingLeft() + getPaddingRight() : getPaddingTop() + getPaddingBottom();
                    int childCrossSpec = getChildMeasureSpec(crossSpec, padCross + crossMargins, crossSize);
                    if (vertical) child.measure(childCrossSpec, childMainSpec); else child.measure(childMainSpec, childCrossSpec);
                    childState = combineMeasuredStates(childState, child.getMeasuredState() & (vertical ? (MEASURED_STATE_MASK >> MEASURED_HEIGHT_STATE_SHIFT) : MEASURED_STATE_MASK));
                }
                int measuredCross = (vertical ? child.getMeasuredWidth() : child.getMeasuredHeight()) + crossMargins;
                maxCross = Math.max(maxCross, measuredCross);
                boolean matchCrossLocally = crossMode != MeasureSpec.EXACTLY && crossSize == LayoutParams.MATCH_PARENT;
                alternativeMaxCross = Math.max(alternativeMaxCross, matchCrossLocally ? crossMargins : measuredCross);
                allFillParent = allFillParent && crossSize == LayoutParams.MATCH_PARENT;
                totalLength = Math.max(totalLength, totalLength + (vertical ? child.getMeasuredHeight() : child.getMeasuredWidth()) + mainMargins);
            }
            totalLength += padMain;
        } else {
            alternativeMaxCross = Math.max(alternativeMaxCross, weightedMaxCross);
            if (useLargestChild && mainMode != MeasureSpec.EXACTLY) {
                for (int i = 0; i < count; i++) {
                    View child = getChildAt(i);
                    if (child == null || child.getVisibility() == GONE) continue;
                    LayoutParams lp = (LayoutParams) child.getLayoutParams();
                    if (lp.weight > 0) {
                        int ms = MeasureSpec.makeMeasureSpec(largestChildLength, MeasureSpec.EXACTLY);
                        int cs = MeasureSpec.makeMeasureSpec(vertical ? child.getMeasuredWidth() : child.getMeasuredHeight(), MeasureSpec.EXACTLY);
                        if (vertical) child.measure(cs, ms); else child.measure(ms, cs);
                    }
                }
            }
        }
        if (!allFillParent && crossMode != MeasureSpec.EXACTLY) maxCross = alternativeMaxCross;
        maxCross += vertical ? getPaddingLeft() + getPaddingRight() : getPaddingTop() + getPaddingBottom();
        maxCross = Math.max(maxCross, vertical ? getSuggestedMinimumWidth() : getSuggestedMinimumHeight());
        if (vertical) setMeasuredDimension(resolveSizeAndState(maxCross, widthMeasureSpec, childState), mainSizeAndState);
        else setMeasuredDimension(mainSizeAndState | (childState & MEASURED_STATE_MASK), resolveSizeAndState(maxCross, heightMeasureSpec, childState << MEASURED_HEIGHT_STATE_SHIFT));
        if (matchCross) forceUniformCross(vertical, count, vertical ? heightMeasureSpec : widthMeasureSpec);
    }

    private void forceUniformCross(boolean vertical, int count, int mainSpec) {
        int uniform = MeasureSpec.makeMeasureSpec(vertical ? getMeasuredWidth() : getMeasuredHeight(), MeasureSpec.EXACTLY);
        for (int i = 0; i < count; i++) {
            View child = getChildAt(i);
            if (child == null || child.getVisibility() == GONE) continue;
            LayoutParams lp = (LayoutParams) child.getLayoutParams();
            if ((vertical ? lp.width : lp.height) == LayoutParams.MATCH_PARENT) {
                if (vertical) {
                    int old = lp.height; lp.height = child.getMeasuredHeight();
                    measureChildWithMargins(child, uniform, 0, mainSpec, 0);
                    lp.height = old;
                } else {
                    int old = lp.width; lp.width = child.getMeasuredWidth();
                    measureChildWithMargins(child, mainSpec, 0, uniform, 0);
                    lp.width = old;
                }
            }
        }
    }

    @Override protected void onLayout(boolean changed, int l, int t, int r, int b) {
        if (orientation == VERTICAL) layoutVertical(l, t, r, b); else layoutHorizontal(l, t, r, b);
    }

    void layoutVertical(int left, int top, int right, int bottom) {
        int paddingLeft = getPaddingLeft();
        int width = right - left;
        int childRight = width - getPaddingRight();
        int childSpace = width - paddingLeft - getPaddingRight();
        int count = getChildCount();
        int majorGravity = gravity & Gravity.VERTICAL_GRAVITY_MASK;
        int minorGravity = gravity & Gravity.RELATIVE_HORIZONTAL_GRAVITY_MASK;
        int childTop;
        switch (majorGravity) {
            case Gravity.BOTTOM: childTop = getPaddingTop() + bottom - top - totalLength; break;
            case Gravity.CENTER_VERTICAL: childTop = getPaddingTop() + (bottom - top - totalLength) / 2; break;
            default: childTop = getPaddingTop();
        }
        for (int i = 0; i < count; i++) {
            View child = getChildAt(i);
            if (child == null || child.getVisibility() == GONE) continue;
            int cw = child.getMeasuredWidth(), ch = child.getMeasuredHeight();
            LayoutParams lp = (LayoutParams) child.getLayoutParams();
            int g = lp.gravity < 0 ? minorGravity : lp.gravity;
            int absoluteGravity = Gravity.getAbsoluteGravity(g, getLayoutDirection());
            int childLeft;
            switch (absoluteGravity & Gravity.HORIZONTAL_GRAVITY_MASK) {
                case Gravity.CENTER_HORIZONTAL: childLeft = paddingLeft + ((childSpace - cw) / 2) + lp.leftMargin - lp.rightMargin; break;
                case Gravity.RIGHT: childLeft = childRight - cw - lp.rightMargin; break;
                default: childLeft = paddingLeft + lp.leftMargin;
            }
            childTop += lp.topMargin;
            child.layout(childLeft, childTop, childLeft + cw, childTop + ch);
            childTop += ch + lp.bottomMargin;
        }
    }

    void layoutHorizontal(int left, int top, int right, int bottom) {
        int paddingTop = getPaddingTop();
        int height = bottom - top;
        int childBottom = height - getPaddingBottom();
        int childSpace = height - paddingTop - getPaddingBottom();
        int count = getChildCount();
        int majorGravity = gravity & Gravity.RELATIVE_HORIZONTAL_GRAVITY_MASK;
        int minorGravity = gravity & Gravity.VERTICAL_GRAVITY_MASK;
        int childLeft;
        switch (Gravity.getAbsoluteGravity(majorGravity, getLayoutDirection())) {
            case Gravity.RIGHT: childLeft = getPaddingLeft() + right - left - totalLength; break;
            case Gravity.CENTER_HORIZONTAL: childLeft = getPaddingLeft() + (right - left - totalLength) / 2; break;
            default: childLeft = getPaddingLeft();
        }
        for (int i = 0; i < count; i++) {
            View child = getChildAt(i);
            if (child == null || child.getVisibility() == GONE) continue;
            int cw = child.getMeasuredWidth(), ch = child.getMeasuredHeight();
            LayoutParams lp = (LayoutParams) child.getLayoutParams();
            int g = lp.gravity < 0 ? minorGravity : lp.gravity;
            int childTop;
            switch (g & Gravity.VERTICAL_GRAVITY_MASK) {
                case Gravity.CENTER_VERTICAL: childTop = paddingTop + ((childSpace - ch) / 2) + lp.topMargin - lp.bottomMargin; break;
                case Gravity.BOTTOM: childTop = childBottom - ch - lp.bottomMargin; break;
                default: childTop = paddingTop + lp.topMargin;
            }
            childLeft += lp.leftMargin;
            child.layout(childLeft, childTop, childLeft + cw, childTop + ch);
            childLeft += cw + lp.rightMargin;
        }
    }
}
