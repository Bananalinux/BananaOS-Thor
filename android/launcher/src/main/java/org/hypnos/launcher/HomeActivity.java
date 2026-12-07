package org.hypnos.launcher;

import android.animation.ValueAnimator;
import android.app.Activity;
import android.app.ActivityOptions;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.hardware.display.DisplayManager;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.os.SystemClock;
import android.provider.Settings;
import android.util.Log;
import android.view.Display;
import android.view.KeyEvent;
import android.view.WindowInsets;
import android.view.WindowInsetsController;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

/**
 * HOME, on display 0 (the top screen): TopView with the games. It also starts the bottom screen's activity on display
 * 1 (which the system starts by itself too, as SECONDARY_HOME). The Home intent while this is already in front with a
 * game behind it takes the player back to the game.
 */
public class HomeActivity extends Activity {
    static HomeActivity current;
    private boolean stopped = true;
    private TopView view;
    private final Runnable libraryChanged = this::fill, statusChanged = this::status;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        Core.start(this);
        view = new TopView(this, Core.tokens, getResources().getDisplayMetrics().density);
        view.setListener(listener(this, view));
        view.setOptions(options(this));
        setContentView(view);
        view.requestFocus();
        immersive(this);
        motionScale();
        if (firstAppearance(this)) { view.enterWait(); afterBootAnimation(view::enterPlay); }
        fill();
        Core.listen(libraryChanged);
        Apps.setListener(() -> { fill(); if (BottomActivity.current != null) BottomActivity.current.appsChanged(); });
        startBottom();
        askFilesAccess();
    }

    // ---- motion -----------------------------------------------------------------------------------------------------

    /** the springs follow Developer options' animator duration scale (0: nothing animates), read when shown */
    static void motionScale() { Spring.durationScale = ValueAnimator.getDurationScale(); }

    private static final Set<String> appeared = new HashSet<>();

    /**
     * True once per screen kind ("top", "bottom", "tv") in the process's life: the entrance is for the launcher's
     * first appearance after the process starts (after a boot, or a restart), never for coming back Home.
     */
    static boolean firstAppearance(Activity a) {
        return appeared.add(a.getClass().getSimpleName() + (a instanceof HomeActivity ? "" : a.getDisplay() == null ? "" : a.getDisplay().getDisplayId()));
    }

    private static final List<Runnable> afterBoot = new ArrayList<>();
    private static long bootWaitFrom;

    /**
     * r once the boot animation is gone: at a boot the launcher's first window is drawn (black, Entrance waiting)
     * under the boot animation, which only then is told to end; it fades to black over 133 ms and its service stops.
     * Read from system properties (service.bootanim.completed set when it has ended; init.svc.bootanim "stopped";
     * after sys.boot_completed, nothing to wait for), polled every 50 ms, for 8 s at most. Unreadable (a sideloaded
     * copy without the platform signature): at once.
     */
    static void afterBootAnimation(Runnable r) {
        afterBoot.add(r);
        if (afterBoot.size() > 1) return;	// (already waiting)
        bootWaitFrom = SystemClock.uptimeMillis();
        Core.ui.post(bootPoll);
    }

    private static final Runnable bootPoll = new Runnable() {
        @Override public void run() {
            if (!bootAnimationGone() && SystemClock.uptimeMillis() - bootWaitFrom < 8000) { Core.ui.postDelayed(this, 50); return; }
            List<Runnable> l = new ArrayList<>(afterBoot);
            afterBoot.clear();
            for (Runnable x : l) x.run();
        }
    };

    private static boolean bootAnimationGone() {
        try {
            java.lang.reflect.Method get = Class.forName("android.os.SystemProperties").getMethod("get", String.class, String.class);
            if ("1".equals(get.invoke(null, "service.bootanim.completed", ""))) return true;
            String svc = (String) get.invoke(null, "init.svc.bootanim", "");
            if ("running".equals(svc)) return false;
            if ("stopped".equals(svc)) return true;
            // (the service's state unreadable: the animation is gone once the boot has completed)
            return "1".equals(get.invoke(null, "sys.boot_completed", ""));
        } catch (ReflectiveOperationException | RuntimeException e) {
            return true;
        }
    }

    static void immersive(Activity a) {
        a.getWindow().setDecorFitsSystemWindows(false);
        WindowInsetsController c = a.getWindow().getInsetsController();
        if (c != null) {
            c.hide(WindowInsets.Type.systemBars());
            c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
        }
    }

    /** what pressing a tile on a TopView does: games and apps start on the display the view is on */
    static TopView.Listener listener(Activity a, TopView v) {
        return new TopView.Listener() {
            private long lastLeds;
            // the hero's backdrop: the focused game's screenshot, asked for once the focus has rested
            private Tile want;
            private final Runnable load = () -> {
                final Tile t = want;
                if (!backdrops || t == null || !(t.payload instanceof Library.Game)) { v.setBackdrop(null); return; }
                float dp = a.getResources().getDisplayMetrics().density;
                Art.backdrop((Library.Game) t.payload, v.getWidth(), (int) (TopView.BACKDROP_H * dp), b -> {
                    if (want == t) v.setBackdrop(b);
                    else if (b != null) b.recycle();	// (the focus moved on while it was decoded)
                });
            };
            @Override public void open(Tile t, int row) {
                int display = a.getDisplay() != null ? a.getDisplay().getDisplayId() : Display.DEFAULT_DISPLAY;
                // the loading indicator on the card from now until the launcher is hidden (onStop) or it fails
                v.launching(t);
                String failed = null;
                if (t.payload instanceof Library.Game) failed = Games.launch(a, (Library.Game) t.payload, display);
                else if (t.payload instanceof Apps.Entry) failed = Games.app(a, (Apps.Entry) t.payload, display);
                if (failed != null) v.loaded(true);
            }
            @Override public void focused(Tile t) {
                want = t;
                Core.ui.removeCallbacks(load);
                Core.ui.postDelayed(load, Tokens.BACKDROP_DELAY_MS);
                // the stick lights in mode "screen": the focused picture's colour, at most 4 times a second
                long now = System.currentTimeMillis();
                if (t.average == 0 || now - lastLeds < 250) return;
                lastLeds = now;
                final String rgb = String.format("%06x", t.average & 0xffffff);
                new Thread(() -> Hwd.request("LEDS SCREEN " + rgb), "hypnos-leds").start();
            }
            @Override public void favourite(Tile t) {
                if (!(t.payload instanceof Library.Game)) return;
                Library.Game g = (Library.Game) t.payload;
                Set<String> f = favourites(a);
                String key = g.sys.id + "/" + g.rel;
                if (!f.remove(key)) f.add(key);
                a.getSharedPreferences("hypnos", MODE_PRIVATE).edit().putStringSet("favourites", f).apply();
                // (the tabs made again: the game is in Favourites or out of it, and its star is on each of its tiles)
                fill(a, v);
            }
            @Override public boolean option(int index) {
                if (index == 0) { Core.reload(); return false; }
                if (index == 1) {
                    SharedPreferences p = a.getSharedPreferences("hypnos", MODE_PRIVATE);
                    p.edit().putBoolean("backdrop", !p.getBoolean("backdrop", true)).apply();
                    fill(a, v);
                    v.setOptions(options(a));
                    focused(v.focusedTile());
                    return true;
                }
                try {
                    a.startActivity(new Intent(Settings.ACTION_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
                } catch (RuntimeException e) {
                    Log.w(Core.TAG, "the system's settings didn't open", e);
                }
                return false;
            }
        };
    }

    /** the options sheet's rows (Start on the top screen), in the order Listener.option reads them */
    static String[] options(Context c) {
        boolean on = c.getSharedPreferences("hypnos", MODE_PRIVATE).getBoolean("backdrop", true);
        return new String[] { "Rescan games", on ? "Game backdrops: On" : "Game backdrops: Off", "Android settings" };
    }

    /** the favourite games (Y on a game), as "<system>/<file under its folder>": a copy, to change and store */
    static Set<String> favourites(Context c) {
        return new HashSet<>(c.getSharedPreferences("hypnos", MODE_PRIVATE).getStringSet("favourites", new HashSet<>()));
    }

    /** the rows: the games played last, then each system with games; the dock: the pinned apps */
    private void fill() { fill(this, view); }

    /** the dock or the library changed outside this activity (a pin from the bottom screen) */
    static void refresh() { if (current != null) current.fill(); }

    /**
     * Screenshot backdrops behind the scene: on unless the preference "backdrop" is false or the card's settings.conf
     * says "backdrop = off" (a device short of memory: each is up to width x 270dp x 2 bytes, two while they fade).
     */
    static boolean backdrops = true;

    static void fill(Activity a, TopView v) {
        backdrops = a.getSharedPreferences("hypnos", MODE_PRIVATE).getBoolean("backdrop", true) && !"off".equals(Core.setting("backdrop"));
        float dp = a.getResources().getDisplayMetrics().density;
        // (box art decoded for the focused tile, the largest it is drawn; the cache bounds what is kept)
        int art = (int) (Tokens.TILE_FOCUSED * dp);
        Library lib = Core.library;
        List<TopView.Row> rows = new ArrayList<>();
        List<Tile> recent = new ArrayList<>();
        for (Library.Game g : lib.recent(10)) recent.add(tile(g, art, art, v));
        rows.add(new TopView.Row("Jump back in", true, recent));
        Set<String> fav = favourites(a);
        for (Tile t : recent) t.favourite = fav.contains(key(t));
        // the favourites (Y on a game), in the library's order: a tab of their own after the games played last
        List<Tile> starred = new ArrayList<>();
        rows.add(new TopView.Row("Favourites", true, starred));
        for (Library.Sys s : lib.systems) {
            if (s.games.isEmpty()) continue;
            List<Tile> l = new ArrayList<>();
            for (Library.Game g : s.games) {
                Tile t = tile(g, art, art, v);
                l.add(t);
                if (!fav.contains(key(t))) continue;
                t.favourite = true;
                Tile f = tile(g, art, art, v);
                f.favourite = true;
                starred.add(f);
            }
            rows.add(new TopView.Row(s.name, false, l));
        }
        v.setData(rows, dock(a, (int) (TopView.DOCK_ICON * dp), v));
    }

    private static String key(Tile t) {
        Library.Game g = (Library.Game) t.payload;
        return g.sys.id + "/" + g.rel;
    }

    /** a game's tile: its system as the subtitle, its play time for the hero, a plate in its system's tone */
    private static Tile tile(Library.Game g, int w, int h, TopView v) {
        Tile t = new Tile(g.title, g.sys.name, g);
        // (a game with a last-played time was played, whatever its counters say: never "Not played yet" in the recent row)
        t.meta = played(g.seconds, Math.max(g.plays, g.last > 0 ? 1 : 0));
        if (g.sys.name != null) t.tone = (g.sys.name.hashCode() & 0x7fffffff) % 3;
        Art.cover(t, g.cover, w, h, v::invalidate);
        return t;
    }

    /** "12 h played", "40 min played", "Played once", or "Not played yet" */
    static String played(long seconds, int plays) {
        if (seconds >= 3600) return seconds / 3600 + " h played";
        if (seconds >= 60) return seconds / 60 + " min played";
        return plays > 1 ? "Played " + plays + " times" : plays == 1 ? "Played once" : "Not played yet";
    }

    // ---- the dock: pinned apps (BottomActivity's Apps tab pins and unpins with X or a long press) -----------------
    static final String[] DEFAULT_DOCK = { "com.android.settings", "com.android.documentsui", "org.lineageos.aperture",
            "com.android.camera2", "org.lineageos.eleven", "com.android.vending", "com.retroarch.aarch64" };

    static List<String> pins(Context c) {
        SharedPreferences p = c.getSharedPreferences("hypnos", MODE_PRIVATE);
        String s = p.getString("dock", null);
        if (s == null) return new ArrayList<>(Arrays.asList(DEFAULT_DOCK));
        List<String> l = new ArrayList<>();
        for (String x : s.split("\n")) if (!x.isEmpty()) l.add(x);
        return l;
    }

    static void togglePin(Context c, String pkg) {
        List<String> l = pins(c);
        if (!l.remove(pkg)) l.add(pkg);
        c.getSharedPreferences("hypnos", MODE_PRIVATE).edit().putString("dock", String.join("\n", l)).apply();
    }

    private static List<Tile> dock(Context c, int iconPx, TopView v) {
        List<Tile> out = new ArrayList<>();
        List<String> pins = pins(c);
        for (String p : pins) {
            for (Apps.Entry e : Apps.list()) {
                if (!e.pkg.equals(p)) continue;
                Tile t = new Tile(e.label, null, e);
                Art.later(t, () -> e.icon(iconPx), v::invalidate);
                out.add(t);
                break;
            }
            if (out.size() == 6) break;
        }
        return out;
    }

    private void status() { view.setStatus(Status.time, Status.date, Status.battery, Status.charging, Status.wifi); }

    /** the bottom screen's activity on the second display, if there is one */
    private void startBottom() {
        Display d = Core.bottomDisplay(getSystemService(DisplayManager.class));
        if (d == null || BottomActivity.current != null) return;
        try {
            ActivityOptions o = ActivityOptions.makeBasic().setLaunchDisplayId(d.getDisplayId());
            startActivity(new Intent(this, BottomActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), o.toBundle());
        } catch (Exception e) {
            Log.w(Core.TAG, "the bottom screen's activity didn't start on display " + d.getDisplayId(), e);
        }
    }

    /** a sideloaded APK (the ROM's platform signature grants it): the system's page for all-files access, once */
    private void askFilesAccess() {
        if (Environment.isExternalStorageManager()) return;
        SharedPreferences p = getSharedPreferences("hypnos", MODE_PRIVATE);
        if (p.getBoolean("askedFiles", false)) return;
        p.edit().putBoolean("askedFiles", true).apply();
        try {
            startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + getPackageName())));
        } catch (Exception e) { Log.w(Core.TAG, "no all-files access page", e); }
    }

    @Override
    protected void onNewIntent(Intent i) {
        super.onNewIntent(i);
        // HOME again while already in front (never stopped): back to the game
        if (Intent.ACTION_MAIN.equals(i.getAction()) && i.hasCategory(Intent.CATEGORY_HOME) && !stopped && Games.running())
            Games.backToGame(this);
    }

    @Override protected void onStart() { super.onStart(); stopped = false; current = this; Status.listen(this, statusChanged); }

    @Override
    protected void onResume() {
        super.onResume();
        immersive(this);
        motionScale();
        startBottom();
        // (the hint for Select, only where there is a bottom screen to go to)
        view.setOther(Core.bottomDisplay(getSystemService(DisplayManager.class)) != null);
        Games.launcherBack();
        if (BottomActivity.current != null) BottomActivity.current.tasksChanged();
    }

    @Override
    protected void onStop() {
        super.onStop();
        stopped = true;
        Status.unlisten(this, statusChanged);
        view.loaded(false);	// (what was starting is in front now: no indicator when Home comes back)
    }

    @Override protected void onDestroy() { Core.unlisten(libraryChanged); if (current == this) current = null; super.onDestroy(); }

    /** the launcher is what the player sees on the top screen now */
    static boolean inFront() { return current != null && !current.stopped && current.hasWindowFocus(); }

    @Override public boolean dispatchKeyEvent(KeyEvent e) { return Keys.key(e) || Keys.select(this, e) || super.dispatchKeyEvent(e); }

    // (HOME has nowhere to go back to)
    @SuppressWarnings("deprecation")
    @Override public void onBackPressed() { }
}
