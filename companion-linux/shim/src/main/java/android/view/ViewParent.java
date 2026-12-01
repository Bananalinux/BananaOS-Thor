package android.view;

import android.graphics.Rect;

public interface ViewParent {
    void requestLayout();
    boolean isLayoutRequested();
    void requestDisallowInterceptTouchEvent(boolean disallowIntercept);
    ViewParent getParent();
    default void invalidateChild(View child, Rect r) { onDescendantInvalidated(child, child); }
    default void onDescendantInvalidated(View child, View target) {}
    default boolean requestChildRectangleOnScreen(View child, Rect rectangle, boolean immediate) { return false; }
    default void requestChildFocus(View child, View focused) {}
    default void clearChildFocus(View child) {}
    default void childDrawableStateChanged(View child) {}
    default void bringChildToFront(View child) {}
    default boolean getChildVisibleRect(View child, Rect r, android.graphics.Point offset) { return true; }
    default void focusableViewAvailable(View v) {}
    default boolean showContextMenuForChild(View originalView) { return false; }
    default void recomputeViewAttributes(View child) {}
}
