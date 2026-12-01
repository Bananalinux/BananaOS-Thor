package android.view.inputmethod;

import android.os.IBinder;
import android.view.View;

/** The soft keyboard: the Linux host has none of Android's; the companion's own keyboard (ChatKeyboard) is used. */
public final class InputMethodManager {
    public static final int SHOW_IMPLICIT = 1, SHOW_FORCED = 2, HIDE_IMPLICIT_ONLY = 1, HIDE_NOT_ALWAYS = 2;
    public InputMethodManager() {}
    public boolean showSoftInput(View view, int flags) { return false; }
    public boolean hideSoftInputFromWindow(IBinder windowToken, int flags) { return false; }
    public boolean isActive() { return false; }
    public boolean isActive(View view) { return false; }
    public void restartInput(View view) {}
}
