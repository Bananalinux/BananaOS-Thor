package android.provider;

import android.content.ContentResolver;

public final class Settings {
    public static final String ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION = "android.settings.MANAGE_APP_ALL_FILES_ACCESS_PERMISSION";
    public static final String ACTION_APPLICATION_DETAILS_SETTINGS = "android.settings.APPLICATION_DETAILS_SETTINGS";
    public Settings() {}
    public static class NameValueTable { public static final String NAME = "name", VALUE = "value"; public NameValueTable() {} }
    /** system-wide settings: Android's defaults (-Ddsf.setting.<name> overrides one) */
    public static final class Global extends NameValueTable {
        public static final String ANIMATOR_DURATION_SCALE = "animator_duration_scale", TRANSITION_ANIMATION_SCALE = "transition_animation_scale",
            WINDOW_ANIMATION_SCALE = "window_animation_scale";
        public static float getFloat(ContentResolver cr, String name, float def) { String v = java.lang.System.getProperty("dsf.setting." + name); return v == null ? def : Float.parseFloat(v); }
        public static int getInt(ContentResolver cr, String name, int def) { String v = java.lang.System.getProperty("dsf.setting." + name); return v == null ? def : Integer.parseInt(v); }
        public static String getString(ContentResolver cr, String name) { return java.lang.System.getProperty("dsf.setting." + name); }
    }
    public static final class System extends NameValueTable {
        public static int getInt(ContentResolver cr, String name, int def) { return def; }
        public static String getString(ContentResolver cr, String name) { return null; }
    }
    public static final class Secure extends NameValueTable {
        public static final String ANDROID_ID = "android_id";
        public static String getString(ContentResolver cr, String name) { return null; }
        public static int getInt(ContentResolver cr, String name, int def) { return def; }
    }
}
