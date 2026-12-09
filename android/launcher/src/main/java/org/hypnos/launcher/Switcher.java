package org.hypnos.launcher;

import android.app.ActivityManager;
import android.app.ActivityOptions;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.graphics.Bitmap;
import android.graphics.ColorSpace;
import android.hardware.HardwareBuffer;
import android.os.Bundle;
import android.util.Log;

import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.ArrayList;
import java.util.List;

/**
 * The app switcher's model (our own recents, since the system's needs QuickStep): the user's recent tasks, newest first,
 * without HOME, SystemUI, this launcher, ThorMenu or tasks with no base intent; bringing one back without restarting it;
 * closing one. No UI here.
 *
 * The task calls that are not in the public SDK are reached by reflection (so the Gradle build against the public SDK
 * compiles), checked against lineage-24.0 frameworks/base:
 *   core/java/android/app/IActivityTaskManager.aidl  int startActivityFromRecents(int taskId, in Bundle options)  (l.129)
 *                                                    boolean removeTask(int taskId)                            (l.148)
 *   core/java/android/app/ActivityTaskManager.java   static IActivityTaskManager getService()                    (l.149)
 *   core/java/android/window/TaskSnapshotManager.java  static getInstance(), TaskSnapshot getTaskSnapshot(int, int) (l.98, l.111)
 *   core/java/android/window/TaskSnapshot.java       getHardwareBuffer(), getColorSpace(), closeBuffer()
 *   core/java/android/app/TaskInfo.java              lastActiveTime, displayId, isRunning, topActivityType (fields)
 * The server checks START_TASKS_FROM_RECENTS (startActivityFromRecents), REMOVE_TASKS (removeTask), READ_FRAME_BUFFER
 * (snapshots), REAL_GET_TASKS (other apps' tasks in getRecentTasks), REORDER_TASKS (moveTaskToFront): the manifest and
 * the privapp xml grant them. Platform-signed, so hidden-API enforcement does not apply.
 *
 * Needs Apps.init(Context) first (its Context).
 */
final class Switcher {
    private static final String TAG = "HypnosSwitcher";
    private static final int RESOLUTION_LOW = 2;		// TaskSnapshotManager.RESOLUTION_LOW
    private static final int LOOKUP = 64;			// (how far back resume() looks for a task)

    private Switcher() {}

    /** one recent task */
    static final class Task {
        final int taskId, displayId;
        final String label, pkg;
        final long lastActive;		// (SystemClock.elapsedRealtime of its last use; 0 if unknown)
        final boolean running;		// (the task still has activities; false: resume() relaunches it from its base intent)

        Task(int taskId, int displayId, String label, String pkg, long lastActive, boolean running) {
            this.taskId = taskId; this.displayId = displayId; this.label = label; this.pkg = pkg;
            this.lastActive = lastActive; this.running = running;
        }

        /**
         * The task's last picture (the system's low-resolution snapshot, as a software Bitmap), or null when there is none
         * (never drawn, or the snapshot was dropped). An IPC and a copy: call it off the main thread, and keep the result.
         */
        Bitmap thumbnail() { return snapshot(taskId); }

        /**
         * the same, at most maxW pixels wide (its shape kept): what a card a few hundred dp wide needs, not the low
         * resolution snapshot's half of a 1920-pixel screen (about 2 MB each, a dozen cards held at once)
         */
        Bitmap thumbnail(int maxW) {
            Bitmap b = snapshot(taskId);
            if (b == null || maxW <= 0 || b.getWidth() <= maxW) return b;
            int h = Math.max(1, Math.round(b.getHeight() * (maxW / (float) b.getWidth())));
            Bitmap s = Bitmap.createScaledBitmap(b, maxW, h, true);
            if (s != b) b.recycle();
            return s;
        }

        @Override public String toString() { return "#" + taskId + " " + pkg + " d" + displayId + " " + label; }
    }

    // ---- the list

    private static String homePkg;
    private static boolean homeKnown;
    private static final Lru<String, String> labels = new Lru<>(64);

