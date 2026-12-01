package android.widget;

import android.content.Context;
import android.view.View;
import android.view.ViewGroup;

public abstract class AdapterView<T extends Adapter> extends ViewGroup {
    public static final int ITEM_VIEW_TYPE_IGNORE = -1, ITEM_VIEW_TYPE_HEADER_OR_FOOTER = -2, INVALID_POSITION = -1;
    public static final long INVALID_ROW_ID = Long.MIN_VALUE;

    public interface OnItemClickListener { void onItemClick(AdapterView<?> parent, View view, int position, long id); }
    public interface OnItemLongClickListener { boolean onItemLongClick(AdapterView<?> parent, View view, int position, long id); }
    public interface OnItemSelectedListener { void onItemSelected(AdapterView<?> parent, View view, int position, long id); void onNothingSelected(AdapterView<?> parent); }

    int mFirstPosition;
    private OnItemClickListener mOnItemClickListener;
    private OnItemLongClickListener mOnItemLongClickListener;
    private View mEmptyView;

    protected AdapterView() { super(); }
    public AdapterView(Context context) { super(context); }

    public abstract T getAdapter();
    public abstract void setAdapter(T adapter);
    public abstract View getSelectedView();
    public abstract void setSelection(int position);

    public void setOnItemClickListener(OnItemClickListener listener) { mOnItemClickListener = listener; }
    public final OnItemClickListener getOnItemClickListener() { return mOnItemClickListener; }
    public void setOnItemLongClickListener(OnItemLongClickListener listener) { if (!isLongClickable()) setLongClickable(true); mOnItemLongClickListener = listener; }
    public boolean performItemClick(View view, int position, long id) {
        if (mOnItemClickListener != null) { playSoundEffect(0); mOnItemClickListener.onItemClick(this, view, position, id); return true; }
        return false;
    }
    boolean performItemLongClick(View view, int position, long id) { return mOnItemLongClickListener != null && mOnItemLongClickListener.onItemLongClick(this, view, position, id); }
    public int getFirstVisiblePosition() { return mFirstPosition; }
    public int getLastVisiblePosition() { return mFirstPosition + getChildCount() - 1; }
    public int getCount() { T a = getAdapter(); return a == null ? 0 : a.getCount(); }
    public Object getItemAtPosition(int position) { T a = getAdapter(); return (a == null || position < 0) ? null : a.getItem(position); }
    public long getItemIdAtPosition(int position) { T a = getAdapter(); return (a == null || position < 0) ? INVALID_ROW_ID : a.getItemId(position); }
    public int getPositionForView(View view) {
        View listItem = view;
        while (listItem.getParent() != this) { if (!(listItem.getParent() instanceof View v)) return INVALID_POSITION; listItem = v; }
        int i = indexOfChild(listItem);
        return i < 0 ? INVALID_POSITION : mFirstPosition + i;
    }
    public void setEmptyView(View emptyView) { mEmptyView = emptyView; }
    public View getEmptyView() { return mEmptyView; }
    public int getSelectedItemPosition() { return INVALID_POSITION; }
    public Object getSelectedItem() { return null; }

    @Override public void addView(View child) { throw new UnsupportedOperationException("addView(View) is not supported in AdapterView"); }
    @Override public void addView(View child, int index) { throw new UnsupportedOperationException("addView(View, int) is not supported in AdapterView"); }
    @Override public void addView(View child, LayoutParams params) { throw new UnsupportedOperationException("addView(View, LayoutParams) is not supported in AdapterView"); }
    @Override public void addView(View child, int index, LayoutParams params) { throw new UnsupportedOperationException("addView(View, int, LayoutParams) is not supported in AdapterView"); }
    @Override public void removeView(View child) { throw new UnsupportedOperationException("removeView(View) is not supported in AdapterView"); }
    @Override public void removeAllViews() { throw new UnsupportedOperationException("removeAllViews() is not supported in AdapterView"); }
    @Override public void setOnClickListener(OnClickListener l) { throw new RuntimeException("Don't call setOnClickListener for an AdapterView. You probably want setOnItemClickListener instead"); }
    @Override public void setFocusable(int focusable) { super.setFocusable(focusable); }
    @Override public void setFocusableInTouchMode(boolean focusable) { super.setFocusableInTouchMode(focusable); }
}
