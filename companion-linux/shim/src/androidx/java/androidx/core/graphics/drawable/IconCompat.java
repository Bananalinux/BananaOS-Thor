package androidx.core.graphics.drawable;

import android.content.Context;

/** Home-screen shortcut icons: there is no Android home screen on Linux (ModeBridge's pin is refused politely). */
public class IconCompat {
    public static IconCompat createWithResource(Context context, int resId) { return new IconCompat(); }
}
