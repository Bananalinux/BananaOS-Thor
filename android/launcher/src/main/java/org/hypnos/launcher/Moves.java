package org.hypnos.launcher;

import android.app.ActivityManager;
import android.app.ActivityOptions;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.hardware.display.DisplayManager;
import android.util.Log;
import android.view.Display;

import java.lang.reflect.Method;
import java.util.List;

/**
 * The window moves behind the gestures (docs/gaming-lineage/gestures.md, "The window moves"): which app is in front on
 * a screen, which screen has the focus, moving an app's task to another screen, swapping the two screens' apps,
 * minimizing (the screen's home over the app). No UI; every call is an IPC, so Gestures calls them on its worker
 * thread, never on the main one.
 *
 * Hidden calls, by reflection (the Gradle build is against the public SDK), checked against lineage-24.0
 * frameworks/base at the pinned revision:
 *   core/java/android/app/IActivityTaskManager.aidl   void moveRootTaskToDisplay(int taskId, int displayId)
 *                                                     ActivityTaskManager.RootTaskInfo getFocusedRootTaskInfo()
 *   services/.../wm/ActivityTaskManagerService.java   moveRootTaskToDisplay: INTERNAL_SYSTEM_WINDOW;
 *                                                     getFocusedRootTaskInfo: MANAGE_ACTIVITY_TASKS
 *   services/.../wm/RootWindowContainer.java          moveRootTaskToDisplay throws when the task is already there
 *   core/java/android/app/TaskInfo.java               displayId, topActivityType (fields)
 * Neither has been seen working on a Thor: each has a fallback (Switcher.resume with a launch display; the top
 * screen's app).
 */
final class Moves {
    private static final String TAG = "HypnosMoves";

    private Moves() {}

    /** an app in front on a screen */
    static final class App {
        final int taskId, display;
        final String pkg, label;
        App(int taskId, int display, String pkg, String label) { this.taskId = taskId; this.display = display; this.pkg = pkg; this.label = label; }
        @Override public String toString() { return "#" + taskId + " " + pkg + " d" + display; }
    }

    // ---- what is where ---------------------------------------------------------------------------------------------

    /**
     * The app in front on a display, or null when that screen shows its home (this launcher) or nothing. getRunningTasks
     * lists the tasks front to back (all apps' with REAL_GET_TASKS); ThorMenu and SystemUI float over the app and are
     * looked through, the launcher is not.
     */
    @SuppressWarnings("deprecation")
    static App front(Context c, int displayId) {
        List<ActivityManager.RunningTaskInfo> ts;
        try { ts = c.getSystemService(ActivityManager.class).getRunningTasks(24); }
        catch (Exception e) { Log.w(TAG, "getRunningTasks: " + e); return null; }
        for (ActivityManager.RunningTaskInfo t : ts) {
            if (intField(t, "displayId", Display.DEFAULT_DISPLAY) != displayId) continue;
            ComponentName cn = t.baseActivity != null ? t.baseActivity
                    : t.baseIntent != null ? t.baseIntent.getComponent() : null;
            String pkg = cn != null ? cn.getPackageName() : null;
            if (TaskRules.SELF.equals(pkg)) return null;					// (its home is in front)
            if (TaskRules.THORMENU.equals(pkg) || TaskRules.SYSTEMUI.equals(pkg)) continue;	// (over the app)
            if (TaskRules.hide(pkg, cn != null ? cn.getClassName() : null, null,
                    intField(t, "topActivityType", TaskRules.TYPE_UNDEFINED))) {
                // (another home or a non-standard task in front: nothing to pick up)
                if (intField(t, "topActivityType", TaskRules.TYPE_UNDEFINED) != TaskRules.TYPE_UNDEFINED) return null;
                continue;
            }
            String label = pkg;
            if (t.taskDescription != null && t.taskDescription.getLabel() != null) label = t.taskDescription.getLabel();
            else {
                try { label = c.getPackageManager().getApplicationInfo(pkg, 0).loadLabel(c.getPackageManager()).toString(); }
                catch (Exception ignored) { }
            }
            return new App(t.taskId, displayId, pkg, label);
        }
        return null;
    }

