package org.hypnos.launcher;

import android.content.Context;
import android.hardware.display.DisplayManager;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;
import android.util.Log;
import android.view.Display;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Properties;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * The launcher's process-wide state: where the games are, the launch table and the library, read on a worker thread
 * and handed to the screens on the main thread. Started once by the Application, before any activity.
 */
public final class Core {
    static final String TAG = "hypnos";

    static Context app;
    static final Handler ui = new Handler(Looper.getMainLooper());
    /** roms/ and banana/ (picked again when the card comes or goes: read them once per use) */
    static volatile File roms, data;
    /** the latest table and library (replaced whole by each reload, read on the main thread) */
    static volatile LaunchTable table = new LaunchTable();
    static volatile Library library = new Library();
    static Tokens tokens;
    /** ThorMenu is installed: the Thor button is its (ThorButton), and the launcher doesn't listen to it */
    static boolean thorMenu;

    private static final List<Runnable> listeners = new ArrayList<>();
    /**
     * the library's thread. What a read throws is logged and the screens keep the library they have: an exception
     * left to the thread would end the process, and a read that throws at start (something on the card no code
     * foresaw) would then end it at every start, the HOME app in a crash loop.
     */
    private static final ExecutorService loader = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(() -> {
            try { r.run(); }
            catch (RuntimeException | OutOfMemoryError e) { Log.e(TAG, "reading the library failed: the last one stays", e); }
        }, "hypnos-library");
        t.setDaemon(true);
        return t;
    });
    private static boolean started;

    static synchronized void start(Context ctx) {
        if (started) return;
        started = true;
        app = ctx.getApplicationContext();
        tokens = Tokens.from(app);
        pickStorage();
        watchStorage();
        Apps.init(app);
        try { app.getPackageManager().getPackageInfo(TaskRules.THORMENU, 0); thorMenu = true; }
        catch (android.content.pm.PackageManager.NameNotFoundException e) { thorMenu = false; }
        if (!thorMenu) Hwd.listen();
        reload();
        Gestures.start(app); // (window gestures: docs/gaming-lineage/gestures.md)
    }

    /**
     * the palette read again, for an activity being made: a wallpaper or theme color change makes Android recreate the
     * activities (new overlays), but this persistent process outlives them, so the colors read at its start would
     * stay until a reboot
     */
    static void paletteAgain(Context c) { tokens = Tokens.from(c); }

    /** a screen wants to know when the library changed (called on the main thread) */
    static void listen(Runnable r) { listeners.add(r); }
    static void unlisten(Runnable r) { listeners.remove(r); }

    /** the table and the games read again (start, the card mounted, a game's play time recorded) */
    static void reload() {
        final File data = Core.data, roms = Core.roms;	// (the storage this read is for, whatever is picked meanwhile)
        loader.execute(() -> {
            long t0 = System.currentTimeMillis();
            LaunchTable t = new LaunchTable();
            try (InputStream in = app.getAssets().open("launch.conf")) { t.load(in, "apk:launch.conf"); }
            catch (IOException e) { Log.w(TAG, "no launch.conf in the APK", e); }
            t.load(new File("/vendor/etc/hypnos/launch.conf"));
            t.load(new File("/system_ext/etc/hypnos/launch.conf"));
            t.load(new File(data, "launch.conf"));
            for (String w : t.warnings) Log.w(TAG, "launch table: " + w);
            Library lib = new Library();
            try (InputStream in = app.getAssets().open("systems.conf")) {
                lib.loadSystems(in, new File(data, "systems.conf"), t);
            } catch (IOException e) { Log.w(TAG, "no systems.conf in the APK", e); }
            lib.loadStats(new File(data, "playstats.tsv"));
            lib.scan(roms);
            Properties set = new Properties();
            try (InputStream in = new FileInputStream(new File(data, "settings.conf"))) { set.load(in); }
            catch (IOException | IllegalArgumentException e) { set.clear(); }
            int games = 0;
            for (Library.Sys s : lib.systems) games += s.games.size();
            Log.i(TAG, "library: " + lib.systems.size() + " systems, " + games + " games in " + (System.currentTimeMillis() - t0) + " ms");
            ui.post(() -> {
                table = t;
                library = lib;
                settings = set;
                for (Runnable r : new ArrayList<>(listeners)) r.run();
            });
        });
    }

    private static volatile Properties settings = new Properties();

    /**
     * A game's play was recorded: the stats read again, on the loader. The whole library only if a folder changed
     * (or the storage moved); else the same games with their new counters (Library.withStats), so coming back from a
     * game doesn't scan the whole card (and look for every game's cover) again.
     */
    static void played() {
        final File data = Core.data, roms = Core.roms;
        loader.execute(() -> {
            final Library old = library;
            if (old.scanned == null || !old.scanned.equals(roms) || old.stamp() != old.stamped) { reload(); return; }
            final Library lib = old.withStats(new File(data, "playstats.tsv"));
            ui.post(() -> {
                // (a whole read published meanwhile may have read the file before this play was written: again)
                if (library != old) { reload(); return; }
                library = lib;
                for (Runnable r : new ArrayList<>(listeners)) r.run();
            });
        });
    }

    /**
     * The launcher is in front again (or still shows no games): the games read again if any folder the library was
     * read from changed since (games copied over USB or with a file manager), else nothing more than two stats per folder.
     * The card coming or going is watchStorage's.
     */
    static void rescan() {
        final Library lib = library;
        final File roms = Core.roms;
        loader.execute(() -> {
            if (lib.scanned == null || !lib.scanned.equals(roms) || lib.stamp() == lib.stamped) return;
            Log.i(TAG, "the games' folders changed: the games read again");
            reload();
        });
    }

    /**
     * settings.conf on the card: one key (launch.<id>, core.<id>, backdrop), or "". Read with the library (on the
     * loader thread, at each reload), not from the card on the main thread at each launch.
     */
    static String setting(String key) { return settings.getProperty(key, "").trim(); }

    /** the games folder really used, for people: "SD card/roms" or "Internal storage/roms" (the empty panel says it) */
    static String romsLabel() {
        File r = roms;
        if (r == null) return "";
        String p = r.getPath();
        return (p.startsWith("/storage/emulated") || p.startsWith("/sdcard") || p.startsWith("/data") ? "Internal storage" : "SD card") + "/" + r.getName();
    }

    /** the second built-in display (the Thor's bottom screen), or null */
    static Display bottomDisplay(DisplayManager dm) {
        for (Display d : dm.getDisplays())
            if (d.getDisplayId() != Display.DEFAULT_DISPLAY && (d.getFlags() & Display.FLAG_PRIVATE) == 0
                    && (d.getFlags() & Display.FLAG_PRESENTATION) == 0)
                return d;
        return null;
    }

    // ---- the card coming and going -----------------------------------------------------------------------------

    private static volatile boolean granted;	// (all-files access when the storage was picked)
    private static final Runnable repick = Core::storageChanged;

    /**
     * The launcher is persistent: it starts early in the boot, often before vold has mounted the card, and stays up
     * while a card is put in or taken out. Each volume's change (and all-files access granted later: storageCheck)
     * picks the storage again and, if anything moved, reads the games again. Debounced: a card goes through several
     * states (checking, mounted) in a row.
     */
    private static void watchStorage() {
        try {
            app.getSystemService(StorageManager.class).registerStorageVolumeCallback(app.getMainExecutor(),
                    new StorageManager.StorageVolumeCallback() {
                        @Override public void onStateChanged(StorageVolume v) {
                            ui.removeCallbacks(repick);
                            ui.postDelayed(repick, 500);
                        }
                    });
        } catch (RuntimeException e) { Log.w(TAG, "no storage volume callback", e); }
    }

    /** a screen came to the front: all-files access may have been granted since the storage was picked */
    static void storageCheck() {
        if (!granted && Environment.isExternalStorageManager()) storageChanged();
    }

    /**
     * the storage picked again on the loader: a card's folders looked at (and banana/ made) through FUSE while vold is
     * still busy with it is no work for the main thread; the reads it may ask for queue behind it on the same thread
     */
    private static void storageChanged() {
        loader.execute(() -> {
            File r = roms, d = data;
            boolean g = granted;
            pickStorage();
            if (!r.equals(roms) || !d.equals(data) || g != granted) {
                Log.i(TAG, "storage changed: the games read again");
                reload();
            }
        });
    }

    /**
     * Where the games are: roms/ on a removable card that has one (/storage/<uuid>/roms), else on the shared storage
     * (/sdcard/roms). banana/ beside it holds settings.conf, playstats.tsv and the card's launch.conf, as on
     * BananaOS's card. Needs all-files access (MANAGE_EXTERNAL_STORAGE: the platform signature grants it).
     */
    private static void pickStorage() {
        granted = Environment.isExternalStorageManager();
        File base = null;
        StorageManager sm = app.getSystemService(StorageManager.class);
        for (StorageVolume v : sm.getStorageVolumes()) {
            File dir = v.getDirectory();
            if (dir != null && v.isRemovable() && Environment.MEDIA_MOUNTED.equals(v.getState()) && new File(dir, "roms").isDirectory()) { base = dir; break; }
        }
        if (base == null) base = Environment.getExternalStorageDirectory();
        roms = new File(base, "roms");
        data = new File(base, "banana");
        if (!data.mkdirs() && !data.isDirectory()) {
            // (no access to the shared storage yet: the app's own folder until it is granted)
            data = new File(app.getFilesDir(), "banana");
            data.mkdirs();
        }
        Log.i(TAG, "games in " + roms + ", data in " + data);
    }

    private Core() { }
}
