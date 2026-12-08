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

import java.io.File;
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
        Core.paletteAgain(this);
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
        Apps.setListener(HomeActivity::appsChanged);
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
            private Tile lights;	// (the tile the stick lights are to show, sent at most every 250 ms)
            private final Runnable lightsLater = this::lights;
            // the hero's backdrop: the focused game's screenshot, asked for once the focus has rested
            private Tile want;
            private File shown;	// (the game whose screenshot is up: a reload's new tile for it decodes nothing again)
            private final Runnable load = () -> {
                final Tile t = want;
                if (!backdrops || t == null || !(t.payload instanceof Library.Game)) { shown = null; v.setBackdrop(null); return; }
                final File game = ((Library.Game) t.payload).file;
                if (game.equals(shown)) return;	// (the same game after a reload: no decode, no crossfade to itself)
                float dp = a.getResources().getDisplayMetrics().density;
                Art.backdrop((Library.Game) t.payload, v.getWidth(), (int) (TopView.BACKDROP_H * dp), b -> {
                    if (want == t) { shown = game; v.setBackdrop(b); }
                    else if (b != null) b.recycle();	// (the focus moved on while it was decoded)
                });
            };
            private void lights() {
                Tile t = lights;
                if (t == null || t.average == 0) return;
                lastLeds = SystemClock.uptimeMillis();
                Hwd.latest("LEDS SCREEN " + String.format("%06x", t.average & 0xffffff));
            }
            @Override public void open(Tile t, int row) {
                // (a start already on its way: this press waits for it to be decided; the indicator shows one card)
                if (Games.starting()) return;
                int display = a.getDisplay() != null ? a.getDisplay().getDisplayId() : Display.DEFAULT_DISPLAY;
                // the loading indicator on the card from now until the launcher is hidden (onStop) or it fails; the
                // start itself is on a thread (Games.starts), its outcome back here
                v.launching(t);
                java.util.function.Consumer<String> done = failed -> {
                    if (failed == null) return;
                    // (why, on the hero for 5 s: an error chip, and "Set up" where there is a way)
                    v.loaded(true);
                    setupWay = Games.setup;
                    v.failed(Games.chip != null ? Games.chip : "Didn't start", setupWay != null);
                };
                if (t.payload instanceof Library.Game) Games.launch(a, (Library.Game) t.payload, display, done);
                else if (t.payload instanceof Apps.Entry) Games.app(a, (Apps.Entry) t.payload, display, done);
                else v.loaded(true);
            }
            // the cards holding a cover, the least recently near the view first: past COVERS_HELD the oldest lets go
            // of its picture (Art's cache may still have it), so a library's size never sets the memory used
            private final java.util.LinkedHashMap<Tile, Boolean> held = new java.util.LinkedHashMap<Tile, Boolean>(64, 0.75f, true) {
                @Override protected boolean removeEldestEntry(java.util.Map.Entry<Tile, Boolean> e) {
                    if (size() <= COVERS_HELD) return false;
                    Tile old = e.getKey();
                    if (old.payload instanceof Library.Game) { old.image = null; old.average = 0; }
                    return true;
                }
            };
            @Override public void showing(TopView.Row row, int first, int last) {
                float dp = a.getResources().getDisplayMetrics().density;
                // (box art decoded for the focused tile, the largest it is drawn: the carousel grows any tile to it)
                int w = (int) (Tokens.TILE_FOCUSED * dp), h = w;
                for (int k = first; k <= last && k < row.tiles.size(); k++) {
                    Tile t = row.tiles.get(k);
                    if (!(t.payload instanceof Library.Game)) continue;
                    File cover = ((Library.Game) t.payload).cover;
                    if (cover == null) continue;
                    held.put(t, Boolean.TRUE);
                    if (t.image == null) Art.cover(t, cover, w, h, held::containsKey, v::invalidate);
                }
            }
            @Override public void focused(Tile t) {
                want = t;
                Core.ui.removeCallbacks(load);
                Core.ui.postDelayed(load, Tokens.BACKDROP_DELAY_MS);
                // the stick lights in mode "screen": the focused picture's colour, at most 4 times a second, and the
                // last one always (a move within 250 ms of the one before is sent when the 250 ms are up)
                lights = t;
                Core.ui.removeCallbacks(lightsLater);
                long wait = lastLeds + 250 - SystemClock.uptimeMillis();
                if (wait > 0) Core.ui.postDelayed(lightsLater, wait);
                else lights();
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
            @Override public void rescan() { Core.reload(); }
            @Override public void setup() {
                Intent i = setupWay;
                setupWay = null;
                if (i == null) return;
                try { a.startActivity(i, Games.on(a.getDisplay() != null ? a.getDisplay().getDisplayId() : Display.DEFAULT_DISPLAY).toBundle()); }
                catch (RuntimeException e) { Log.w(Core.TAG, "set-up page", e); }
            }
            @Override public TopView.Page page(Tile t) { return t.payload instanceof Library.Game ? GamePage.facts(a, v, (Library.Game) t.payload) : null; }
            @Override public void pageAction(Tile t, int pill) {
                if (!(t.payload instanceof Library.Game)) return;
                Library.Game g = (Library.Game) t.payload;
                if (pill == TopView.PILL_HIDE) {
                    GamePage.hide(a, g, true);
                    fill(a, v);
                    v.setOptions(options(a));
                    if (BottomActivity.current != null) BottomActivity.current.games();
                }
                else if (pill == TopView.PILL_PERF) GamePage.nextPerf(a, v, g);
                else if (pill == TopView.PILL_EMU) GamePage.nextEmulator(a, v, g);
            }
            @Override public boolean option(int index) {
                // (by the row's words, not its place: a row added to the sheet moves no other row's meaning)
                String[] rows = options(a);
                String row = index >= 0 && index < rows.length ? rows[index] : "";
                if (row.equals(RESCAN)) { Core.reload(); return false; }
                if (row.startsWith(SHOW_HIDDEN)) {
                    GamePage.unhideAll(a);
                    fill(a, v);
                    if (BottomActivity.current != null) BottomActivity.current.games();
                    v.setOptions(options(a));
                    return false;
                }
                if (row.startsWith(BACKDROPS)) {
                    SharedPreferences p = a.getSharedPreferences("hypnos", MODE_PRIVATE);
                    p.edit().putBoolean("backdrop", !p.getBoolean("backdrop", true)).apply();
                    fill(a, v);
                    v.setOptions(options(a));
                    focused(v.focusedTile());
                    return true;
                }
                if (row.equals(HUB)) { HubBridge.open(a); return false; } // (HypnOS settings: ThorMenu's hub, on the bottom screen)
                try {
                    a.startActivity(new Intent(Settings.ACTION_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
                } catch (RuntimeException e) {
                    Log.w(Core.TAG, "the system's settings didn't open", e);
                }
                return false;
            }
        };
    }

    /** a game started from the bottom screen's search: a failure is said on this screen's hero */
    java.util.function.Consumer<String> startedFromBelow() {
        return failed -> {
            if (failed == null) return;
            setupWay = Games.setup;
            view.failed(Games.chip != null ? Games.chip : "Didn't start", setupWay != null);
        };
    }

    /** the way to set up the emulator of the last failed start (its store page), for the hero's "Set up" */
    static Intent setupWay;

    static final String RESCAN = "Rescan games", BACKDROPS = "Game backdrops", SHOW_HIDDEN = "Show hidden games",
            HUB = "HypnOS settings";

    /**
     * the options sheet's rows (Start on the top screen); Listener.option reads a row by its words. "Show hidden
     * games (n)" only while games are hidden (a game page's Hide): A on it shows them all again.
     */
    static String[] options(Context c) {
        boolean on = c.getSharedPreferences("hypnos", MODE_PRIVATE).getBoolean("backdrop", true);
        int hidden = GamePage.hidden(c).size();
        List<String> l = new ArrayList<>();
        l.add(RESCAN);
        l.add(on ? BACKDROPS + ": On" : BACKDROPS + ": Off");
        if (hidden > 0) l.add(SHOW_HIDDEN + " (" + hidden + ")");
        l.add(HUB);
        l.add("Android settings");
        return l.toArray(new String[0]);
    }

    /** the emulator chosen on this game's page (a launch.conf variant, "" for its system's own), or null: none chosen */
    static String emulatorOf(Context c, Library.Game g) { return GamePage.emulatorOf(c, g); }

    /** the favourite games (Y on a game), as "<system>/<file under its folder>": a copy, to change and store */
    static Set<String> favourites(Context c) {
        return new HashSet<>(c.getSharedPreferences("hypnos", MODE_PRIVATE).getStringSet("favourites", new HashSet<>()));
    }

    // (static: the process-wide listener must not keep this activity once a new one replaced it)
    private static void appsChanged() {
        refresh();
        if (BottomActivity.current != null) BottomActivity.current.appsChanged();
        if (BottomActivity.onTv != null) BottomActivity.onTv.appsChanged();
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
        Library lib = Core.library;
        List<TopView.Row> rows = new ArrayList<>();
        List<Tile> recent = new ArrayList<>();
        for (Library.Game g : lib.recent(10)) recent.add(tile(g));
        rows.add(new TopView.Row("Jump back in", true, recent));
        Set<String> fav = favourites(a), hidden = GamePage.hidden(a);
        for (Tile t : recent) t.favourite = fav.contains(key(t));
        // the favourites (Y on a game), in the library's order: a tab of their own after the games played last
        List<Tile> starred = new ArrayList<>();
        rows.add(new TopView.Row("Favourites", true, starred));
        // Recently added: the 10 newest files, for a week after something new came (GamePage.arrived)
        if (GamePage.arrived(a, lib)) {
            List<Tile> added = new ArrayList<>();
            for (Library.Game g : lib.newest(10 + hidden.size())) {
                if (added.size() >= 10 || hidden.contains(g.sys.id + "/" + g.rel)) continue;
                Tile t = tile(g);
                t.favourite = fav.contains(key(t));
                added.add(t);
            }
            rows.add(new TopView.Row(Systems.ADDED, true, added));
        }
        for (Library.Sys s : lib.systems) {
            if (s.games.isEmpty()) continue;
            List<Tile> l = new ArrayList<>();
            for (Library.Game g : s.games) {
                if (hidden.contains(g.sys.id + "/" + g.rel)) continue;	// (hidden from its page; Options shows them again)
                Tile t = tile(g);
                l.add(t);
                if (!fav.contains(key(t))) continue;
                t.favourite = true;
                Tile f = tile(g);
                f.favourite = true;
                starred.add(f);
            }
            if (!l.isEmpty()) rows.add(new TopView.Row(s.name, false, l));
        }
        recent.removeIf(t -> hidden.contains(key(t)));
        v.setFolder(Core.romsLabel());
        v.setData(rows, dock(a, (int) (TopView.DOCK_ICON * dp), v));
        player(a, v);
    }

    // ---- the player in the bar's avatar --------------------------------------------------------------------------
    /** the device user's name, once read ("": none worth showing); null until then */
    private static String owner;
    private static boolean ownerAsked;

    /**
     * The avatar's letter: "player = <name>" in the card's settings.conf, else the name of the device's user (Settings,
     * System, Multiple users), unless it is still the system's stand-in ("Owner"); else none, and the avatar shows the
     * HypnOS glyph. The user's name is a binder call: read once, on a thread, then given to the screens.
     */
    static void player(Activity a, TopView v) {
        String set = Core.setting("player");
        if (!set.isEmpty()) { v.setPlayer(set); return; }
        if (owner != null) { v.setPlayer(owner); return; }
        if (ownerAsked) return;
        ownerAsked = true;
        final Context app = a.getApplicationContext();
        new Thread(() -> {
            String n = "";
            try {
                android.os.UserManager um = app.getSystemService(android.os.UserManager.class);
                String name = um == null ? null : um.getUserName();
                int id = android.content.res.Resources.getSystem().getIdentifier("owner_name", "string", "android");
                String stand = id != 0 ? android.content.res.Resources.getSystem().getString(id) : "Owner";
                if (name != null && !name.trim().isEmpty() && !name.trim().equalsIgnoreCase(stand) && !name.trim().equalsIgnoreCase("Owner"))
                    n = name.trim();
            } catch (RuntimeException e) {
                Log.w(Core.TAG, "the user's name", e);
            }
            final String got = n;
            Core.ui.post(() -> {
                owner = got;
                if (Core.setting("player").isEmpty()) {
                    if (current != null) current.view.setPlayer(got);
                    if (BottomActivity.onTv != null) BottomActivity.onTv.playerChanged(got);
                }
            });
        }, "hypnos-player").start();
    }

    private static String key(Tile t) {
        Library.Game g = (Library.Game) t.payload;
        return g.sys.id + "/" + g.rel;
    }

    /**
     * a game's tile: its system as the subtitle, its play time for the hero, a plate in its system's tone. Its cover
     * is decoded once the card comes near the view (the listener's showing), not here for every game of the library.
     */
    private static Tile tile(Library.Game g) {
        Tile t = new Tile(g.title, g.sys.name, g);
        // (a game with a last-played time was played, whatever its counters say: never "Not played yet" in the recent row)
        t.meta = played(g.seconds, Math.max(g.plays, g.last > 0 ? 1 : 0));
        if (g.sys.name != null) t.tone = (g.sys.name.hashCode() & 0x7fffffff) % 3;
        return t;
    }

    /** how many cards keep their covers at most (the ones near the view; Art's cache keeps recent ones decoded) */
    static final int COVERS_HELD = 160;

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

    /** pkg pinned or unpinned; false: the dock is full and nothing changed */
    static boolean togglePin(Context c, String pkg) {
        List<Apps.Entry> apps = Apps.list();
        List<String> l = TaskRules.togglePin(pins(c), pkg, p -> entry(apps, p) != null);
        if (l == null) return false;
        c.getSharedPreferences("hypnos", MODE_PRIVATE).edit().putString("dock", String.join("\n", l)).apply();
        return true;
    }

    private static Apps.Entry entry(List<Apps.Entry> apps, String pkg) {
        for (Apps.Entry e : apps) if (e.pkg.equals(pkg)) return e;
        return null;
    }

    // (the default dock names apps an image may leave out: only the installed ones are shown)
    private static List<Tile> dock(Context c, int iconPx, TopView v) {
        List<Tile> out = new ArrayList<>();
        List<Apps.Entry> apps = Apps.list();
        for (String p : TaskRules.dockShown(pins(c), x -> entry(apps, x) != null)) {
            Apps.Entry e = entry(apps, p);
            Tile t = new Tile(e.label, null, e);
            Art.icon(t, e, iconPx, v::invalidate);
            out.add(t);
        }
        return out;
    }

    private void status() { view.setStatus(Status.time, Status.day, Status.date, Status.battery, Status.charging, Status.wifi); }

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
        Core.storageCheck();
        // (the hint for Select, only where there is a bottom screen to go to)
        view.setOther(Core.bottomDisplay(getSystemService(DisplayManager.class)) != null);
        if (Games.earlyExitCheck(this)) view.failed("Closed as it started", false);
        Games.launcherBack();
        Games.endCheck();
        Core.rescan();
        emptyCheck();
        if (BottomActivity.current != null) BottomActivity.current.tasksChanged();
        FirstRunActivity.offer(this); // (the first run, once Home is up: docs/gaming-lineage/firstrun.md)
    }

    @Override
    protected void onStop() {
        super.onStop();
        stopped = true;
        Status.unlisten(this, statusChanged);
        view.loaded(false);	// (what was starting is in front now: no indicator when Home comes back)
        Games.launcherLeft(this, HomeActivity::shown);
    }

    @Override protected void onDestroy() { Core.unlisten(libraryChanged); if (current == this) current = null; super.onDestroy(); }

    // no games yet: the folders looked at again every few seconds while Home is in front, so games copied over USB
    // appear without leaving Home (two stats per folder the last read listed)
    private final Runnable emptyTick = this::emptyCheck;
    private void emptyCheck() {
        Core.ui.removeCallbacks(emptyTick);
        if (stopped || !hasNoGames()) return;
        Core.rescan();
        Core.ui.postDelayed(emptyTick, 5000);
    }
    private static boolean hasNoGames() {
        for (Library.Sys s : Core.library.systems) if (!s.games.isEmpty()) return false;
        return true;
    }

    /** Home is on the top screen (started, not stopped), focused or not */
    static boolean shown() { return current != null && !current.stopped; }

    /** the launcher is what the player sees on the top screen now */
    static boolean inFront() { return current != null && !current.stopped && current.hasWindowFocus(); }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        // (B after the views: they have no use for it today, but one that does, a sheet or a page, comes first)
        return Keys.repeat(e) || Keys.key(e) || Keys.select(this, e) || super.dispatchKeyEvent(e) || Keys.back(e);
    }

    // (Back: Activity's own key handling ends here; B is Keys.back's, which takes it before Android makes it a Back)
    @SuppressWarnings("deprecation")
    @Override public void onBackPressed() { if (Games.running()) Games.backToGame(this); }
}
