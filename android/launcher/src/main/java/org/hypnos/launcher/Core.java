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
    static File roms, data;
    /** the latest table and library (replaced whole by each reload, read on the main thread) */
    static volatile LaunchTable table = new LaunchTable();
    static volatile Library library = new Library();
    static Tokens tokens;

    private static final List<Runnable> listeners = new ArrayList<>();
    private static final ExecutorService loader = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "hypnos-library");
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
        Apps.init(app);
        Hwd.listen();
        reload();
        Gestures.start(app); // (window gestures: docs/gaming-lineage/gestures.md)
    }

    /** a screen wants to know when the library changed (called on the main thread) */
    static void listen(Runnable r) { listeners.add(r); }
    static void unlisten(Runnable r) { listeners.remove(r); }

    /** the table and the games read again (start, the card mounted, a game's play time recorded) */
    static void reload() {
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
            int games = 0;
            for (Library.Sys s : lib.systems) games += s.games.size();
            Log.i(TAG, "library: " + lib.systems.size() + " systems, " + games + " games in " + (System.currentTimeMillis() - t0) + " ms");
            ui.post(() -> {
                table = t;
                library = lib;
                for (Runnable r : new ArrayList<>(listeners)) r.run();
            });
        });
    }

    /** settings.conf on the card: one key (launch.<id>, core.<id>), or "" */
    static String setting(String key) {
        Properties p = new Properties();
        try (InputStream in = new FileInputStream(new File(data, "settings.conf"))) { p.load(in); }
        catch (IOException e) { return ""; }
        return p.getProperty(key, "").trim();
    }

    /** the second built-in display (the Thor's bottom screen), or null */
    static Display bottomDisplay(DisplayManager dm) {
        for (Display d : dm.getDisplays())
            if (d.getDisplayId() != Display.DEFAULT_DISPLAY && (d.getFlags() & Display.FLAG_PRIVATE) == 0
                    && (d.getFlags() & Display.FLAG_PRESENTATION) == 0)
                return d;
        return null;
    }

    /**
     * Where the games are: roms/ on a removable card that has one (/storage/<uuid>/roms), else on the shared storage
     * (/sdcard/roms). banana/ beside it holds settings.conf, playstats.tsv and the card's launch.conf, as on
     * BananaOS's card. Needs all-files access (MANAGE_EXTERNAL_STORAGE: the platform signature grants it).
     */
    private static void pickStorage() {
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
