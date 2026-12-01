package android.view.inputmethod;

public class EditorInfo implements android.text.InputType, android.os.Parcelable {
    public static final int IME_MASK_ACTION = 0x000000ff, IME_ACTION_UNSPECIFIED = 0, IME_ACTION_NONE = 1, IME_ACTION_GO = 2, IME_ACTION_SEARCH = 3,
        IME_ACTION_SEND = 4, IME_ACTION_NEXT = 5, IME_ACTION_DONE = 6, IME_ACTION_PREVIOUS = 7;
    public static final int IME_FLAG_NO_PERSONALIZED_LEARNING = 0x1000000, IME_FLAG_NO_FULLSCREEN = 0x2000000, IME_FLAG_NAVIGATE_PREVIOUS = 0x4000000,
        IME_FLAG_NAVIGATE_NEXT = 0x8000000, IME_FLAG_NO_EXTRACT_UI = 0x10000000, IME_FLAG_NO_ACCESSORY_ACTION = 0x20000000, IME_FLAG_NO_ENTER_ACTION = 0x40000000;
    public int inputType, imeOptions;
    public CharSequence hintText;
    public EditorInfo() {}
}
