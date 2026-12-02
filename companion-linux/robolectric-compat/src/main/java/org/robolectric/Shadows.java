package org.robolectric;

import android.app.ActivityManager;
import android.os.Looper;
import org.robolectric.shadows.ShadowActivityManager;
import org.robolectric.shadows.ShadowLooper;

public class Shadows {
    public static ShadowActivityManager shadowOf(ActivityManager am) { return new ShadowActivityManager(am); }
    public static ShadowLooper shadowOf(Looper looper) { return ShadowLooper.shadowOf(looper); }
}
