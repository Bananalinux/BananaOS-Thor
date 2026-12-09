// Host stand-in (tests/preview only, never packaged): just enough of the Android class for MenuView, drawn with
// Java2D, so MenuView.onDraw runs unchanged on the host (the preview renders and the allocation check).
package android.view;
public class KeyEvent {
    public static final int ACTION_DOWN = 0, ACTION_UP = 1;
    public static final int KEYCODE_DPAD_UP = 19, KEYCODE_DPAD_DOWN = 20, KEYCODE_DPAD_LEFT = 21, KEYCODE_DPAD_RIGHT = 22,
        KEYCODE_DPAD_CENTER = 23, KEYCODE_ENTER = 66, KEYCODE_BACK = 4, KEYCODE_ESCAPE = 111,
        KEYCODE_BUTTON_A = 96, KEYCODE_BUTTON_B = 97, KEYCODE_BUTTON_X = 99, KEYCODE_BUTTON_Y = 100,
        KEYCODE_BUTTON_L1 = 102, KEYCODE_BUTTON_R1 = 103;
    private final int action, code, repeat;
    public KeyEvent(int action, int code) { this(action, code, 0); }
    /** a held key's repeats: repeat > 0 */
    public KeyEvent(int action, int code, int repeat) { this.action = action; this.code = code; this.repeat = repeat; }
    public int getAction() { return action; }
    public int getRepeatCount() { return repeat; }
    public int getKeyCode() { return code; }
}
