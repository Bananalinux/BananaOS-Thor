package android.view;

/** android.view.KeyEvent (codes as Android's). */
public class KeyEvent extends InputEvent {
    public static final int ACTION_DOWN = 0, ACTION_UP = 1, ACTION_MULTIPLE = 2;
    public static final int FLAG_SOFT_KEYBOARD = 0x2, FLAG_FROM_SYSTEM = 0x8, FLAG_CANCELED = 0x20, FLAG_LONG_PRESS = 0x80;
    public static final int META_SHIFT_ON = 0x1, META_ALT_ON = 0x2, META_CTRL_ON = 0x1000, META_META_ON = 0x10000;
    public static final int KEYCODE_UNKNOWN = 0, KEYCODE_SOFT_LEFT = 1, KEYCODE_SOFT_RIGHT = 2, KEYCODE_HOME = 3, KEYCODE_BACK = 4, KEYCODE_CALL = 5, KEYCODE_ENDCALL = 6,
        KEYCODE_0 = 7, KEYCODE_1 = 8, KEYCODE_2 = 9, KEYCODE_3 = 10, KEYCODE_4 = 11, KEYCODE_5 = 12, KEYCODE_6 = 13, KEYCODE_7 = 14, KEYCODE_8 = 15, KEYCODE_9 = 16,
        KEYCODE_STAR = 17, KEYCODE_POUND = 18, KEYCODE_DPAD_UP = 19, KEYCODE_DPAD_DOWN = 20, KEYCODE_DPAD_LEFT = 21, KEYCODE_DPAD_RIGHT = 22, KEYCODE_DPAD_CENTER = 23,
        KEYCODE_VOLUME_UP = 24, KEYCODE_VOLUME_DOWN = 25, KEYCODE_POWER = 26, KEYCODE_CAMERA = 27, KEYCODE_CLEAR = 28,
        KEYCODE_A = 29, KEYCODE_B = 30, KEYCODE_C = 31, KEYCODE_D = 32, KEYCODE_E = 33, KEYCODE_F = 34, KEYCODE_G = 35, KEYCODE_H = 36, KEYCODE_I = 37, KEYCODE_J = 38,
        KEYCODE_K = 39, KEYCODE_L = 40, KEYCODE_M = 41, KEYCODE_N = 42, KEYCODE_O = 43, KEYCODE_P = 44, KEYCODE_Q = 45, KEYCODE_R = 46, KEYCODE_S = 47, KEYCODE_T = 48,
        KEYCODE_U = 49, KEYCODE_V = 50, KEYCODE_W = 51, KEYCODE_X = 52, KEYCODE_Y = 53, KEYCODE_Z = 54, KEYCODE_COMMA = 55, KEYCODE_PERIOD = 56,
        KEYCODE_ALT_LEFT = 57, KEYCODE_ALT_RIGHT = 58, KEYCODE_SHIFT_LEFT = 59, KEYCODE_SHIFT_RIGHT = 60, KEYCODE_TAB = 61, KEYCODE_SPACE = 62, KEYCODE_ENTER = 66,
        KEYCODE_DEL = 67, KEYCODE_GRAVE = 68, KEYCODE_MINUS = 69, KEYCODE_EQUALS = 70, KEYCODE_LEFT_BRACKET = 71, KEYCODE_RIGHT_BRACKET = 72, KEYCODE_BACKSLASH = 73,
        KEYCODE_SEMICOLON = 74, KEYCODE_APOSTROPHE = 75, KEYCODE_SLASH = 76, KEYCODE_AT = 77, KEYCODE_MENU = 82, KEYCODE_SEARCH = 84,
        KEYCODE_MEDIA_PLAY_PAUSE = 85, KEYCODE_PAGE_UP = 92, KEYCODE_PAGE_DOWN = 93,
        KEYCODE_BUTTON_A = 96, KEYCODE_BUTTON_B = 97, KEYCODE_BUTTON_C = 98, KEYCODE_BUTTON_X = 99, KEYCODE_BUTTON_Y = 100, KEYCODE_BUTTON_Z = 101,
        KEYCODE_BUTTON_L1 = 102, KEYCODE_BUTTON_R1 = 103, KEYCODE_BUTTON_L2 = 104, KEYCODE_BUTTON_R2 = 105, KEYCODE_BUTTON_THUMBL = 106, KEYCODE_BUTTON_THUMBR = 107,
        KEYCODE_BUTTON_START = 108, KEYCODE_BUTTON_SELECT = 109, KEYCODE_BUTTON_MODE = 110, KEYCODE_ESCAPE = 111, KEYCODE_FORWARD_DEL = 112,
        KEYCODE_CTRL_LEFT = 113, KEYCODE_CTRL_RIGHT = 114, KEYCODE_CAPS_LOCK = 115, KEYCODE_MOVE_HOME = 122, KEYCODE_MOVE_END = 123, KEYCODE_INSERT = 124,
        KEYCODE_MEDIA_PLAY = 126, KEYCODE_MEDIA_PAUSE = 127, KEYCODE_MEDIA_RECORD = 130,
        KEYCODE_F1 = 131, KEYCODE_F2 = 132, KEYCODE_F3 = 133, KEYCODE_F4 = 134, KEYCODE_F5 = 135, KEYCODE_F6 = 136, KEYCODE_F7 = 137, KEYCODE_F8 = 138,
        KEYCODE_F9 = 139, KEYCODE_F10 = 140, KEYCODE_F11 = 141, KEYCODE_F12 = 142,
        KEYCODE_BUTTON_1 = 188, KEYCODE_BUTTON_2 = 189, KEYCODE_BUTTON_3 = 190, KEYCODE_BUTTON_4 = 191, KEYCODE_BUTTON_5 = 192, KEYCODE_BUTTON_6 = 193,
        KEYCODE_BUTTON_7 = 194, KEYCODE_BUTTON_8 = 195, KEYCODE_BUTTON_9 = 196, KEYCODE_BUTTON_10 = 197, KEYCODE_BUTTON_11 = 198, KEYCODE_BUTTON_12 = 199,
        KEYCODE_BUTTON_13 = 200, KEYCODE_BUTTON_14 = 201, KEYCODE_BUTTON_15 = 202, KEYCODE_BUTTON_16 = 203;

