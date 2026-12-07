package org.hypnos.launcher;

import android.app.ActivityOptions;
import android.content.ClipData;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.os.SystemClock;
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
    private static String pkg, rom, statKey, title;
    private static long started;
    /** told: this stretch of play is recorded; fresh: the game was started (not brought back), for earlyExitCheck */
    private static boolean told, fresh;
    /** counts the starts (main thread): a check made for one start never ends the next */
    private static int starts;
    /** the launcher back this soon after a start, with the game's task gone: the game closed as it started */
    static final long EARLY_EXIT_MS = 5000;

    static boolean running() { return pkg != null; }

    static ActivityOptions on(int displayId) { return ActivityOptions.makeBasic().setLaunchDisplayId(displayId); }

    /** a game: null when started, else why not (also shown as a toast) */
    static String launch(Context c, Library.Game g, int displayId) {
        LaunchTable t = Core.table;
        Library.Sys sys = g.sys;
        LaunchTable.Entry e = t.find(sys.id, Core.setting("launch." + sys.id));
        if (e == null) return fail(c, "No emulator is set up for " + sys.name + " (launch.conf)");
        String romPath = g.file.getPath();
        if (!g.file.isFile()) {
            Core.reload();	// (the card went, or the file was moved: the library is read again)
            return fail(c, g.title + ": the game's file isn't there any more (" + romPath + ")");
        }
        // the same game, still running: back into it
        if (e.pkg.equals(pkg) && romPath.equals(rom) && resumePackage(c, pkg, displayId)) { playing(); return null; }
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
        } catch (android.content.ActivityNotFoundException ex) {
            return fail(c, installed(c, p) ? sys.name + ": " + p + " has no screen that takes this game (launch.conf)"
                    : sys.name + " needs its emulator, " + p + ", which isn't installed");
        } catch (Exception ex) {
            return fail(c, "The emulator for " + sys.name + " (" + p + ") didn't start: " + ex.getMessage());
        }
        pkg = p;
        rom = romPath;
        title = g.title;
        statKey = sys.id + "/" + g.rel;
        started = SystemClock.elapsedRealtime();	// (a duration: not the wall clock, which a network time sync moves)
        told = false;
        fresh = true;
        starts++;
        Log.i(Core.TAG, "game on display " + displayId + ": " + i);
        // the play recorded on the card (the Linux image's menu reads the same file), the clock profile and lights
        final String key = statKey;
        new Thread(() -> {
            Library.record(new File(Core.data, "playstats.tsv"), key, 1, 0, System.currentTimeMillis() / 1000);
            Hwd.request("GAME START " + sys.id + " " + (sys.perf.isEmpty() ? "balanced" : sys.perf));
        }, "hypnos-play").start();
        return null;
    }

    private static boolean installed(Context c, String p) {
        try { c.getPackageManager().getPackageInfo(p, 0); return true; }
        catch (Exception e) { return false; }
    }

    /**
     * the launcher is back (onResume): a game started moments ago whose task no longer runs closed as it started (a
     * ROM the emulator refused, a missing BIOS, a crash). The emulator may have said why; if it didn't, nothing else
     * would, so the launcher says so. Only in that short window, so the task list is read once per start at most.
     */
    static void earlyExitCheck(Context c) {
        if (pkg == null || told || !fresh || SystemClock.elapsedRealtime() - started > EARLY_EXIT_MS) return;
        for (Switcher.Task t : Switcher.list(16)) if (t.pkg.equals(pkg) && t.running) return;
        fail(c, title + " closed as it started: the emulator (" + pkg + ") may need its BIOS or another core");
        pkg = null;
        told = true;	// (no play time to record)
        ended();
    }

    /**
     * the launcher is back (onResume, after launcherBack), or a task was closed from the Running tab: if the game's
     * task is gone (closed from the Thor menu or the Running tab, quit from the emulator's own menu, killed), the game is over: hypnos-hwd is told (GAME END: the menu's clock profile
     * again; GAME START's profile was kept across reboots otherwise) and B or Home no longer look for it. The task list
     * is read on a thread of its own.
     */
    static void endCheck() {
        final String p = pkg;
        final int n = starts;
        if (p == null) return;
        new Thread(() -> {
            for (Switcher.Task t : Switcher.list(16)) if (t.pkg.equals(p) && t.running) return;
            Core.ui.post(() -> { if (n == starts && p.equals(pkg)) { pkg = null; ended(); } });
        }, "hypnos-end").start();
    }

    private static void ended() {
        new Thread(() -> Hwd.request("GAME END"), "hypnos-play").start();
    }

    /**
     * the game brought back (not started): a new stretch of play, recorded when the launcher is back again. Only once
     * the last stretch was recorded: brought forward from the bottom screen while it was playing all along (its card in
     * the Running tab), its time so far is still to be counted.
     */
    private static void playing() {
        if (!told) return;
        started = SystemClock.elapsedRealtime();
        told = false;
        fresh = false;
    }

    /** an installed app from the drawer or the dock: null when started, else why not (also shown as a toast) */
    static String app(Context c, Apps.Entry e, int displayId) {
        if (resumePackage(c, e.pkg, displayId)) return null;
        return e.start(on(displayId).toBundle()) ? null : fail(c, e.label + " didn't start");
    }

    /** a running task back to the front (the switcher) */
    static void resume(Context c, Switcher.Task t, int displayId) {
        if (!Switcher.resume(c, t.taskId, displayId)) fail(c, t.label + " can't be brought back");
        else if (t.pkg.equals(pkg)) playing();	// (the game's card: its play goes on being counted)
    }

    /** the package's newest running task brought forward, if it has one */
    private static boolean resumePackage(Context c, String p, int displayId) {
        for (Switcher.Task t : Switcher.list(16))
            if (t.pkg.equals(p) && t.running) return Switcher.resume(c, t.taskId, displayId);
        return false;
    }

    /** the running game's task to the front again (Home pressed again at Home, B at Home's root) */
    static void backToGame(Context c) {
        // (-1: on the display it is on: the top screen, or the TV it was started on when docked; never moved)
        if (pkg == null) return;
        if (resumePackage(c, pkg, -1)) playing();
        else { pkg = null; ended(); }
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
        final long secs = (SystemClock.elapsedRealtime() - started) / 1000;
        new Thread(() -> {
            Library.record(new File(Core.data, "playstats.tsv"), key, 0, secs, System.currentTimeMillis() / 1000);
            Core.played();
        }, "hypnos-play").start();
    }

    private static String fail(Context c, String why) {
        Log.w(Core.TAG, why);
        Toast.makeText(c, why, Toast.LENGTH_LONG).show();
        return why;
    }

    private Games() { }
}
