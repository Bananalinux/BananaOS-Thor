package org.hypnos.thormenu;

import android.app.ActivityManager;
import android.app.ActivityOptions;
import android.app.ActivityTaskManager;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.util.Log;

import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

/**
 * The menu's task side: which app is "the game", the app switcher (stock's Task tab), back to the game, Home (Cocoon),
 * close the game, clean memory.
 *
 * Cocoon is the only launcher (agent 3): Launcher3/Quickstep's recents are gone, so this list is the switcher. It is
 * the system's own recents list (ActivityManager.getRecentTasks; with REAL_GET_TASKS a privileged app gets every
 * app's tasks), not a list of its own, so it agrees with whatever Android keeps.
 */
final class Tasks {
    private static final String TAG = "ThorMenu";

    /** a task the switcher shows */
    static final class Entry {
        final int taskId, displayId;
        final boolean running;
        final String packageName;
        final Intent baseIntent;
        String label;
        Entry(int taskId, int displayId, boolean running, String packageName, Intent baseIntent) {
            this.taskId = taskId; this.displayId = displayId; this.running = running;
            this.packageName = packageName; this.baseIntent = baseIntent;
        }
    }

    private final Context context;
    private final ActivityManager am;
    private final PackageManager pm;
    // (made when first wanted and again after a package change (forgetHomes); read on the main thread (game) and the
    // worker (recents))
    private volatile Set<String> homes;

    Tasks(Context context) {
        this.context = context;
        am = context.getSystemService(ActivityManager.class);
        pm = context.getPackageManager();
    }

    /**
     * A package was installed, updated, changed or removed: a launcher may have come or gone (a second launcher
     * installed, one disabled), so the home packages are looked up again when next wanted. Without this a launcher
     * installed after boot would be taken for "the game" for the persistent process's whole life.
     */
    void forgetHomes() { homes = null; }

    /** the packages that answer HOME and SECONDARY_HOME (Cocoon; whatever else is installed as one): never "the game" */
    Set<String> homePackages() {
        if (homes != null) return homes;
        Set<String> s = new HashSet<>();
        for (String cat : new String[] { Intent.CATEGORY_HOME, "android.intent.category.SECONDARY_HOME" }) {
            Intent i = new Intent(Intent.ACTION_MAIN).addCategory(cat);
            for (ResolveInfo r : pm.queryIntentActivities(i, 0)) s.add(r.activityInfo.packageName);
        }
        s.add(context.getPackageName());
        s.add("com.android.systemui");
        homes = s;
        return s;
    }

    /** the game: the most recently used visible task that isn't a launcher, SystemUI or ThorMenu, or null */
    Entry game() {
        try {
            for (ActivityManager.RunningTaskInfo t : am.getRunningTasks(8)) {
                String p = t.topActivity != null ? t.topActivity.getPackageName()
                    : t.baseActivity != null ? t.baseActivity.getPackageName() : null;
                if (p == null || homePackages().contains(p) || Sys.taskIsHome(t)) continue;
                if (!t.isVisible()) continue;
                Entry e = new Entry(t.taskId, Sys.taskDisplay(t), true, p, t.baseIntent);
                e.label = label(p);
                return e;
            }
        } catch (SecurityException e) {
            Log.w(TAG, "tasks", e);
        }
        return null;
    }

    /**
     * The resumed packages, top screen first: each display's front visible task (the newest one getRunningTasks
     * gives for it), ThorMenu's own left out. Launchers are in it (the daemon knows them as unprofiled).
     */
    List<String> resumed() {
        List<String> top = new ArrayList<>(), rest = new ArrayList<>();
        Set<Integer> seen = new HashSet<>();
        try {
            for (ActivityManager.RunningTaskInfo t : am.getRunningTasks(12)) {
                if (!t.isVisible() || t.topActivity == null) continue;
                int d = Sys.taskDisplay(t);
                if (!seen.add(d)) continue;
                String p = t.topActivity.getPackageName();
                if (p.equals(context.getPackageName())) { seen.remove(d); continue; }
                (d == 0 ? top : rest).add(p);
            }
        } catch (SecurityException e) {
            Log.w(TAG, "tasks", e);
        }
        top.addAll(rest);
        return top;
    }

