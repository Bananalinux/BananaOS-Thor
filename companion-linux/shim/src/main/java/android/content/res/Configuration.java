package android.content.res;

import java.util.Locale;

public final class Configuration implements Comparable<Configuration>, android.os.Parcelable {
    public static final int ORIENTATION_UNDEFINED = 0, ORIENTATION_PORTRAIT = 1, ORIENTATION_LANDSCAPE = 2;
    public static final int UI_MODE_NIGHT_MASK = 0x30, UI_MODE_NIGHT_YES = 0x20, UI_MODE_NIGHT_NO = 0x10;
    public static final int UI_MODE_TYPE_MASK = 0x0f, UI_MODE_TYPE_NORMAL = 1;
    public static final int KEYBOARD_NOKEYS = 1, KEYBOARD_QWERTY = 2;
    public static final int HARDKEYBOARDHIDDEN_NO = 1, HARDKEYBOARDHIDDEN_YES = 2;
    public static final int NAVIGATION_NONAV = 1;
    public static final int SCREENLAYOUT_SIZE_LARGE = 3;
    public int orientation = ORIENTATION_LANDSCAPE;
    public int screenWidthDp, screenHeightDp, smallestScreenWidthDp, densityDpi;
    public float fontScale = 1f;
    public int uiMode = UI_MODE_TYPE_NORMAL | UI_MODE_NIGHT_NO;
    public int keyboard = KEYBOARD_NOKEYS, hardKeyboardHidden = HARDKEYBOARDHIDDEN_YES, navigation = NAVIGATION_NONAV, screenLayout = SCREENLAYOUT_SIZE_LARGE;
    public Locale locale = Locale.getDefault();

    public Configuration() {}
    public Configuration(Configuration o) { setTo(o); }

    public void setTo(Configuration o) {
        orientation = o.orientation; screenWidthDp = o.screenWidthDp; screenHeightDp = o.screenHeightDp; smallestScreenWidthDp = o.smallestScreenWidthDp;
        densityDpi = o.densityDpi; fontScale = o.fontScale; uiMode = o.uiMode; keyboard = o.keyboard; hardKeyboardHidden = o.hardKeyboardHidden;
        navigation = o.navigation; screenLayout = o.screenLayout; locale = o.locale;
    }
    public boolean isNightModeActive() { return (uiMode & UI_MODE_NIGHT_MASK) == UI_MODE_NIGHT_YES; }
    public int diff(Configuration o) { return equals(o) ? 0 : 0xFFFFFFFF; }

    @Override public int compareTo(Configuration o) {
        int n;
        if ((n = Float.compare(fontScale, o.fontScale)) != 0) return n;
        if ((n = orientation - o.orientation) != 0) return n;
        if ((n = screenWidthDp - o.screenWidthDp) != 0) return n;
        if ((n = screenHeightDp - o.screenHeightDp) != 0) return n;
        if ((n = smallestScreenWidthDp - o.smallestScreenWidthDp) != 0) return n;
        if ((n = densityDpi - o.densityDpi) != 0) return n;
        if ((n = uiMode - o.uiMode) != 0) return n;
        return String.valueOf(locale).compareTo(String.valueOf(o.locale));
    }
    @Override public boolean equals(Object o) { return o instanceof Configuration c && compareTo(c) == 0; }
    @Override public int hashCode() { return java.util.Objects.hash(fontScale, orientation, screenWidthDp, screenHeightDp, densityDpi, uiMode, locale); }
}