    public interface Callback {
        boolean onKeyDown(int keyCode, KeyEvent event);
        boolean onKeyLongPress(int keyCode, KeyEvent event);
        boolean onKeyUp(int keyCode, KeyEvent event);
        boolean onKeyMultiple(int keyCode, int count, KeyEvent event);
    }

    private long downTime, eventTime;
    private int action, code, repeat, metaState, deviceId, scancode, flags, source = InputDevice.SOURCE_KEYBOARD;

    public KeyEvent(int action, int code) { this(0, 0, action, code, 0); }
    public KeyEvent(long downTime, long eventTime, int action, int code, int repeat) { this(downTime, eventTime, action, code, repeat, 0); }
    public KeyEvent(long downTime, long eventTime, int action, int code, int repeat, int metaState) { this(downTime, eventTime, action, code, repeat, metaState, -1, 0); }
    public KeyEvent(long downTime, long eventTime, int action, int code, int repeat, int metaState, int deviceId, int scancode) { this(downTime, eventTime, action, code, repeat, metaState, deviceId, scancode, 0); }
    public KeyEvent(long downTime, long eventTime, int action, int code, int repeat, int metaState, int deviceId, int scancode, int flags) {
        this.downTime = downTime; this.eventTime = eventTime; this.action = action; this.code = code; this.repeat = repeat;
        this.metaState = metaState; this.deviceId = deviceId; this.scancode = scancode; this.flags = flags;
    }
    public KeyEvent(long downTime, long eventTime, int action, int code, int repeat, int metaState, int deviceId, int scancode, int flags, int source) {
        this(downTime, eventTime, action, code, repeat, metaState, deviceId, scancode, flags);
        this.source = source;
    }
    public KeyEvent(KeyEvent o) { this(o.downTime, o.eventTime, o.action, o.code, o.repeat, o.metaState, o.deviceId, o.scancode, o.flags, o.source); }