    /** the switcher's list: recent tasks, newest first, without launchers, SystemUI and ThorMenu */
    List<Entry> recents(int max) {
        List<Entry> out = new ArrayList<>();
        try {
            for (ActivityManager.RecentTaskInfo t : am.getRecentTasks(max + 4, ActivityManager.RECENT_IGNORE_UNAVAILABLE)) {
                ComponentName c = t.baseActivity != null ? t.baseActivity : t.baseIntent != null ? t.baseIntent.getComponent() : null;
                if (c == null || homePackages().contains(c.getPackageName()) || Sys.taskIsHome(t)) continue;
                Entry e = new Entry(t.taskId, Sys.taskDisplay(t), t.isRunning, c.getPackageName(), t.baseIntent);
                e.label = label(c.getPackageName());
                out.add(e);
                if (out.size() >= max) break;
            }
        } catch (SecurityException e) {
            Log.w(TAG, "recents", e);
        }
        return out;
    }

    String label(String pkg) {
        try {
            return pm.getApplicationLabel(pm.getApplicationInfo(pkg, 0)).toString();
        } catch (PackageManager.NameNotFoundException e) {
            return pkg;
        }
    }

    /** dock mode: where apps are brought back to (the TV), or -1 (where each was) */
    volatile int launchDisplay = -1;

    /**
     * Bring a task back where it was, as recents does: IActivityTaskManager.startActivityFromRecents (frameworks/base
     * ActivityTaskManagerService, START_TASKS_FROM_RECENTS), which also restores a task whose process was killed
     * (moveTaskToFront doesn't); moveTaskToFront, then the task's own intent, if that fails.
     */
    void switchTo(Entry e) {
        final int to = launchDisplay;
        ActivityOptions ro = ActivityOptions.makeBasic();
        if (to >= 0) ro.setLaunchDisplayId(to);
        try {
            // (ActivityManager.START_*: >= 0 a start; an error, a refused or blocked start, is a code below 0, not a
            // throw: then the next way)
            int r = ActivityTaskManager.getService().startActivityFromRecents(e.taskId, ro.toBundle());
            if (r >= 0) return;
            Log.w(TAG, "startActivityFromRecents #" + e.taskId + ": " + r);
        } catch (Throwable x) {
            Log.w(TAG, "startActivityFromRecents", x);
        }
        if (e.running) {
            try { am.moveTaskToFront(e.taskId, 0); return; } catch (RuntimeException x) { Log.w(TAG, "moveTaskToFront", x); }
        }
        if (e.baseIntent == null) return;
        Intent i = new Intent(e.baseIntent).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        ActivityOptions o = ActivityOptions.makeBasic();
        if (to >= 0) o.setLaunchDisplayId(to);
        else if (e.displayId >= 0) o.setLaunchDisplayId(e.displayId);
        try { context.startActivity(i, o.toBundle()); } catch (RuntimeException x) { Log.w(TAG, "relaunch", x); }
    }

    /** the last app: the newest recent task that isn't the one in front now (the pad's APP_SWITCH held) */
    void lastApp() {
        Entry now = game();
        for (Entry e : recents(4)) {
            if (now != null && e.taskId == now.taskId) continue;
            switchTo(e);
            return;
        }
    }

    /** Home: Cocoon on the top screen (its SECONDARY_HOME stays on the bottom one) */
    void home() {
        Intent i = new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_HOME)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED);
        ActivityOptions o = ActivityOptions.makeBasic();
        o.setLaunchDisplayId(0);
        try { context.startActivity(i, o.toBundle()); } catch (RuntimeException x) { Log.w(TAG, "home", x); }
    }

    /**
     * Close a task the way swiping it away in recents does: ActivityTaskManager.removeTask (MANAGE_ACTIVITY_TASKS;
     * frameworks/base core/java/android/app/ActivityTaskManager.java) removes it and ends its process when nothing
     * else of the app is running. An emulator saves what it saves when its activity is destroyed; nothing more is
     * promised (thormenu.md).
     */
    boolean close(Entry e) {
        try {
            return ActivityTaskManager.getInstance().removeTask(e.taskId);
        } catch (Throwable x) {
            Log.w(TAG, "removeTask", x);
            try { am.killBackgroundProcesses(e.packageName); } catch (RuntimeException ignored) { }
            return false;
        }
    }

    /**
     * Clean memory (stock's Settings tab): every recent task but the game's closed, and their background processes
     * killed. Returns the memory available after, less before, in MB.
     */
    long cleanMemory(Entry keep) {
        ActivityManager.MemoryInfo before = new ActivityManager.MemoryInfo();
        am.getMemoryInfo(before);
        for (Entry e : recents(32)) {
            if (keep != null && (e.taskId == keep.taskId || e.packageName.equals(keep.packageName))) continue;
            close(e);
            try { am.killBackgroundProcesses(e.packageName); } catch (RuntimeException ignored) { }
        }
        ActivityManager.MemoryInfo after = new ActivityManager.MemoryInfo();
        am.getMemoryInfo(after);
        return (after.availMem - before.availMem) / (1024 * 1024);
    }
}
