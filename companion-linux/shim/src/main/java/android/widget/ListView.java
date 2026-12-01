package android.widget;

import android.content.Context;
import android.database.DataSetObserver;
import android.graphics.Canvas;
import android.graphics.drawable.Drawable;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * android.widget.ListView: every row measured at the list's width (rows recycled by view type), laid out top to bottom with the
 * divider between; the visible rows are the children. stackFromBottom keeps short content at the bottom and starts at the
 * end; transcript mode follows new rows when the end was showing; setSelection puts a row at the top (clamped to the end).
 */
public class ListView extends AbsListView {
    private ListAdapter adapter;
    private Drawable divider;
    private int dividerHeight;
    private final List<View> headers = new ArrayList<>(), footers = new ArrayList<>();
    private int scroll;                         // content offset of the viewport's top
    private int[] tops = new int[0], heights = new int[0];
    private int contentHeight;
    private int pendingSelection = -1, pendingSelectionTop;
    private boolean wasAtEnd = true, firstLayout = true;
    private final Map<Integer, List<View>> scrap = new HashMap<>();
    private final List<View> rowViews = new ArrayList<>();
    private final DataSetObserver observer = new DataSetObserver() {
        @Override public void onChanged() { dataChanged(); }
        @Override public void onInvalidated() { dataChanged(); }
    };

    protected ListView() { super(); }
    public ListView(Context context) { super(context); }
    public ListView(Context context, android.util.AttributeSet attrs) { super(context); }

    @Override public ListAdapter getAdapter() { return adapter; }
    @Override public void setAdapter(ListAdapter a) {
        if (adapter != null) adapter.unregisterDataSetObserver(observer);
        adapter = a;
        if (a != null) a.registerDataSetObserver(observer);
        scrap.clear(); rowViews.clear();
        removeAllViewsInLayout();
        scroll = 0; firstLayout = true;
        requestLayout(); invalidate();
    }
    @Override public View getSelectedView() { return null; }
    public Drawable getDivider() { return divider; }
    public void setDivider(Drawable d) { divider = d; dividerHeight = d == null ? 0 : Math.max(0, d.getIntrinsicHeight()); requestLayout(); invalidate(); }
    public int getDividerHeight() { return dividerHeight; }
    public void setDividerHeight(int height) { dividerHeight = height; requestLayout(); invalidate(); }
    public void addHeaderView(View v) { headers.add(v); }
    public void addFooterView(View v) { footers.add(v); }
    public void setItemsCanFocus(boolean b) {}
    public void setOverscrollFooter(Drawable d) {}

    private void dataChanged() {
        int max = maxScroll();
        wasAtEnd = scroll >= max - 1;
        requestLayout();
        invalidate();
    }

    @Override public void setSelection(int position) { setSelectionFromTop(position, 0); }
    public void setSelectionFromTop(int position, int y) { pendingSelection = position; pendingSelectionTop = y; requestLayout(); invalidate(); }
    public void smoothScrollToPosition(int position) {
        if (position < 0 || position >= heights.length) return;
        int viewH = innerHeight();
        int top = tops[position], bottom = top + heights[position];
        if (top < scroll) scrollToPos(top);
        else if (bottom > scroll + viewH) scrollToPos(bottom - viewH);
    }
    public void smoothScrollBy(int distance, int duration) { scrollToPos(scroll + distance); }

    private int innerHeight() { return Math.max(0, getHeight() - getPaddingTop() - getPaddingBottom()); }
    @Override int maxScroll() { return Math.max(0, contentHeight - innerHeight()); }
    @Override int scrollPos() { return scroll; }
    @Override void scrollToPos(int pos) {
        int clamped = Math.max(0, Math.min(pos, maxScroll()));
        if (clamped != scroll) { scroll = clamped; layoutRows(); invalidate(); invokeOnItemScrollListener(); }
    }