    public static boolean isGamepadButton(int keyCode) {
        switch (keyCode) {
            case KEYCODE_BUTTON_A: case KEYCODE_BUTTON_B: case KEYCODE_BUTTON_C: case KEYCODE_BUTTON_X: case KEYCODE_BUTTON_Y: case KEYCODE_BUTTON_Z:
            case KEYCODE_BUTTON_L1: case KEYCODE_BUTTON_R1: case KEYCODE_BUTTON_L2: case KEYCODE_BUTTON_R2: case KEYCODE_BUTTON_THUMBL: case KEYCODE_BUTTON_THUMBR:
            case KEYCODE_BUTTON_START: case KEYCODE_BUTTON_SELECT: case KEYCODE_BUTTON_MODE:
                return true;
            default:
                return keyCode >= KEYCODE_BUTTON_1 && keyCode <= KEYCODE_BUTTON_16;
        }
    }
    public static boolean isModifierKey(int keyCode) {
        return keyCode == KEYCODE_SHIFT_LEFT || keyCode == KEYCODE_SHIFT_RIGHT || keyCode == KEYCODE_ALT_LEFT || keyCode == KEYCODE_ALT_RIGHT || keyCode == KEYCODE_CTRL_LEFT || keyCode == KEYCODE_CTRL_RIGHT;
    }

    public final int getAction() { return action; }
    public final int getKeyCode() { return code; }
    public final int getRepeatCount() { return repeat; }
    public final int getMetaState() { return metaState; }
    public final int getScanCode() { return scancode; }
    public final int getFlags() { return flags; }
    public final long getDownTime() { return downTime; }
    @Override public final long getEventTime() { return eventTime; }
    @Override public final int getDeviceId() { return deviceId; }
    @Override public final int getSource() { return source; }
    @Override public final void setSource(int source) { this.source = source; }
    public final boolean isCanceled() { return (flags & FLAG_CANCELED) != 0; }
    public final boolean isLongPress() { return (flags & FLAG_LONG_PRESS) != 0; }
    public final boolean isShiftPressed() { return (metaState & META_SHIFT_ON) != 0; }
    public final boolean isCtrlPressed() { return (metaState & META_CTRL_ON) != 0; }
    public final boolean isAltPressed() { return (metaState & META_ALT_ON) != 0; }
    public final boolean hasNoModifiers() { return (metaState & (META_SHIFT_ON | META_ALT_ON | META_CTRL_ON | META_META_ON)) == 0; }
    public final void startTracking() {}
    public final boolean isTracking() { return false; }
    public int getUnicodeChar() { return getUnicodeChar(metaState); }
    public int getUnicodeChar(int meta) {
        boolean shift = (meta & META_SHIFT_ON) != 0;
        if (code >= KEYCODE_A && code <= KEYCODE_Z) return (shift ? 'A' : 'a') + (code - KEYCODE_A);
        if (code >= KEYCODE_0 && code <= KEYCODE_9) return '0' + (code - KEYCODE_0);
        switch (code) {
            case KEYCODE_SPACE: return ' ';
            case KEYCODE_COMMA: return shift ? '<' : ',';
            case KEYCODE_PERIOD: return shift ? '>' : '.';
            case KEYCODE_MINUS: return shift ? '_' : '-';
            case KEYCODE_EQUALS: return shift ? '+' : '=';
            case KEYCODE_SLASH: return shift ? '?' : '/';
            case KEYCODE_SEMICOLON: return shift ? ':' : ';';
            case KEYCODE_APOSTROPHE: return shift ? '"' : '\'';
            case KEYCODE_ENTER: return '\n';
            default: return 0;
        }
    }
    public final boolean dispatch(Callback receiver, Object state, Object target) {
        if (action == ACTION_DOWN) return receiver.onKeyDown(code, this);
        if (action == ACTION_UP) return receiver.onKeyUp(code, this);
        return receiver.onKeyMultiple(code, repeat, this);
    }
    public static String keyCodeToString(int keyCode) { return "KEYCODE_" + keyCode; }
    @Override public String toString() { return "KeyEvent { action=" + action + ", keyCode=" + code + ", repeatCount=" + repeat + ", source=" + source + " }"; }
}