    /** the most recent max tasks the switcher shows, newest first */
    @SuppressWarnings("deprecation")	// (getRecentTasks: limited to the caller's own tasks for normal apps, all of them with REAL_GET_TASKS)
    static List<Task> list(int max) {
        ArrayList<Task> out = new ArrayList<>();
        if (max <= 0) return out;
        Context c = context();
        String home = home(c);
        List<ActivityManager.RecentTaskInfo> rs;
        try {
            // (more than max: home, the launcher and the hidden ones are in the list too)
            rs = am(c).getRecentTasks(max + 16, ActivityManager.RECENT_IGNORE_UNAVAILABLE);
        } catch (Exception e) { Log.w(TAG, "getRecentTasks: " + e); return out; }
        for (ActivityManager.RecentTaskInfo r : rs) {
            Intent base = r.baseIntent;
            if (base == null) continue;
            ComponentName cn = base.getComponent() != null ? base.getComponent() : r.baseActivity;
            String pkg = cn != null ? cn.getPackageName() : base.getPackage();
            String cls = cn != null ? cn.getClassName() : null;
            if (TaskRules.hide(pkg, cls, home, intField(r, "topActivityType", TaskRules.TYPE_UNDEFINED))) continue;
            out.add(new Task(r.taskId, intField(r, "displayId", 0), label(c, r, cn, pkg), pkg,
                    longField(r, "lastActiveTime", 0), boolField(r, "isRunning", true)));
        }
        out.sort((a, b) -> TaskRules.newestFirst(a.lastActive, b.lastActive));
        while (out.size() > max) out.remove(out.size() - 1);
        return out;
    }

    // ---- bringing a task back

