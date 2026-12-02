package android.view;

public interface WindowInsetsController {
    int BEHAVIOR_DEFAULT = 1, BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE = 2;
    int APPEARANCE_LIGHT_STATUS_BARS = 8, APPEARANCE_LIGHT_NAVIGATION_BARS = 16;
    void hide(int types);
    void show(int types);
    int getSystemBarsBehavior();
    void setSystemBarsBehavior(int behavior);
    default void setSystemBarsAppearance(int appearance, int mask) {}
}
