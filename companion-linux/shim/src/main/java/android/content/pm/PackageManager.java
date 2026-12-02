package android.content.pm;

import android.content.Intent;

import java.util.List;

public abstract class PackageManager {
    public static final int PERMISSION_GRANTED = 0, PERMISSION_DENIED = -1;
    public static final int GET_META_DATA = 0x80, GET_ACTIVITIES = 1, GET_SERVICES = 4, MATCH_ALL = 0x20000;
    public static final String FEATURE_MICROPHONE = "android.hardware.microphone";
    public static final String FEATURE_TOUCHSCREEN = "android.hardware.touchscreen";
    public static final String FEATURE_GAMEPAD = "android.hardware.gamepad";

    public static class NameNotFoundException extends android.util.AndroidException {
        public NameNotFoundException() {}
        public NameNotFoundException(String name) { super(name); }
    }

    public PackageManager() {}

    public abstract PackageInfo getPackageInfo(String packageName, int flags) throws NameNotFoundException;
    public abstract ApplicationInfo getApplicationInfo(String packageName, int flags) throws NameNotFoundException;
    public abstract CharSequence getApplicationLabel(ApplicationInfo info);
    public abstract Intent getLaunchIntentForPackage(String packageName);
    public abstract boolean hasSystemFeature(String featureName);
    public abstract List<ResolveInfo> queryIntentServices(Intent intent, int flags);
}