    /**
     * Brings the task to the front on displayId (-1: where it is), the way the system's recents does: first
     * startActivityFromRecents (a live task comes forward as it is; a task whose process died is restored from its saved
     * state), then moveTaskToFront, then, for a task the system no longer has, the app's launch intent. Never relaunches a
     * live task: no step uses CLEAR_TASK or CLEAR_TOP. false: nothing worked (or the task is unknown and gone).
     */
    static boolean resume(Context c, int taskId, int displayId) {
        Bundle opts = options(displayId);
        Method m = hidden("startActivityFromRecents", int.class, Bundle.class);
        if (m != null) {
            try {
                int r = (Integer) m.invoke(service, taskId, opts);
                if (TaskRules.started(r)) return true;
                Log.w(TAG, "startActivityFromRecents #" + taskId + ": " + r);
            } catch (Exception e) { Log.w(TAG, "startActivityFromRecents #" + taskId + ": " + cause(e)); }
        }
        ActivityManager.RecentTaskInfo t = find(c, taskId);
        if (t != null) {
            try {
                am(c).moveTaskToFront(taskId, 0, opts);
                return true;
            } catch (Exception e) { Log.w(TAG, "moveTaskToFront #" + taskId + ": " + e); }
        }
        String pkg = null;
        if (t != null && t.baseIntent != null) {
            ComponentName cn = t.baseIntent.getComponent();
            pkg = cn != null ? cn.getPackageName() : t.baseIntent.getPackage();
        }
        if (pkg == null) return false;
        Intent i = c.getPackageManager().getLaunchIntentForPackage(pkg);
        if (i == null) return false;
        // (NEW_TASK + RESET_TASK_IF_NEEDED, as a launcher starts an app: an existing task comes forward unchanged)
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED);
        try { c.startActivity(i, opts); return true; }
        catch (Exception e) { Log.w(TAG, "launch " + pkg + ": " + e); return false; }
    }

    /** closes the task (removeTask: its activities finish, its process may be killed); false if the system refused */
    static boolean close(int taskId) {
        Method m = hidden("removeTask", int.class);
        if (m == null) return false;
        try { return (Boolean) m.invoke(service, taskId); }
        catch (Exception e) { Log.w(TAG, "removeTask #" + taskId + ": " + cause(e)); return false; }
    }

    /** a package was added, removed or changed (from Apps): HOME and the labels may be different now */
    static synchronized void packagesChanged() {
        homeKnown = false;
        labels.clear();
    }

    // ---- inside

    private static Context context() {
        if (Apps.app == null) throw new IllegalStateException("Apps.init first");
        return Apps.app;
    }

    private static ActivityManager am(Context c) { return c.getSystemService(ActivityManager.class); }

    private static Bundle options(int displayId) {
        ActivityOptions o = ActivityOptions.makeBasic();
        if (displayId >= 0) o.setLaunchDisplayId(displayId);
        return o.toBundle();
    }

    @SuppressWarnings("deprecation")
    private static ActivityManager.RecentTaskInfo find(Context c, int taskId) {
        try {
            for (ActivityManager.RecentTaskInfo r : am(c).getRecentTasks(LOOKUP, 0)) if (r.taskId == taskId) return r;
        } catch (Exception e) { Log.w(TAG, "getRecentTasks: " + e); }
        return null;
    }

    private static synchronized String home(Context c) {
        if (homeKnown) return homePkg;
        ResolveInfo ri = c.getPackageManager().resolveActivity(
                new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_HOME), PackageManager.MATCH_DEFAULT_ONLY);
        homePkg = ri != null && ri.activityInfo != null ? ri.activityInfo.packageName : null;
        homeKnown = true;
        return homePkg;
    }

    // (the label the task set for itself, else its activity's, else the package name)
    private static String label(Context c, ActivityManager.RecentTaskInfo r, ComponentName cn, String pkg) {
        if (r.taskDescription != null && r.taskDescription.getLabel() != null) return r.taskDescription.getLabel();
        String key = cn != null ? cn.flattenToShortString() : pkg;
        String l = labels.get(key);
        if (l != null) return l;
        l = pkg;
        try {
            PackageManager pm = c.getPackageManager();
            CharSequence s = cn != null ? pm.getActivityInfo(cn, 0).loadLabel(pm)
                    : pm.getApplicationInfo(pkg, 0).loadLabel(pm);
            if (s != null) l = s.toString();
        } catch (Exception ignored) { }
        labels.put(key, l);
        return l;
    }

    // ---- hidden calls, looked up once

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

    private static Object snapshots;			// TaskSnapshotManager
    private static Method getSnapshot, getBuffer, getColorSpace, closeBuffer;
    private static boolean snapshotsTried;

    private static synchronized boolean snapshotCalls() {
        if (snapshotsTried) return getSnapshot != null;
        snapshotsTried = true;
        try {
            Class<?> m = Class.forName("android.window.TaskSnapshotManager");
            snapshots = m.getMethod("getInstance").invoke(null);
            getSnapshot = m.getMethod("getTaskSnapshot", int.class, int.class);
            Class<?> s = Class.forName("android.window.TaskSnapshot");
            getBuffer = s.getMethod("getHardwareBuffer");
            getColorSpace = s.getMethod("getColorSpace");
            try { closeBuffer = s.getMethod("closeBuffer"); } catch (NoSuchMethodException ignored) { }
            return true;
        } catch (Exception e) {
            Log.w(TAG, "no task snapshots: " + e);
            getSnapshot = null;
            return false;
        }
    }

    private static Bitmap snapshot(int taskId) {
        if (!snapshotCalls()) return null;
        Object s = null;
        HardwareBuffer hb = null;
        try {
            s = getSnapshot.invoke(snapshots, taskId, RESOLUTION_LOW);
            if (s == null) return null;
            hb = (HardwareBuffer) getBuffer.invoke(s);
            if (hb == null || hb.isClosed()) return null;
            ColorSpace cs = (ColorSpace) getColorSpace.invoke(s);
            Bitmap wrapped = Bitmap.wrapHardwareBuffer(hb, cs != null ? cs : ColorSpace.get(ColorSpace.Named.SRGB));
            if (wrapped == null) return null;
            Bitmap b = wrapped.copy(Bitmap.Config.ARGB_8888, false);
            wrapped.recycle();
            return b;
        } catch (Exception e) {
            Log.w(TAG, "snapshot #" + taskId + ": " + cause(e));
            return null;
        } finally {
            try {
                if (s != null && closeBuffer != null) closeBuffer.invoke(s);
                else if (hb != null) hb.close();
            } catch (Exception ignored) { }
        }
    }

    // ---- TaskInfo fields not in every SDK (hidden, or newer than compileSdk)

    private static int intField(Object o, String name, int def) {
        Field f = field(o, name);
        try { return f != null ? f.getInt(o) : def; } catch (Exception e) { return def; }
    }

    private static long longField(Object o, String name, long def) {
        Field f = field(o, name);
        try { return f != null ? f.getLong(o) : def; } catch (Exception e) { return def; }
    }

    private static boolean boolField(Object o, String name, boolean def) {
        Field f = field(o, name);
        try { return f != null ? f.getBoolean(o) : def; } catch (Exception e) { return def; }
    }

    private static final Lru<String, Field> fields = new Lru<>(8);
    private static final Field NONE;
    static { Field n = null; try { n = Switcher.class.getDeclaredField("TAG"); } catch (Exception ignored) { } NONE = n; }

    private static Field field(Object o, String name) {
        Field f = fields.get(name);
        if (f == null) {
            try { f = o.getClass().getField(name); } catch (Exception e) { f = NONE; }
            fields.put(name, f);
        }
        return f == NONE ? null : f;
    }

    private static Throwable cause(Exception e) {
        return e instanceof java.lang.reflect.InvocationTargetException && e.getCause() != null ? e.getCause() : e;
    }
}
