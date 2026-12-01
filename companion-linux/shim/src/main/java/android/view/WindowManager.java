package android.view;

import android.graphics.Rect;

public interface WindowManager extends ViewManager {
    Display getDefaultDisplay();
    default WindowMetrics getCurrentWindowMetrics() { Display d = getDefaultDisplay(); return new WindowMetrics(new Rect(0, 0, d.getWidth(), d.getHeight())); }
    default WindowMetrics getMaximumWindowMetrics() { return getCurrentWindowMetrics(); }

    class BadTokenException extends RuntimeException { public BadTokenException(String m) { super(m); } }

    class LayoutParams extends ViewGroup.LayoutParams implements android.os.Parcelable {
        public static final int FLAG_DIM_BEHIND = 0x2, FLAG_NOT_FOCUSABLE = 0x8, FLAG_NOT_TOUCHABLE = 0x10, FLAG_NOT_TOUCH_MODAL = 0x20,
            FLAG_KEEP_SCREEN_ON = 0x80, FLAG_LAYOUT_IN_SCREEN = 0x100, FLAG_LAYOUT_NO_LIMITS = 0x200, FLAG_FULLSCREEN = 0x400, FLAG_SECURE = 0x2000,
            FLAG_SHOW_WHEN_LOCKED = 0x80000, FLAG_HARDWARE_ACCELERATED = 0x01000000, FLAG_TRANSLUCENT_STATUS = 0x04000000;
        public static final int TYPE_APPLICATION = 2, TYPE_APPLICATION_OVERLAY = 2038, TYPE_PRIVATE_PRESENTATION = 2030;
        public static final int LAYOUT_IN_DISPLAY_CUTOUT_MODE_DEFAULT = 0, LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES = 1, LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS = 3;
        public static final int SOFT_INPUT_ADJUST_RESIZE = 0x10, SOFT_INPUT_ADJUST_PAN = 0x20, SOFT_INPUT_STATE_HIDDEN = 2;
        public int x, y, type, flags, gravity, format, windowAnimations, softInputMode, layoutInDisplayCutoutMode, preferredDisplayModeId;
        public float dimAmount = 1.0f, alpha = 1.0f, screenBrightness = -1f, preferredRefreshRate;
        private CharSequence title = "";
        public LayoutParams() { super(MATCH_PARENT, MATCH_PARENT); type = TYPE_APPLICATION; }
        public LayoutParams(int w, int h) { super(w, h); type = TYPE_APPLICATION; }
        public LayoutParams(int type) { this(); this.type = type; }
        public final void setTitle(CharSequence title) { this.title = title == null ? "" : title; }
        public final CharSequence getTitle() { return title; }
        public final int copyFrom(LayoutParams o) {
            width = o.width; height = o.height; x = o.x; y = o.y; type = o.type; flags = o.flags; gravity = o.gravity; format = o.format;
            dimAmount = o.dimAmount; alpha = o.alpha; screenBrightness = o.screenBrightness; title = o.title; windowAnimations = o.windowAnimations;
            softInputMode = o.softInputMode; layoutInDisplayCutoutMode = o.layoutInDisplayCutoutMode; preferredDisplayModeId = o.preferredDisplayModeId;
            return 0;
        }
    }
}
