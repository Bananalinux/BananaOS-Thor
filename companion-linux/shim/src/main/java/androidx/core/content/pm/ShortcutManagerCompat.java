package androidx.core.content.pm;

import android.content.Context;
import android.content.IntentSender;

/** No launcher to pin shortcuts on under Linux: the companion then shows "This home screen can't add shortcuts". */
public class ShortcutManagerCompat {
    public static boolean isRequestPinShortcutSupported(Context context) { return false; }
    public static boolean requestPinShortcut(Context context, ShortcutInfoCompat info, IntentSender callback) { return false; }
}