    private View obtainView(int position) {
        int type = adapter.getItemViewType(position);
        View convert = null;
        List<View> l = scrap.get(type);
        if (l != null && !l.isEmpty()) convert = l.remove(l.size() - 1);
        View v = adapter.getView(position, convert, this);
        ViewGroup.LayoutParams lp = v.getLayoutParams();
        if (!(lp instanceof AbsListView.LayoutParams)) {
            AbsListView.LayoutParams p = lp == null ? new AbsListView.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT) : new AbsListView.LayoutParams(lp);
            v.setLayoutParams(p);
        }
        ((AbsListView.LayoutParams) v.getLayoutParams()).viewType = type;
        return v;
    }

    private void recycleAll() {
        for (View v : rowViews) {
            ViewGroup.LayoutParams lp = v.getLayoutParams();
            int type = lp instanceof AbsListView.LayoutParams l ? l.viewType : 0;
            scrap.computeIfAbsent(type, k -> new ArrayList<>()).add(v);
        }
        rowViews.clear();
    }

    @Override protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        int w = MeasureSpec.getSize(widthMeasureSpec), h = MeasureSpec.getSize(heightMeasureSpec);
        int wm = MeasureSpec.getMode(widthMeasureSpec), hm = MeasureSpec.getMode(heightMeasureSpec);
        measureRows(wm == MeasureSpec.UNSPECIFIED ? 0 : w);
        int width = wm == MeasureSpec.UNSPECIFIED ? getPaddingLeft() + getPaddingRight() : w;
        int height = hm == MeasureSpec.EXACTLY ? h : Math.min(hm == MeasureSpec.AT_MOST ? h : Integer.MAX_VALUE, contentHeight + getPaddingTop() + getPaddingBottom());
        setMeasuredDimension(width, height);
    }

    /** measures every row at the content width: their tops and the content height */
    private void measureRows(int width) {
        int count = adapter == null ? 0 : adapter.getCount();
        tops = new int[count]; heights = new int[count];
        int childWidth = Math.max(0, width - getPaddingLeft() - getPaddingRight());
        int y = 0;
        recycleAll();
        for (int i = 0; i < count; i++) {
            View v = obtainView(i);
            ViewGroup.LayoutParams lp = v.getLayoutParams();
            int ws = lp.width >= 0 ? MeasureSpec.makeMeasureSpec(lp.width, MeasureSpec.EXACTLY) : MeasureSpec.makeMeasureSpec(childWidth, MeasureSpec.EXACTLY);
            int hs = lp.height >= 0 ? MeasureSpec.makeMeasureSpec(lp.height, MeasureSpec.EXACTLY) : MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED);
            v.measure(ws, hs);
            tops[i] = y; heights[i] = v.getMeasuredHeight();
            y += heights[i] + (i < count - 1 ? dividerHeight : 0);
            rowViews.add(v);
        }
        contentHeight = y;
    }

    @Override protected void onLayout(boolean changed, int l, int t, int r, int b) {
        if (adapter != null && (rowViews.size() != adapter.getCount() || isLayoutRequested() || changed)) measureRows(r - l);
        int max = maxScroll();
        if (pendingSelection >= 0 && pendingSelection < tops.length) { scroll = tops[pendingSelection] - pendingSelectionTop; pendingSelection = -1; }
        else if (firstLayout && mStackFromBottom) scroll = max;
        else if (mTranscriptMode == TRANSCRIPT_MODE_ALWAYS_SCROLL || (mTranscriptMode == TRANSCRIPT_MODE_NORMAL && wasAtEnd)) scroll = max;
        else if (mStackFromBottom && wasAtEnd) scroll = max;
        scroll = Math.max(0, Math.min(scroll, max));
        firstLayout = false;
        wasAtEnd = scroll >= max - 1;
        layoutRows();
        invokeOnItemScrollListener();
    }

    /** attaches the rows that show and lays them out at their places */
    private void layoutRows() {
        int count = tops.length;
        int viewH = innerHeight();
        int offset = getPaddingTop();
        // short content stacked from the bottom sits at the bottom of the list
        if (mStackFromBottom && contentHeight < viewH) offset += viewH - contentHeight;
        int first = -1, last = -1;
        for (int i = 0; i < count; i++) {
            int top = tops[i] - scroll, bottom = top + heights[i];
            if (bottom > 0 && top < viewH) { if (first < 0) first = i; last = i; }
        }
        removeAllViewsInLayout();
        if (first < 0) { mFirstPosition = 0; return; }
        mFirstPosition = first;
        for (int i = first; i <= last; i++) {
            View v = rowViews.get(i);
            addViewInLayout(v, -1, v.getLayoutParams(), true);
            int top = offset + tops[i] - scroll;
            v.layout(getPaddingLeft(), top, getPaddingLeft() + v.getMeasuredWidth(), top + v.getMeasuredHeight());
        }
    }

    @Override protected void dispatchDraw(Canvas canvas) {
        super.dispatchDraw(canvas);
        if (divider != null && dividerHeight > 0) {
            for (int i = 0; i < getChildCount() - 1; i++) {
                View c = getChildAt(i);
                divider.setBounds(getPaddingLeft(), c.getBottom(), getWidth() - getPaddingRight(), c.getBottom() + dividerHeight);
                divider.draw(canvas);
            }
        }
    }

    @Override public boolean dispatchKeyEvent(KeyEvent event) { return super.dispatchKeyEvent(event); }
    @Override public void onGlobalLayout() {}
    @Override public void onTouchModeChanged(boolean isInTouchMode) {}
}
