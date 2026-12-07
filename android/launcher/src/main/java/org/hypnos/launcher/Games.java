package org.hypnos.launcher;

import android.app.ActivityOptions;
import android.content.ClipData;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.util.Log;
import android.view.Display;
import android.widget.Toast;

import java.io.File;
import java.lang.reflect.Field;

/**
 * Starting things, always on a given display (the top screen, or the TV when docked):
 *   a game     through the launch table's entry for its system (LaunchTable), as an Intent to its emulator;
 *   an app     through its launcher activity (Apps.Entry.start);
 *   a task     back to the front as it was (Switcher.resume: never a fresh start while it runs).
 * Picking a game that is still running brings its task back instead of starting it again.
 */
final class Games {
    private static String pkg, rom, statKey;
    private static Library.Game game;

    /** the game started last, if the task of this package is its emulator's (the bottom screen's "Now playing") */
    static Library.Game playing(String taskPkg) { return pkg != null && pkg.equals(taskPkg) ? game : null; }
    private static long started;
    private static boolean told;

    static boolean running() { return pkg != null; }

    static ActivityOptions on(int displayId) { return ActivityOptions.makeBasic().setLaunchDisplayId(displayId); }

    /** a game: null when started, else why not (also shown as a toast) */
    static String launch(Context c, Library.Game g, int displayId) {
        LaunchTable t = Core.table;
        Library.Sys sys = g.sys;
        LaunchTable.Entry e = t.find(sys.id, Core.setting("launch." + sys.id));
        if (e == null) return fail(c, "No emulator is set up for " + sys.name + " (launch.conf)");
        String romPath = g.file.getPath();
        // the same game, still running: back into it
        if (e.pkg.equals(pkg) && romPath.equals(rom) && resumePackage(c, pkg, displayId)) return null;
        if (e.page().equals("browser")) {
            try {
                c.startActivity(Intent.makeMainSelectorActivity(Intent.ACTION_MAIN, Intent.CATEGORY_APP_BROWSER)
                        .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), on(displayId).toBundle());
                return null;
            } catch (Exception ex) { return fail(c, "No web browser: " + ex.getMessage()); }
        }
        if (!e.page().isEmpty()) return fail(c, sys.name + " isn't available on Android yet");
        String core = LaunchTable.coreOf(sys.run, Core.setting("core." + sys.id), e.core);
        Uri romUri = RomProvider.uriFor(c, romPath);
        Intent i = new Intent(e.action);
        String p = LaunchTable.expand(e.pkg, romPath, core);
        if (!e.activity.isEmpty()) {
            String a = LaunchTable.expand(e.activity, romPath, core);
            i.setComponent(new ComponentName(p, a.startsWith(".") ? p + a : a));
        } else i.setPackage(p);
        Uri u = null;
        if (e.data.equals("file")) u = Uri.fromFile(new File(romPath));
        else if (e.data.equals("content")) u = romUri;
        else if (!e.data.equals("none")) u = Uri.parse(LaunchTable.expand(e.data, romPath, core).replace("%ROMURI%", romUri.toString()));
        boolean grant = e.data.equals("content") || e.data.contains("%ROMURI%");
        for (String[] x : e.extras) {
            String v = LaunchTable.expand(x[1], romPath, core);
            grant |= v.contains("%ROMURI%");
            i.putExtra(x[0], v.replace("%ROMURI%", romUri.toString()));
        }
        if (grant) {
            // (the emulator reads the game through the launcher's provider: the grant on the intent and its ClipData)
            i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
            i.setClipData(ClipData.newRawUri("", romUri));
            c.grantUriPermission(p, romUri, Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
        }
        if (u != null && !e.mime.isEmpty()) i.setDataAndType(u, e.mime);
        else if (u != null) i.setData(u);
        else if (!e.mime.isEmpty()) i.setType(e.mime);
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        for (String f : e.flags) {
            try { Field fl = Intent.class.getField(f); i.addFlags(fl.getInt(null)); }
            catch (Exception ex) { Log.w(Core.TAG, "launch.conf: no Intent flag " + f); }
        }
        try {
            c.startActivity(i, on(displayId).toBundle());
        } catch (Exception ex) {
            return fail(c, "The emulator for " + sys.name + " (" + p + ") didn't start: " + ex.getMessage());
        }
        pkg = p;
        rom = romPath;
        game = g;
        statKey = sys.id + "/" + g.rel;
        started = System.currentTimeMillis();
        told = false;
        Log.i(Core.TAG, "game on display " + displayId + ": " + i);
        // the play recorded on the card (the Linux image's menu reads the same file), the clock profile and lights
        final String key = statKey;
        new Thread(() -> {
            Library.record(new File(Core.data, "playstats.tsv"), key, 1, 0, System.currentTimeMillis() / 1000);
            Hwd.request("GAME START " + sys.id + " " + (sys.perf.isEmpty() ? "balanced" : sys.perf));
        }, "hypnos-play").start();
        return null;
    }

    /** an installed app from the drawer or the dock: null when started, else why not (also shown as a toast) */
    static String app(Context c, Apps.Entry e, int displayId) {
        if (resumePackage(c, e.pkg, displayId)) return null;
        return e.start(on(displayId).toBundle()) ? null : fail(c, e.label + " didn't start");
    }

    /** a running task back to the front (the switcher) */
    static void resume(Context c, Switcher.Task t, int displayId) {
        if (!Switcher.resume(c, t.taskId, displayId)) fail(c, t.label + " can't be brought back");
    }

    /** the package's newest running task brought forward, if it has one */
    private static boolean resumePackage(Context c, String p, int displayId) {
        for (Switcher.Task t : Switcher.list(16))
            if (t.pkg.equals(p) && t.running) return Switcher.resume(c, t.taskId, displayId);
        return false;
    }

    /** the running game's task to the front again (the Home button's tap in the launcher) */
    static void backToGame(Context c) {
        if (pkg != null && !resumePackage(c, pkg, Display.DEFAULT_DISPLAY)) pkg = null;
    }

    /** the launcher over whatever is in front (the Home button's tap over a game) */
    static void toLauncher(Context c) {
        Intent i = new Intent(c, HomeActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_REORDER_TO_FRONT);
        try { c.startActivity(i, on(Display.DEFAULT_DISPLAY).toBundle()); }
        catch (Exception e) { Log.w(Core.TAG, "to the launcher", e); }
    }

    /** the launcher came back to the front: the game's play time so far, recorded once a start */
    static void launcherBack() {
        if (pkg == null || told || statKey == null) return;
        told = true;
        final String key = statKey;
        final long secs = (System.currentTimeMillis() - started) / 1000;
        new Thread(() -> {
            Library.record(new File(Core.data, "playstats.tsv"), key, 0, secs, System.currentTimeMillis() / 1000);
            Core.reload();
        }, "hypnos-play").start();
    }

    private static String fail(Context c, String why) {
        Log.w(Core.TAG, why);
        Toast.makeText(c, why, Toast.LENGTH_LONG).show();
        return why;
    }

    private Games() { }
}