    /**
     * The display that has the focus (the pad's keys go there): the focused root task's, through the hidden
     * getFocusedRootTaskInfo (MANAGE_ACTIVITY_TASKS). Falls back to the top screen.
     */
    static int focusedDisplay() {
        Method m = hidden("getFocusedRootTaskInfo");
        if (m != null) {
            try {
                Object info = m.invoke(service);
                if (info != null) return intField(info, "displayId", Display.DEFAULT_DISPLAY);
            } catch (Exception e) { Log.w(TAG, "getFocusedRootTaskInfo: " + cause(e)); }
        }
        return Display.DEFAULT_DISPLAY;
    }

    /** the app a pad chord acts on: the focused screen's front app, else the top screen's */
    static App focused(Context c) {
        int d = focusedDisplay();
        App a = front(c, d);
        return a != null || d == Display.DEFAULT_DISPLAY ? a : front(c, Display.DEFAULT_DISPLAY);
    }

    /** a connected TV: a public presentation display (HDMI/DP), or -1 */
    static int tv(DisplayManager dm) {
        for (Display d : dm.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION))
            if (d.getDisplayId() != Display.DEFAULT_DISPLAY && (d.getFlags() & Display.FLAG_PRIVATE) == 0) return d.getDisplayId();
        return -1;
    }

    /** the task ids the system still has (the tray drops the others) */
    @SuppressWarnings("deprecation")
    static int alive(Context c, int[] out) {
        int n = 0;
        try {
            for (ActivityManager.RecentTaskInfo r : c.getSystemService(ActivityManager.class).getRecentTasks(64, 0)) {
                if (n == out.length) break;
                out[n++] = r.taskId;
            }
        } catch (Exception e) { Log.w(TAG, "getRecentTasks: " + e); return -1; }
        return n;
    }

    // ---- the moves -------------------------------------------------------------------------------------------------

    /**
     * The app's task to a display, live and as it is: moveRootTaskToDisplay (INTERNAL_SYSTEM_WINDOW); if that is
     * missing or refused, Switcher.resume with that launch display (startActivityFromRecents), as ThorMenu's dock
     * mode does. false: neither worked.
     */
    static boolean move(Context c, App a, int displayId) {
        if (a == null || displayId < 0) return false;
        if (a.display == displayId) return true;
        Method m = hidden("moveRootTaskToDisplay", int.class, int.class);
        if (m != null) {
            try { m.invoke(service, a.taskId, displayId); Log.i(TAG, a + " to display " + displayId); return true; }
            catch (Exception e) { Log.w(TAG, "moveRootTaskToDisplay " + a + " -> " + displayId + ": " + cause(e)); }
        }
        return Switcher.resume(c, a.taskId, displayId);
    }

    /** the two screens' apps change places: the bottom one up first, then the top one down (either may be absent) */
    static void swap(Context c, int top, int bottom) {
        App up = front(c, bottom), down = front(c, top);
        if (up != null) move(c, up, top);
        if (down != null) move(c, down, bottom);
    }

    /**
     * Minimized: the display's home brought forward over the app (HomeActivity on the top screen, BottomActivity on any
     * other), which stops the app without killing it, as Home does. (moveRootTaskToDisplay cannot move a task to the
     * display it is on; a WindowContainerTransaction reorder was read but not chosen: gestures.md.)
     */
    static boolean minimize(Context c, int displayId) {
        Class<?> home = displayId == Display.DEFAULT_DISPLAY ? HomeActivity.class : BottomActivity.class;
        Intent i = new Intent(c, home).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_REORDER_TO_FRONT);
        try {
            c.startActivity(i, ActivityOptions.makeBasic().setLaunchDisplayId(displayId).toBundle());
            return true;
        } catch (Exception e) { Log.w(TAG, "home on display " + displayId + ": " + e); return false; }
    }

    // ---- hidden calls, looked up once ------------------------------------------------------------------------------

    private static Object service;			// IActivityTaskManager
    private static boolean serviceTried;

    private static synchronized Method hidden(String name, Class<?>... args) {
        try {
            if (!serviceTried) {
                serviceTried = true;
                service = Class.forName("android.app.ActivityTaskManager").getMethod("getService").invoke(null);
            }
            if (service == null) return null;
            return Class.forName("android.app.IActivityTaskManager").getMethod(name, args);
        } catch (Exception e) {
            Log.w(TAG, "no " + name + ": " + e);
            return null;
        }
    }

    private static int intField(Object o, String name, int def) {
        try { return o.getClass().getField(name).getInt(o); } catch (Exception e) { return def; }
    }

    private static Throwable cause(Exception e) {
        return e instanceof java.lang.reflect.InvocationTargetException && e.getCause() != null ? e.getCause() : e;
    }
}
