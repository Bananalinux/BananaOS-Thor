package org.robolectric;

import android.app.Activity;
import android.content.Intent;
import org.robolectric.android.controller.ActivityController;

public class Robolectric {
    public static <T extends Activity> ActivityController<T> buildActivity(Class<T> activityClass) { return ActivityController.of(activityClass, null); }
    public static <T extends Activity> ActivityController<T> buildActivity(Class<T> activityClass, Intent intent) { return ActivityController.of(activityClass, intent); }
    public static <T extends Activity> T setupActivity(Class<T> activityClass) { return buildActivity(activityClass).setup().get(); }
    public static void flushForegroundThreadScheduler() { org.robolectric.shadows.ShadowLooper.idleMainLooper(); }
}
