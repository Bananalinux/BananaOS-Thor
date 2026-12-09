package org.hypnos.launcher;

import android.app.ActivityManager;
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
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Starting things, always on a given display (the top screen, or the TV when docked):
 *   a game     through the launch table's entry for its system (LaunchTable), as an Intent to its emulator;
 *   an app     through its launcher activity (Apps.Entry.start);
 *   a task     back to the front as it was (Switcher.resume: never a fresh start while it runs).
 * Picking a game that is still running brings its task back instead of starting it again.
 */
final class Games {
    private static String pkg, rom, statKey, title;
    /** the game's stretches of play (main thread) */
    private static final PlayClock play = new PlayClock();
    /**
     * the play's records and hypnos-hwd's GAME START / GAME END, one at a time in the order asked: a GAME END sent
     * just before the next game's GAME START never lands after it (the daemon would drop the new game's profile)
     */
    private static final ExecutorService records = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(() -> {
            try { r.run(); }
            catch (RuntimeException e) { Log.e(Core.TAG, "recording the play", e); }
        }, "hypnos-play");
        t.setDaemon(true);
        return t;
    });
    private static Library.Game game;

    /** the game started last, if the task of this package is its emulator's (the bottom screen's "Now playing") */
    static Library.Game playing(String taskPkg) { return pkg != null && pkg.equals(taskPkg) ? game : null; }

    static boolean running() { return pkg != null; }

    static ActivityOptions on(int displayId) { return ActivityOptions.makeBasic().setLaunchDisplayId(displayId); }

    /**
     * Starts go one at a time, on a thread of their own: the launch table's entry, the game's file looked at on the
     * card, the running task looked for and brought back, the URI grant and startActivity are binder calls or disk
     * reads, kept off the main thread while the card's press and loading indicator animate. What they decide (the
     * game now played, its clock, GAME START, a toast) is taken on the main thread.
     */
    private static final ExecutorService starts = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "hypnos-start");
        t.setDaemon(true);
        return t;
    });
    /** a start on its way (main thread): another card pressed meanwhile waits for it to be decided */
    private static int startsPending;

    /** a start is on its way: a second press is not taken until it is decided (the loading indicator shows one card) */
    static boolean starting() { return startsPending > 0; }

    /**
     * done's answer on the main thread: null, started; else why not. With no done the reason is a toast; with one, the
     * caller says it (the top screen's hero: an error chip for 5 s, Games.chip, and "Set up" where Games.setup has a
     * way), so it is only logged.
     */
    private static void answer(Context c, java.util.function.Consumer<String> done, String failed) {
        Core.ui.post(() -> {
            startsPending--;
            if (failed != null) { if (done == null) fail(c, failed); else Log.w(Core.TAG, failed); }
            if (done != null) done.accept(failed);
        });
    }

    /**
     * The last failed start in a few words for the hero's error chip ("No emulator for Dreamcast"), and a way to set
     * it up (the emulator's page in an app store that has one), or null. Written on the starts thread before its
     * answer is posted, read in done on the main thread (one start at a time).
     */
    static volatile String chip;
    static volatile Intent setup;

    /** a failed start: its chip and set-up way kept for done, the long reason returned (logged) */
    private static String fault(String why, String shortWhy, Intent way) {
        chip = shortWhy;
        setup = way;
        return why;
    }

    /** the emulator's page in an installed app store (market://details), or null: no store, no way to set it up here */
    private static Intent store(Context c, String p) {
        Intent i = new Intent(Intent.ACTION_VIEW, Uri.parse("market://details?id=" + p)).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        try { return i.resolveActivity(c.getPackageManager()) != null ? i : null; }
        catch (RuntimeException e) { return null; }
    }

    /**
     * a game, started on the display; done (on the main thread, may be null) is told null once it is started, else
     * why not (also shown as a toast). The work is on the starts thread (see starts).
     */
    static void launch(Context c, Library.Game g, int displayId, java.util.function.Consumer<String> done) {
        // (what is running now, read on the main thread where it is kept)
        final String nowPkg = pkg, nowRom = rom;
        final LaunchTable t = Core.table;
        final Library.Sys sys = g.sys;
        // (the game's own emulator, chosen on its page, before the card's choice for its system)
        final String own = HomeActivity.emulatorOf(c, g), variant = own != null ? own : Core.setting("launch." + sys.id),
                coreSet = Core.setting("core." + sys.id);
        chip = null;
        setup = null;
        startsPending++;
        starts.execute(() -> {
            String why;
            try { why = start(c, g, displayId, nowPkg, nowRom, t, variant, coreSet, done); }
            catch (RuntimeException ex) { why = fault("The emulator for " + sys.name + " didn't start: " + ex.getMessage(), "Didn't start", null); }
            if (why != null) answer(c, done, why);
        });
    }

    /** launch's work (the starts thread): null when it answered done itself, else why the game didn't start */
    private static String start(Context c, Library.Game g, int displayId, String nowPkg, String nowRom, LaunchTable t,
            String variant, String coreSet, java.util.function.Consumer<String> done) {
        Library.Sys sys = g.sys;
        LaunchTable.Entry e = t.find(sys.id, variant);
        if (e == null) return fault("No emulator is set up for " + sys.name + " (launch.conf)", "No emulator for " + sys.name, null);
        String romPath = g.file.getPath();
        if (!g.file.isFile()) {
            Core.reload();	// (the card went, or the file was moved: the library is read again)
            return fault(g.title + ": the game's file isn't there any more (" + romPath + ")", "The game's file is gone", null);
        }
        String core = LaunchTable.coreOf(sys.run, coreSet, e.core);
        String p = LaunchTable.expand(e.pkg, romPath, core);
        // the same game, still running: back into it (the package as it was started: launch.conf's may hold %CORE%)
        if (p.equals(nowPkg) && romPath.equals(nowRom) && resumePackage(c, p, displayId)) {
            Core.ui.post(() -> { if (p.equals(pkg)) playing(); });
            answer(c, done, null);
            return null;
        }
        if (e.page().equals("browser")) {
            try {
                c.startActivity(Intent.makeMainSelectorActivity(Intent.ACTION_MAIN, Intent.CATEGORY_APP_BROWSER)
                        .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), on(displayId).toBundle());
                answer(c, done, null);
                return null;
            } catch (Exception ex) { return fault("No web browser: " + ex.getMessage(), "No web browser", null); }
        }
        if (!e.page().isEmpty()) return fault(sys.name + " isn't available on Android yet", sys.name + " isn't on Android yet", null);
        Uri romUri = RomProvider.uriFor(c, romPath);
        Intent i = new Intent(e.action);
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
            return installed(c, p) ? fault(sys.name + ": " + p + " has no screen that takes this game (launch.conf)", "The emulator can't open it", null)
                    : fault(sys.name + " needs its emulator, " + p + ", which isn't installed", "No emulator for " + sys.name, store(c, p));
        } catch (Exception ex) {
            return fault("The emulator for " + sys.name + " (" + p + ") didn't start: " + ex.getMessage(), "Didn't start", null);
        }
        Log.i(Core.TAG, "game on display " + displayId + ": " + i);
        Core.ui.post(() -> started(g, p, romPath));
        answer(c, done, null);
        return null;
    }

    /** the game is started (main thread): it is the one played now, its clock runs, the card and hwd are told */
    private static void started(Library.Game g, String p, String romPath) {
        Library.Sys sys = g.sys;
        pkg = p;
        rom = romPath;
        game = g;
        title = g.title;
        statKey = sys.id + "/" + g.rel;
        play.start(SystemClock.elapsedRealtime());
        // the play recorded on the card (the Linux image's menu reads the same file), the clock profile and lights
        final String key = statKey;
        final File stats = new File(Core.data, "playstats.tsv");
        final long now = System.currentTimeMillis() / 1000;
        records.execute(() -> {
            Library.record(stats, key, 1, 0, now);
            Hwd.request("GAME START " + sys.id + " " + (sys.perf.isEmpty() ? "balanced" : sys.perf));
        });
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
    static boolean earlyExitCheck(Context c) {
        if (pkg == null || !play.justStarted(SystemClock.elapsedRealtime())) return false;
        if (runningTask(pkg) != null) return false;
        // (said on the hero by the caller: "Closed as it started")
        Log.w(Core.TAG, title + " closed as it started: the emulator (" + pkg + ") may need its BIOS or another core");
        pkg = null;
        play.dropped();	// (no play time to record)
        ended();
        return true;
    }

    /**
     * the launcher is back (onResume, after launcherBack), or a task was closed from the Running tab: if the game's
     * task is gone (closed from the Thor menu or the Running tab, quit from the emulator's own menu, killed), the game
     * is over: hypnos-hwd is told (GAME END: the menu's clock profile again; GAME START's profile was kept across
     * reboots otherwise) and B or Home no longer look for it. The task list is read on a thread of its own.
     */
    static void endCheck() {
        final String p = pkg;
        final int n = play.starts();
        if (p == null) return;
        new Thread(() -> {
            if (runningTask(p) != null) return;
            Core.ui.post(() -> { if (n == play.starts() && p.equals(pkg)) { pkg = null; ended(); } });
        }, "hypnos-end").start();
    }

    private static void ended() {
        records.execute(() -> Hwd.request("GAME END"));
    }

    /**
     * the top screen's Home (docked: the TV's games) went out of view with a game running: if the game is what came to
     * the front (brought back past the launcher: ThorMenu's switcher, Android's recents), a new stretch of play, as when
     * the launcher brings it back. Without this the time played after such a return was never counted. The task list
     * is read on a thread; the stretch starts only if that screen (shown: HomeActivity::shown, BottomActivity::tvShown)
     * is still out of view by then.
     */
    @SuppressWarnings("deprecation")	// (getRunningTasks: every app's tasks with REAL_GET_TASKS)
    static void launcherLeft(Context c, java.util.function.BooleanSupplier shown) {
        final String p = pkg;
        final int n = play.starts();
        if (p == null) return;
        final ActivityManager am = c.getSystemService(ActivityManager.class);
        new Thread(() -> {
            try {
                for (ActivityManager.RunningTaskInfo t : am.getRunningTasks(8)) {
                    if (!t.isVisible() || t.topActivity == null || !p.equals(t.topActivity.getPackageName())) continue;
                    Core.ui.post(() -> {
                        if (n == play.starts() && p.equals(pkg) && !shown.getAsBoolean()) playing();
                    });
                    return;
                }
            } catch (RuntimeException e) { Log.w(Core.TAG, "tasks", e); }
        }, "hypnos-play").start();
    }

    /** the game brought back (not started): a new stretch of play (PlayClock.resumed) */
    private static void playing() { play.resumed(SystemClock.elapsedRealtime()); }

    /**
     * an installed app from the drawer or the dock, on the display; done (main thread, may be null) is told null once
     * it is started, else why not (also a toast). The task list, the task brought back and the start are on the
     * starts thread.
     */
    static void app(Context c, Apps.Entry e, int displayId, java.util.function.Consumer<String> done) {
        final String nowPkg = pkg;
        startsPending++;
        starts.execute(() -> {
            boolean ok;
            try {
                // (the game's emulator opened from the dock or the drawer brings the game back: its play is counted again)
                Switcher.Task t = runningTask(e.pkg);
                if (t != null && Switcher.resume(c, t.taskId, displayId)) {
                    Core.ui.post(() -> { if (e.pkg.equals(pkg)) playing(); });
                    answer(c, done, null);
                    return;
                }
                // (no task of the game's emulator: the game is over, whatever the emulator now opens on; it isn't B's or Home's)
                if (t == null && e.pkg.equals(nowPkg)) Core.ui.post(() -> { if (e.pkg.equals(pkg)) { pkg = null; ended(); } });
                ok = e.start(on(displayId).toBundle());
            } catch (RuntimeException ex) {
                Log.w(Core.TAG, "start " + e.pkg, ex);
                ok = false;
            }
            // (always answered, so starting() never stays true)
            answer(c, done, ok ? null : e.label + " didn't start");
        });
    }

    /** a running task back to the front (the switcher); the binder calls on a thread, the outcome on the main one */
    static void resume(Context c, Switcher.Task t, int displayId) {
        new Thread(() -> {
            final boolean ok = Switcher.resume(c, t.taskId, displayId);
            Core.ui.post(() -> {
                if (!ok) fail(c, t.label + " can't be brought back");
                else if (t.pkg.equals(pkg)) playing();	// (the game's card: its play goes on being counted)
            });
        }, "hypnos-back").start();
    }

    /** the package's newest running task brought forward, if it has one */
    private static boolean resumePackage(Context c, String p, int displayId) {
        Switcher.Task t = runningTask(p);
        return t != null && Switcher.resume(c, t.taskId, displayId);
    }

    /** the package's newest running task, or null */
    private static Switcher.Task runningTask(String p) {
        for (Switcher.Task t : Switcher.list(16)) if (t.pkg.equals(p) && t.running) return t;
        return null;
    }

    /**
     * the running game's task to the front again (Home pressed again at Home, B at Home's root, the Thor button's
     * tap). The task list is read and the task brought back on a thread (binder calls, not on the main thread while
     * the launcher animates). The new stretch of play starts at once, on the main thread, so the launcher coming back
     * right after always ends it; if the game can't be brought back it is over (unless another was started meanwhile),
     * and nothing of that stretch is recorded.
     */
    static void backToGame(Context c) {
        final String p = pkg;
        final int n = play.starts();
        if (p == null) return;
        playing();
        new Thread(() -> {
            // (-1: on the display it is on: the top screen, or the TV it was started on when docked; never moved)
            if (resumePackage(c, p, -1)) return;
            Core.ui.post(() -> {
                if (n != play.starts() || !p.equals(pkg)) return;
                pkg = null;
                play.dropped();
                ended();
            });
        }, "hypnos-back").start();
    }

    /** the launcher over whatever is in front (the Home button's tap over a game) */
    static void toLauncher(Context c) {
        Intent i = new Intent(c, HomeActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_REORDER_TO_FRONT);
        try { c.startActivity(i, on(Display.DEFAULT_DISPLAY).toBundle()); }
        catch (Exception e) { Log.w(Core.TAG, "to the launcher", e); }
    }

    /** the launcher came back to the front: this stretch of play, recorded once */
    static void launcherBack() {
        if (pkg == null || statKey == null) return;
        final long secs = play.back(SystemClock.elapsedRealtime());
        if (secs < 0) return;
        final String key = statKey;
        final File stats = new File(Core.data, "playstats.tsv");
        final long now = System.currentTimeMillis() / 1000;
        records.execute(() -> {
            Library.record(stats, key, 0, secs, now);
            Core.played();
        });
    }

    private static String fail(Context c, String why) {
        Log.w(Core.TAG, why);
        Toast.makeText(c, why, Toast.LENGTH_LONG).show();
        return why;
    }

    private Games() { }
}
