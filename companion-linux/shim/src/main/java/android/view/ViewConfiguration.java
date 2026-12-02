package android.view;

import android.content.Context;

/** Android's ViewConfiguration values (touch slop 8 dp, long press 400 ms, tap 100 ms, double tap 300 ms...). */
public class ViewConfiguration {
    private static final int TOUCH_SLOP = 8, DOUBLE_TAP_SLOP = 100, PAGING_TOUCH_SLOP = 16, MINIMUM_FLING_VELOCITY = 50, MAXIMUM_FLING_VELOCITY = 8000,
        WINDOW_TOUCH_SLOP = 16, EDGE_SLOP = 12, FADING_EDGE_LENGTH = 12, SCROLLBAR_SIZE = 4, OVERSCROLL_DISTANCE = 0, OVERFLING_DISTANCE = 6;
    private final float density;

    public ViewConfiguration() { density = 1f; }
    private ViewConfiguration(float density) { this.density = density; }

    public static ViewConfiguration get(Context context) { return new ViewConfiguration(context.getResources().getDisplayMetrics().density); }

    private int dp(int v) { return (int) (density * v + 0.5f); }
    public int getScaledTouchSlop() { return dp(TOUCH_SLOP); }
    public int getScaledHoverSlop() { return dp(TOUCH_SLOP) / 2; }
    public int getScaledPagingTouchSlop() { return dp(PAGING_TOUCH_SLOP); }
    public int getScaledDoubleTapSlop() { return dp(DOUBLE_TAP_SLOP); }
    public int getScaledWindowTouchSlop() { return dp(WINDOW_TOUCH_SLOP); }
    public int getScaledEdgeSlop() { return dp(EDGE_SLOP); }
    public int getScaledMinimumFlingVelocity() { return dp(MINIMUM_FLING_VELOCITY); }
    public int getScaledMaximumFlingVelocity() { return dp(MAXIMUM_FLING_VELOCITY); }
    public int getScaledFadingEdgeLength() { return dp(FADING_EDGE_LENGTH); }
    public int getScaledScrollBarSize() { return dp(SCROLLBAR_SIZE); }
    public int getScaledOverscrollDistance() { return dp(OVERSCROLL_DISTANCE); }
    public int getScaledOverflingDistance() { return dp(OVERFLING_DISTANCE); }
    public boolean hasPermanentMenuKey() { return false; }

    public static int getTouchSlop() { return TOUCH_SLOP; }
    public static int getLongPressTimeout() { return 400; }
    public static int getTapTimeout() { return 100; }
    public static int getJumpTapTimeout() { return 500; }
    public static int getDoubleTapTimeout() { return 300; }
    public static int getDoubleTapMinTime() { return 40; }
    public static int getPressedStateDuration() { return 64; }
    public static int getKeyRepeatTimeout() { return getLongPressTimeout(); }
    public static int getKeyRepeatDelay() { return 50; }
    public static int getScrollBarFadeDuration() { return 250; }
    public static int getScrollDefaultDelay() { return 300; }
    public static long getZoomControlsTimeout() { return 3000; }
    public static long getGlobalActionKeyTimeout() { return 500; }
    public static int getMultiPressTimeout() { return 300; }
}
