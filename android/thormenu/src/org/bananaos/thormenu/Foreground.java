package org.bananaos.thormenu;

import android.app.ActivityManager;
import android.app.ActivityTaskManager;
import android.app.TaskStackListener;
import android.os.Handler;
import android.util.Log;

import java.util.List;

/**
 * What is in front, for agent 9's per-game profiles: "PROFILE FOREGROUND <pkg> [<pkg>...]" to banana-hwd, the
 * resumed packages, top screen first (an empty list: nothing resumed), each time it changes. Event-driven, no
 * polling: the window manager's own task stack callbacks (ActivityTaskManager.registerTaskStackListener,
 * MANAGE_ACTIVITY_TASKS; frameworks/base lineage-24.0 core/java/android/app/TaskStackListener.java). After a burst
 * of callbacks (a launch gives several) the visible tasks are looked up once (Tasks.resumed()).
 *
 * The daemon answers "OK active=<pkg|none>" and tells subscribers "EVENT profile ..." (Profiles), so ThorMenu never
 * decides which package is profiled.
 */
final class Foreground {
    private static final String TAG = "ThorMenu";
    private static final long SETTLE_MS = 150;

    private final Tasks tasks;
    private final Handler worker;
    private String sent;
    private final Runnable look = this::look;

    Foreground(Tasks tasks, Handler worker) {
        this.tasks = tasks;
        this.worker = worker;
    }

    void start() {
        try {
            ActivityTaskManager.getInstance().registerTaskStackListener(new TaskStackListener() {
                @Override public void onTaskStackChanged() { changed(); }
                @Override public void onTaskMovedToFront(ActivityManager.RunningTaskInfo info) { changed(); }
                @Override public void onTaskRemoved(int taskId) { changed(); }
            });
        } catch (Throwable e) {
            Log.w(TAG, "task stack listener", e);
        }
        changed();
    }

    /** banana-hwd came back (its event connection opened again): it gets the current list whatever was sent before */
    void resend() {
        worker.post(() -> { sent = null; look(); });
    }

    private void changed() {
        worker.removeCallbacks(look);
        worker.postDelayed(look, SETTLE_MS);
    }

    static String line(List<String> pkgs) {
        StringBuilder b = new StringBuilder("PROFILE FOREGROUND");
        for (String p : pkgs) b.append(' ').append(p);
        return b.toString();
    }

    private void look() {
        String l = line(tasks.resumed());
        if (l.equals(sent)) return;
        // (kept only when the daemon took it: a daemon that starts later gets it at resend())
        if (Hwd.ok(l)) sent = l;
    }
}
