// Host stand-in (tests/preview only, never packaged): just enough of the Android class for the views, drawn with
// Java2D, so their onDraw runs unchanged on the host (the preview renders, the allocation check, and the focus
// check's taps).
package android.view;
public class MotionEvent {
    public static final int ACTION_DOWN = 0, ACTION_UP = 1, ACTION_MOVE = 2;
    private final int action;
    private final float x, y;
    public MotionEvent() { this(ACTION_DOWN, 0, 0); }
    /** (host only: a touch at x, y) */
    public MotionEvent(int action, float x, float y) { this.action = action; this.x = x; this.y = y; }
    public float getX() { return x; }
    public float getY() { return y; }
    public int getActionMasked() { return action; }
}
