package android.view;

public interface ViewManager {
    default void addView(View view, ViewGroup.LayoutParams params) { throw new UnsupportedOperationException("shim: no extra windows"); }
    default void updateViewLayout(View view, ViewGroup.LayoutParams params) {}
    default void removeView(View view) {}
}
