// Host stand-in (tests/preview only, never packaged): just enough of the Android class for MenuView, drawn with
// Java2D, so MenuView.onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.view;
public class MotionEvent {
    public static final int ACTION_DOWN = 0, ACTION_UP = 1, ACTION_MOVE = 2;
    private final int action;
    private final float x, y;
    public MotionEvent() { this(ACTION_DOWN, 0, 0); }
    /** a touch at (x, y) px (the films' taps and drags) */
    public MotionEvent(int action, float x, float y) { this.action = action; this.x = x; this.y = y; }
    public float getX() { return x; }
    public float getY() { return y; }
    public int getActionMasked() { return action; }
}
