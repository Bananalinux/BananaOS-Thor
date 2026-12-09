package org.hypnos.thormenu;

import android.app.ActivityManager;
import android.app.ActivityOptions;
import android.app.Instrumentation;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.graphics.PixelFormat;
import android.graphics.drawable.Drawable;
import android.hardware.display.DisplayManager;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;
import android.os.Message;
import android.os.Process;
import android.os.SystemClock;
import android.util.Log;
import android.util.LruCache;
import android.view.Display;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.WindowManager;

import java.util.ArrayList;
import java.util.List;
import java.util.Map;

/**
 * ThorMenu's heart: the Thor key's presses, the menu's model and its two ways onto the screen, and every control's
 * change sent to its backend on the worker thread.
 *
 * Where the menu is drawn: the bottom screen, as on the stock Thor (the top screen when the bottom one is off). How:
 *   - the game on another screen (the usual case: the game on top, the menu on the bottom): an activity on the
 *     bottom display (MenuActivity). Android resumes the top activity of each display at once (multi-resume), so the
 *     game is neither paused nor stopped, and launching it moves the key focus to the bottom display, which is what
 *     gives the menu the pad. Back to the game: the game's task brought to the front again, which moves the focus
 *     back to its display.
 *   - the game on the same screen (bottom-only mode, or a game the owner put on the bottom): an overlay window
 *     (TYPE_APPLICATION_OVERLAY) over it. The game's activity keeps running; only its window loses the key focus
 *     while the menu is up, and gets it back when the window goes.
 */
final class Menu implements MenuView.Callbacks, ThorKey.Listener {
    static final String TAG = "ThorMenu";
    static final long HOLD_MS = 2000; // (stock's long press time isn't published; S5 in thormenu.md asked its users)
    static final long APP_SWITCH_HOLD_MS = 500; // (Android's own long press is 400-500 ms)
    // The tabs, by what a player comes for (docs/gaming-lineage/structure.md): Quick (TAB_MODE) is what changes in
    // the middle of a game, Apps (TAB_TASK) is what is running, Device (TAB_SETTINGS) is everything set once, in
    // groups. Stock's names were Mode, Task and Settings.
    private static final String[] TABS = { "Quick", "Apps", "Device" };
    private static final int TAB_MODE = 0, TAB_TASK = 1, TAB_SETTINGS = 2;

    final Context app;
    final Handler ui = new Handler(Looper.getMainLooper());
    final Handler worker;
    final Controls controls;
    final Tasks tasks;
    final Foreground foreground;
    final Profiles profiles;
    final Dock dock;
    final Recorder recorder;
    final DeepSleep deepSleep;
    final Hud hud;                  // the in-game strip (docs/gaming-lineage/hud.md)
    final ThorKey key;
    final ThorKey appSwitch;        // the pad's APP_SWITCH (cocoon mode): tap the switcher, hold the last app

    @SuppressWarnings({"unchecked", "rawtypes"})
    private final List<Row>[] rows = new List[] { new ArrayList<Row>(), new ArrayList<Row>(), new ArrayList<Row>() };
    private Controls.Snapshot snap = new Controls.Snapshot();
    private final LruCache<String, Drawable> iconCache = new LruCache<>(24);

    // what is on screen
    private boolean shown;
    private MenuView view;           // the overlay's view, or the activity's
    private WindowManager overlayWm;
    private MenuActivity activity;
    private Tasks.Entry game;        // the game behind the menu, at open
    /** Close game's and an app row's question (asked once); GAME: Close game's subject, else a task id */
    private final Confirm confirm = new Confirm();
    private static final Object GAME = "game";
    private Row askingRow;           // the row whose X asks now, or null
    private int firstTab;
    private final Runnable tick = this::tick;
    private Runnable closing;        // the last menu's window, still springing out

    Menu(Context app) {
        this.app = app;
        HandlerThread t = new HandlerThread("thormenu-worker", Process.THREAD_PRIORITY_DEFAULT);
        t.start();
        // (what a worker job throws is logged and that job dropped: left to the thread, it would end this persistent
        // process mid-game, and with it the screen state held for its life: dock mode, a screen turned off)
        worker = new Handler(t.getLooper()) {
            @Override public void dispatchMessage(Message m) {
                try {
                    super.dispatchMessage(m);
                } catch (RuntimeException e) {
                    Log.e(TAG, "a worker job failed", e);
                }
            }
        };
        controls = new Controls(app);
        tasks = new Tasks(app);
        foreground = new Foreground(tasks, worker);
        profiles = new Profiles(app);
        dock = new Dock(app, controls, tasks, worker);
        recorder = new Recorder(app);
        deepSleep = new DeepSleep(app.createDeviceProtectedStorageContext().getSharedPreferences("thormenu", Context.MODE_PRIVATE));
        hud = new Hud(app, controls, tasks, ui, worker, app.createDeviceProtectedStorageContext().getSharedPreferences("thormenu", Context.MODE_PRIVATE));
        key = new ThorKey(new ThorKey.Scheduler() {
            @Override public void schedule(Runnable r, long ms) { ui.postDelayed(r, ms); }
            @Override public void cancel(Runnable r) { ui.removeCallbacks(r); }
        }, this, HOLD_MS);
        appSwitch = new ThorKey(new ThorKey.Scheduler() {
            @Override public void schedule(Runnable r, long ms) { ui.postDelayed(r, ms); }
            @Override public void cancel(Runnable r) { ui.removeCallbacks(r); }
        }, new ThorKey.Listener() {
            @Override public void onTap() { if (shown) dismiss(true); else open(TAB_TASK); }
            @Override public void onHold() { if (shown) dismiss(false); worker.post(tasks::lastApp); }
        }, APP_SWITCH_HOLD_MS);
        buildRows();
    }

    private boolean screenOn() {
        android.os.PowerManager pm = app.getSystemService(android.os.PowerManager.class);
        return pm == null || pm.isInteractive();
    }

    void start() {
        // the key from our DeviceKeyHandler in system_server (KeyHandler.java); only a sender holding INJECT_EVENTS
        IntentFilter f = new IntentFilter(KeyHandler.ACTION_KEY);
        app.registerReceiver(new BroadcastReceiver() {
            @Override public void onReceive(Context c, Intent i) {
                boolean down = i.getBooleanExtra(KeyHandler.EXTRA_DOWN, false);
                if (KeyHandler.KEY_THOR_CANCEL.equals(i.getStringExtra(KeyHandler.EXTRA_KEY))) { key.cancel(); return; } // (a window chord: gestures.md)
                if (KeyHandler.KEY_APP_SWITCH.equals(i.getStringExtra(KeyHandler.EXTRA_KEY))) appSwitch.edge(down, ThorKey.KEY_HANDLER);
                else key.edge(down, ThorKey.KEY_HANDLER);
            }
        }, f, KeyHandler.SENDER_PERMISSION, ui, Context.RECEIVER_EXPORTED);
        // the key from hypnos-hwd, where the key handler isn't loaded
        // and per-game profiles' events (fps, dnd: Profiles); a daemon that (re)starts gets the foreground again
        Hwd.subscribe(line -> {
            Profiles.Event pe = Profiles.parse(line);
            if (pe != null) worker.post(() -> profiles.apply(pe));
            else ui.post(() -> key.hwdLine(line, screenOn())); // (a press that wakes the Thor is not the menu's)
        }, foreground::resend, () -> ui.post(key::forget));
        // the screen going off: the menu goes, a recording stops (a dark screen), deep sleep (if chosen) begins;
        // on again: Doze back to its own rules
        IntentFilter screen = new IntentFilter(Intent.ACTION_SCREEN_OFF);
        screen.addAction(Intent.ACTION_SCREEN_ON);
        app.registerReceiver(new BroadcastReceiver() {
            @Override public void onReceive(Context c, Intent i) {
                // (hypnos-hwd is told both: lit, the stick lights keep the SoC awake; PROTOCOL.md, SUSPEND / RESUME)
                if (Intent.ACTION_SCREEN_ON.equals(i.getAction())) { worker.post(() -> { Hwd.ok("RESUME"); deepSleep.unforce(); }); return; }
                if (shown) dismiss(false);
                worker.post(() -> { recorder.stop(); deepSleep.screenOff(); Hwd.ok("SUSPEND"); });
            }
        }, screen, null, ui, Context.RECEIVER_NOT_EXPORTED);
        // the recording notification's Stop (our own PendingIntent, so a receiver closed to others)
        app.registerReceiver(new BroadcastReceiver() {
            @Override public void onReceive(Context c, Intent i) { worker.post(() -> { recorder.stop(); ui.post(Menu.this::recordRow); }); }
        }, new IntentFilter(Recorder.ACTION_STOP), null, ui, Context.RECEIVER_NOT_EXPORTED);
        // a package installed, updated, changed (an app enabled or disabled) or removed: the launchers are looked up again
        IntentFilter pkgs = new IntentFilter(Intent.ACTION_PACKAGE_ADDED);
        pkgs.addAction(Intent.ACTION_PACKAGE_REMOVED);
        pkgs.addAction(Intent.ACTION_PACKAGE_CHANGED);
        pkgs.addAction(Intent.ACTION_PACKAGE_REPLACED);
        pkgs.addDataScheme("package");
        app.registerReceiver(new BroadcastReceiver() {
            @Override public void onReceive(Context c, Intent i) { tasks.forgetHomes(); }
        }, pkgs, null, worker, Context.RECEIVER_NOT_EXPORTED);
        worker.post(deepSleep::unforce); // (a forced idle left by a ThorMenu that died while the screen was off)
        foreground.start();
        hud.start();
        // a theme or wallpaper color change arrives as a configuration change: the open menu takes the new colors
        app.registerComponentCallbacks(new android.content.ComponentCallbacks() {
            @Override public void onConfigurationChanged(android.content.res.Configuration cfg) {
                if (view != null) view.setTheme(Palette.read(app));
            }
            @Override public void onLowMemory() { }
        });
        worker.post(() -> {
            controls.applyAutoLock();
            if (controls.load().landscape == Boolean.TRUE) controls.applyLandscape();
            Controls.Snapshot s = controls.load();
            ui.post(() -> bind(s));
        });
    }

    // ---- the key ----------------------------------------------------------------------------------------------------
    @Override public void onTap() {
        if (shown) dismiss(true); else open();
    }

    /** held: the bottom screen off, or both screens on again (stock's long press) */
    @Override public void onHold() {
        final int next = Options.stateAfterHold(controls.screenState());
        Log.i(TAG, "Thor key held: screen state " + controls.screenState() + " -> " + next);
        if (shown) dismiss(false);
        worker.post(() -> applyScreen(next));
    }

    /** (worker) a screen state from the Screens row or the held key: dock mode in and out through Dock */
    private boolean applyScreen(int state) {
        final int d = controls.dockState();
        if (d >= 0 && state == d) return dock.enter();
        return dock.leave(state);
    }

    // ---- open and close ----------------------------------------------------------------------------------------------
    void open() { open(TAB_MODE); }

    /** open on a tab (the Task tab for the pad's APP_SWITCH) */
    void open(int firstTab) {
        if (shown) return;
        if (closing != null) closing.run(); // (still springing out: gone now)
        shown = true;
        game = tasks.game();
        Display target = controls.menuDisplay();
        boolean sameScreen = game != null && (game.displayId == target.getDisplayId() || game.displayId < 0);
        this.firstTab = firstTab;
        refresh(firstTab);
        if (sameScreen) showOverlay(target);
        else showActivity(target);
        ui.removeCallbacks(tick);
        ui.post(tick);
    }

    private void showOverlay(Display d) {
        Context c = app.createDisplayContext(d).createWindowContext(WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY, null);
        overlayWm = c.getSystemService(WindowManager.class);
        MenuView v = new MenuView(c, this, Palette.read(app));
        WindowManager.LayoutParams lp = new WindowManager.LayoutParams(
            WindowManager.LayoutParams.MATCH_PARENT, WindowManager.LayoutParams.MATCH_PARENT,
            WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
            WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN | WindowManager.LayoutParams.FLAG_HARDWARE_ACCELERATED,
            PixelFormat.TRANSLUCENT);
        lp.gravity = Gravity.TOP | Gravity.START;
        lp.setTitle("ThorMenu");
        lp.setFitInsetsTypes(0);
        lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
        // nothing about this window may move the game's: it provides no insets, never touches the input method (no
        // resize, no keyboard), and is drawn into its own hardware-accelerated surface over the game's
        lp.flags |= WindowManager.LayoutParams.FLAG_ALT_FOCUSABLE_IM;
        lp.softInputMode = WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_HIDDEN | WindowManager.LayoutParams.SOFT_INPUT_ADJUST_NOTHING;
        try {
            overlayWm.addView(v, lp);
        } catch (RuntimeException e) {
            Log.w(TAG, "overlay refused; the activity instead", e);
            overlayWm = null;
            showActivity(d);
            return;
        }
        attach(v);
        v.requestFocus();
    }

    private void showActivity(Display d) {
        ActivityOptions o = ActivityOptions.makeBasic();
        o.setLaunchDisplayId(d.getDisplayId());
        Intent i = new Intent(app, MenuActivity.class)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_NO_ANIMATION);
        try {
            app.startActivity(i, o.toBundle());
        } catch (RuntimeException e) {
            Log.w(TAG, "menu activity", e);
            shown = false;
        }
    }

    /** MenuActivity is up: its view is the menu */
    void attached(MenuActivity a, MenuView v) {
        if (!shown) { a.finish(); return; }
        activity = a;
        attach(v);
    }

    /** MenuActivity went away by itself (another app over it, Home): the menu is closed */
    void detached(MenuActivity a) {
        if (activity != a) return;
        activity = null;
        view = null;
        shown = false;
        ui.removeCallbacks(tick);
    }

    private void attach(MenuView v) {
        view = v;
        v.setModel(TABS, rows);
        v.setTab(firstTab);
        if (firstTab == TAB_TASK) loadTasks();
        v.setTitle(game == null ? "No game running" : game.label);
        v.setGame(game != null);
        v.setStats("");
        // (the view draws its own entrance on springs from its first frame, and takes keys from it)
    }

    /**
     * Close the menu; toGame: and give the key focus back to the game (its task to the front where it is). The
     * focus goes back first, at once: the overlay stops taking keys and touches (FLAG_NOT_FOCUSABLE |
     * FLAG_NOT_TOUCHABLE) and the game's task comes to the front; only then does the menu spring out, and its
     * window goes when the spring settles. Input never waits on the animation.
     */
    void dismiss(boolean toGame) {
        if (!shown) return;
        shown = false;
        ui.removeCallbacks(tick);
        disarm.run();
        final MenuView v = view;
        final WindowManager wm = overlayWm;
        final MenuActivity a = activity;
        overlayWm = null;
        view = null;
        activity = null;
        if (v != null && wm != null) {
            try {
                WindowManager.LayoutParams lp = (WindowManager.LayoutParams) v.getLayoutParams();
                lp.flags |= WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE;
                wm.updateViewLayout(v, lp);
            } catch (RuntimeException e) { Log.w(TAG, "overlay", e); }
        }
        if (toGame && a != null && game != null) {
            final int id = game.taskId;
            try { app.getSystemService(ActivityManager.class).moveTaskToFront(id, 0); } catch (RuntimeException e) { Log.w(TAG, "back to game", e); }
        }
        closing = new Runnable() {
            private boolean done;
            @Override public void run() {
                if (done) return;
                done = true;
                if (v != null && wm != null) {
                    try { wm.removeView(v); } catch (RuntimeException e) { Log.w(TAG, "overlay", e); }
                }
                if (a != null) a.finishQuietly();
                if (closing == this) closing = null;
            }
        };
        if (v != null) v.animateOut(closing); else closing.run();
    }

    boolean shown() { return shown; }

    // ---- statistics, once a second while the menu is up ------------------------------------------------------------
    /** a STATS on its way (main thread): one at a time, so a daemon slow to answer (up to its 1.5 s timeout) never
     *  queues a second's request behind another, nor a row's change behind them */
    private boolean statsAsked;

    private void tick() {
        if (!shown) return;
        if (!statsAsked) {
            statsAsked = true;
            worker.post(() -> {
                String s;
                try { s = statsLine(controls.stats()); }
                finally { ui.post(() -> statsAsked = false); }
                ui.post(() -> { if (view != null) view.setStats(s); });
            });
        }
        recordRow();
        ui.postDelayed(tick, 1000);
    }

    /** the Screen recording row's text: Start, or the time so far and Stop */
    private void recordRow() {
        Row r = find(TAB_MODE, "record");
        long s = recorder.seconds();
        String t = s < 0 ? "Start" : String.format(java.util.Locale.ROOT, "%d:%02d · Stop", s / 60, s % 60);
        if (!t.equals(r.valueText)) { r.valueText = t; if (view != null) view.invalidate(); }
    }

    static String statsLine(Map<String, String> m) {
        StringBuilder b = new StringBuilder();
        String v;
        if ((v = m.get("cpu")) != null) b.append("CPU ").append(v).append('%');
        if ((v = m.get("cpu_c")) != null) b.append(' ').append(v).append("°C");
        if ((v = m.get("gpu")) != null) sep(b).append("GPU ").append(v).append('%');
        double used = num(m.get("mem_used_mb")), total = num(m.get("mem_total_mb")), mw = num(m.get("power_mw"));
        if (!Double.isNaN(used)) {
            sep(b).append("RAM ").append(String.format(java.util.Locale.ROOT, "%.1f", used / 1024.0));
            if (!Double.isNaN(total)) b.append('/').append(String.format(java.util.Locale.ROOT, "%.0f", total / 1024.0));
            b.append(" GB");
        }
        if ((v = m.get("fan_pct")) != null) sep(b).append("Fan ").append(v).append('%');
        if (!Double.isNaN(mw)) sep(b).append(String.format(java.util.Locale.ROOT, "%+.1f W", mw / 1000.0));
        if ((v = m.get("battery")) != null) sep(b).append("Battery ").append(v).append('%');
        return b.toString();
    }

    /** a number from the daemon, or NaN (missing or not a number: left out, never a crash) */
    private static double num(String s) {
        if (s == null) return Double.NaN;
        try { return Double.parseDouble(s); } catch (NumberFormatException e) { return Double.NaN; }
    }

    private static StringBuilder sep(StringBuilder b) { return b.length() > 0 ? b.append(" · ") : b; }

    // ---- the model -------------------------------------------------------------------------------------------------
    private static String[] labels(Options.Choice[] cs) {
        String[] s = new String[cs.length];
        for (int i = 0; i < cs.length; i++) s[i] = cs[i].label;
        return s;
    }

    /**
     * The rows, in the order of how often they are wanted (structure.md, "Thor menu"). Quick: the performance mode
     * first (it has the focus when the menu opens: one press changes it), then both brightnesses, the fan, the
     * volume (the Thor has volume keys, so its row is the least needed) and the screens; six fit without scrolling,
     * the recording is the seventh. Device: grouped under headings.
     */
    private void buildRows() {
        List<Row> m = rows[TAB_MODE];
        add(m, help(Row.choice("perf", "Performance", labels(Options.PERF), -1), "More speed uses more battery and fan"),
            r -> controls.setPerf(r.index, profiles.active()));
        // (the top screen's brightness is the one the stick lights follow: the screen the game is on)
        add(m, Row.slider("top", "Top screen brightness", -1, 0.05f), r -> {
            boolean ok = controls.setBrightness(controls.topDisplay(), r.value);
            if (ok) controls.ledsFollow(r.value);
            return ok;
        });
        add(m, Row.slider("bottom", "Bottom screen brightness", -1, 0.05f), r -> controls.setBrightness(controls.bottomDisplay(), r.value));
        add(m, help(Row.choice("fan", "Fan", labels(Options.FAN), -1), "Quiet runs warmer; Max is loud"), r -> controls.setFan(r.index, profiles.active(), snap.profiledFan));
        add(m, Row.slider("volume", "Volume", -1, 0.1f), r -> { controls.setVolume(r.value); return true; });
        add(m, help(Row.choice("screen", "Screens", Options.SCREEN_MODE, 0), "Hold the Thor button to turn the bottom screen off or on"),
            r -> applyScreen(r.index < 3 ? r.index : snap.dock));
        m.add(help(Row.action("record", "Screen recording", "Start"), "Video only, saved to Movies/ThorMenu"));
        add(m, help(Row.choice("hud", "In-game display", HudModel.LABELS, hud.mode()), "A small strip at the top right of the game"),
            r -> hud.setMode(r.index));

        List<Row> s = rows[TAB_SETTINGS];
        Row pad = help(Row.choice("pad", "Face buttons", layouts(), -1), "Where A and B, X and Y sit");
        pad.section = "Controller";
        add(s, pad, r -> controls.setPadLayout(r.index));
        add(s, help(Row.choice("triggers", "Triggers (L2/R2)", labels(Options.TRIGGERS), -1), "Analog for racing games, digital for old systems"),
            r -> controls.setTriggers(r.index));
        add(s, help(Row.choice("autolock", "Controller plays on", labels(Options.AUTO_LOCK), 0), "The screen the buttons act on"),
            r -> controls.setAutoLock(r.index));
        add(s, Row.choice("leds", "Stick lights", labels(Options.LEDS), -1), r -> controls.setLeds(r.index));
        add(s, Row.choice("ledlevel", "Stick light brightness", Controls.LED_LEVELS, -1), r -> controls.setLedLevel(r.index));
        add(s, Row.toggle("haptics", "Vibration", null), r -> controls.setHaptics(r.on));
        add(s, help(Row.toggle("padlock", "Lock controller", null), "Buttons and sticks do nothing. Touch this switch to unlock"),
            r -> controls.setPadLock(r.on));
        // (the rest of the pad's settings are made once: HypnOS settings' Controller page, structure.md R3)
        s.add(help(Row.action("hub:controller", "More controller settings", "Open"), "Back buttons, dead zones, mouse mode, remap a button"));

        Row rate = help(Row.choice("rate", "Refresh rate (top screen)", new String[0], -1), "Higher is smoother and uses more battery");
        rate.section = "Display";
        add(s, rate, r -> { profiles.ownRate(snap.rates[r.index]); return controls.setRate(snap.rates[r.index]); });
        add(s, help(Row.toggle("landscape", "Force landscape", null), "For apps that insist on portrait"), r -> controls.setLandscape(r.on));

        Row bypass = help(Row.toggle("bypass", "Charge bypass", null), "Plugged in, the charger runs the Thor and the battery rests");
        bypass.section = "Power";
        add(s, bypass, r -> controls.setBypass(snap.caps, r.on));
        Row deep = help(Row.toggle("deepsleep", "Deep sleep", deepSleep.enabled()), "Risky: messages and downloads wait until wake");
        deep.hint = "Risky";
        add(s, deep, r -> deepSleep.setEnabled(r.on));

        Row wifi = Row.toggle("wifi", "Wi-Fi", null);
        wifi.section = "Connections";
        add(s, wifi, r -> controls.setWifi(r.on));
        add(s, Row.toggle("bt", "Bluetooth", null), r -> controls.setBluetooth(r.on));
        add(s, Row.choice("usb", "USB", new String[] { "Charging only", "File transfer" }, -1), r -> controls.setUsb(r.index));

        Row clean = help(Row.action("clean", "Close background apps", ""), "Frees memory; the game keeps running");
        clean.section = "System";
        s.add(clean);
        s.add(help(Row.action("hub", "HypnOS settings", "Open"), "Library, emulators, controller, updates, the button guide"));
        s.add(help(Row.action("settings", "All settings", "Open"), "Language, accounts, storage, updates: Android's Settings"));
    }

    private static Row help(Row r, String help) {
        r.help = help;
        return r;
    }

    /** the Face buttons row's choices: the pad's layouts, without the lock (its own switch) */
    private static String[] layouts() {
        String[] s = new String[Options.PAD_LAYOUTS];
        for (int i = 0; i < s.length; i++) s[i] = Options.PAD_STYLE[i].label;
        return s;
    }

    private static void add(List<Row> l, Row r, Row.Apply a) {
        r.apply = a;
        l.add(r);
    }

    private Row find(int tab, String key) {
        for (Row r : rows[tab]) if (r.key.equals(key)) return r;
        return null;
    }

    /** the snapshot's values into the rows (UI thread) */
    private void bind(Controls.Snapshot s) {
        snap = s;
        Row r;
        r = find(TAB_MODE, "screen");
        r.choices = Options.screenChoices(Options.dockOffered(s.dock, s.external, s.screen));
        r.index = Options.screenIndex(s.screen, s.dock);
        r.text();
        r = find(TAB_MODE, "perf");
        // (a profiled game in front: the row edits that game's own profile; say so, not its package name)
        r.hint = s.profiled == null ? "" : "this game only";
        set(find(TAB_MODE, "top"), s.top);
        set(find(TAB_MODE, "bottom"), s.bottom);
        set(find(TAB_MODE, "volume"), s.volume);
        find(TAB_MODE, "volume").step = controls.volumeStep();
        choose(find(TAB_MODE, "perf"), s.perf, true);
        r = find(TAB_MODE, "fan"); choose(r, s.fan, true);
        if (s.fan < 0 && s.fanRaw != null) r.valueText = s.fanRaw;
        choose(find(TAB_SETTINGS, "pad"), s.padLayout, s.padLayout >= 0 || Options.hasCap(s.caps, "pad"));
        flag(find(TAB_SETTINGS, "padlock"), s.padLocked);
        choose(find(TAB_SETTINGS, "triggers"), s.triggers, s.triggers >= 0);
        choose(find(TAB_SETTINGS, "autolock"), s.autoLock, true);
        flag(find(TAB_SETTINGS, "bypass"), s.bypass);
        flag(find(TAB_SETTINGS, "haptics"), s.haptics);
        choose(find(TAB_SETTINGS, "leds"), s.leds, Options.hasCap(s.caps, "leds") || s.leds >= 0);
        choose(find(TAB_SETTINGS, "ledlevel"), s.ledLevel, Options.hasCap(s.caps, "leds") || s.ledLevel >= 0);
        flag(find(TAB_SETTINGS, "landscape"), s.landscape);
        r = find(TAB_SETTINGS, "rate");
        r.choices = Controls.rateLabels(s.rates).toArray(new String[0]);
        choose(r, s.rate, s.rates.length > 1);
        flag(find(TAB_SETTINGS, "wifi"), s.wifi);
        flag(find(TAB_SETTINGS, "bt"), s.bluetooth);
        choose(find(TAB_SETTINGS, "usb"), s.usb, s.usb >= 0);
        // (a dimmed row says why: short under its label, whole at the foot while focused: T11)
        for (int t = 0; t < rows.length; t++)
            if (t != TAB_TASK) for (Row x : rows[t]) {
                x.off = x.enabled ? "" : Options.offReason(x.key, s.caps);
                x.offShort = x.enabled ? "" : Options.offShort(x.key, s.caps);
            }
        final Row rate = find(TAB_SETTINGS, "rate");
        if (!rate.enabled && s.topOff) { rate.off = Options.OFF_TOP_OFF; rate.offShort = Options.SHORT_TOP_OFF; }
        if (view != null) { view.setStats(statsLine(s.stats)); view.invalidate(); }
    }

    private static void set(Row r, float v) { r.value = v; r.enabled = v >= 0; r.text(); }
    private static void choose(Row r, int i, boolean enabled) { r.index = i; r.enabled = enabled && r.choices.length > 0; r.text(); }
    private static void flag(Row r, Boolean b) { r.on = b != null && b; r.enabled = b != null; r.text(); }

    /** read every backend again (worker), then show it; the switcher's list too when on the Task tab */
    private void refresh(int tab) {
        worker.post(() -> {
            Controls.Snapshot s = controls.load();
            ui.post(() -> bind(s));
        });
        if (tab == TAB_TASK) loadTasks();
    }

    private void loadTasks() {
        final Tasks.Entry game = this.game;	// (the UI thread's, taken once: Close game may clear it meanwhile)
        worker.post(() -> {
            List<Tasks.Entry> es = tasks.recents(10);
            final Drawable[] icons = new Drawable[es.size() + 1];
            final List<Row> rs = new ArrayList<>();
            for (int i = 0; i < es.size(); i++) {
                Tasks.Entry e = es.get(i);
                String where = where(e.displayId);
                if (game != null && e.taskId == game.taskId) where = where.isEmpty() ? "Playing" : "Playing · " + where;
                boolean playing = game != null && e.taskId == game.taskId;
                // (X closes an app from its row, asked once; on the game's row X stays Close game, which asks too)
                Row r = help(Row.action("task", e.label, where), "Go to this app, on the screen it is on");
                r.closable = !playing;
                r.app = true;
                if (i == 0) r.section = "Running";
                r.tag = e;
                rs.add(r);
                icons[i] = icon(e.packageName);
            }
            Row clean = help(Row.action("clean", "Close all other apps", ""), game != null ? "Frees memory; the game keeps running" : "Frees memory");
            if (!rs.isEmpty()) clean.section = "Memory";
            rs.add(clean);
            ui.post(() -> {
                if (askingRow != null) disarm.run(); // (its row is replaced: the question goes with it)
                rows[TAB_TASK].clear();
                rows[TAB_TASK].addAll(rs);
                if (view != null) { view.setModel(TABS, rows); if (view.tab() == TAB_TASK) view.setIcons(icons); }
            });
        });
    }

    /** which screen a task is on, for the switcher: by the panel's physical address, not its logical id */
    private String where(int displayId) {
        if (displayId < 0) return "";
        Display t = controls.topDisplay(), b = controls.bottomDisplay();
        if (t != null && t.getDisplayId() == displayId) return "Top screen";
        if (b != null && b.getDisplayId() == displayId) return "Bottom screen";
        return "External display";
    }

    private Drawable icon(String pkg) {
        Drawable d = iconCache.get(pkg);
        if (d != null) return d;
        try { d = app.getPackageManager().getApplicationIcon(pkg); } catch (Exception e) { return null; }
        iconCache.put(pkg, d);
        return d;
    }

    // ---- MenuView's callbacks (UI thread) --------------------------------------------------------------------------
    @Override public void changed(Row r) {
        if (r.apply == null) return;
        // (a slider dragged sends many: only the last is applied; each row is its own token)
        worker.removeCallbacksAndMessages(r);
        // a switch or a choice waits on its backend (a profile applied, hwd, a radio): the row shows the loading
        // indicator if that lasts (MenuView: after 150 ms), until it is done
        final boolean wait = r.kind != Row.SLIDER;
        if (wait) r.busyAt = SystemClock.uptimeMillis();
        worker.postAtTime(() -> {
            boolean ok;
            try { ok = r.apply.apply(r); } catch (RuntimeException e) { Log.w(TAG, r.key, e); ok = false; }
            if (!ok) {
                Log.i(TAG, "didn't take: " + r.key);
                Controls.Snapshot s = controls.load();
                ui.post(() -> bind(s));
            }
            if (wait) ui.post(() -> idle(r));
        }, r, SystemClock.uptimeMillis());
        if (r.key.equals("screen")) dismiss(false); // (a display may go away under the menu)
    }

    /**
     * X on an app's row (the Apps tab): asked once as Close game is (the row says "Press X again" in the error color
     * for 3 s), then that app's task is closed, as the bottom screen's Running tab does, and the list read again. The
     * game's own row is left to Close game, so X never ends a game without Close game's own question.
     */
    @Override public boolean closeRow(Row r) {
        if (!r.key.equals("task") || !(r.tag instanceof Tasks.Entry)) return false;
        final Tasks.Entry e = (Tasks.Entry) r.tag;
        if (game != null && e.taskId == game.taskId) return false;
        if (r.busy()) return true;
        if (!confirm.press(e.taskId, SystemClock.uptimeMillis())) {
            if (view != null) view.setConfirm(false);
            unask();
            askingRow = r;
            r.asking = MenuView.ASK_ROW;
            r.askingHelp = "Press X once more to close " + e.label + " (unsaved progress is lost)";
            ui.removeCallbacks(disarm);
            ui.postDelayed(disarm, Confirm.WINDOW_MS);
            if (view != null) view.invalidate();
            return true;
        }
        disarm.run();
        r.valueText = "Closing…";
        r.busyAt = SystemClock.uptimeMillis();
        if (view != null) view.invalidate();
        worker.post(() -> {
            boolean ok = tasks.close(e);
            ui.post(() -> {
                if (!ok) r.valueText = "Didn't close";
                idle(r);
                if (view != null && view.tab() == TAB_TASK) loadTasks();
            });
        });
        return true;
    }

    /** r's wait is over (UI thread): its loading indicator fades out */
    private void idle(Row r) {
        r.idleAt = SystemClock.uptimeMillis();
        if (view != null) view.invalidate();
    }

    @Override public void action(Row r) {
        if (r.key.equals("task") && r.tag instanceof Tasks.Entry) {
            Tasks.Entry e = (Tasks.Entry) r.tag;
            dismiss(false);
            worker.post(() -> tasks.switchTo(e));
        } else if (r.key.equals("record")) {
            if (recorder.recording()) {
                worker.post(() -> { recorder.stop(); ui.post(this::recordRow); });
            } else {
                // the game's screen, without the menu over it: the menu goes first
                final int target = game != null && game.displayId >= 0 ? game.displayId : android.view.Display.DEFAULT_DISPLAY;
                dismiss(true);
                worker.post(() -> {
                    Display d = app.getSystemService(DisplayManager.class).getDisplay(target);
                    if (!recorder.start(d)) Log.w(TAG, "recording did not start");
                });
            }
        } else if (r.key.startsWith("hub")) {
            // HypnOS settings (HubActivity) on the menu's own screen: its list of pages, or the page the row names
            final int target = controls.menuDisplay().getDisplayId();
            final String page = r.key.length() > 4 ? r.key.substring(4) : null;
            dismiss(false);
            worker.post(() -> {
                ActivityOptions o = ActivityOptions.makeBasic();
                o.setLaunchDisplayId(target);
                try {
                    app.startActivity(HubActivity.intent(app, page), o.toBundle());
                } catch (RuntimeException e) { Log.w(TAG, "HypnOS settings", e); }
            });
        } else if (r.key.equals("settings")) {
            // Android's Settings on the menu's own screen (the touch screen, as a rule): the game stays where it is
            final int target = controls.menuDisplay().getDisplayId();
            dismiss(false);
            worker.post(() -> {
                ActivityOptions o = ActivityOptions.makeBasic();
                o.setLaunchDisplayId(target);
                try {
                    app.startActivity(new Intent(android.provider.Settings.ACTION_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), o.toBundle());
                } catch (RuntimeException e) { Log.w(TAG, "settings", e); }
            });
        } else if (r.key.equals("clean")) {
            r.valueText = "Closing…";
            r.busyAt = SystemClock.uptimeMillis();
            if (view != null) view.invalidate();
            final Tasks.Entry keep = game;
            worker.post(() -> {
                long mb = tasks.cleanMemory(keep);
                ui.post(() -> {
                    r.valueText = mb > 0 ? mb + " MB freed" : "Done";
                    idle(r);
                    if (view != null && view.tab() == TAB_TASK) loadTasks();
                });
            });
        }
    }

    @Override public void footer(int i) {
        switch (i) {
            case 0: dismiss(true); break;                                   // Return to game
            case 1: dismiss(false); worker.post(this::home); break;        // Home (Cocoon)
            case 2: screenshot(); break;
            case 3: closeGame(); break;
            default: break;
        }
    }

    @Override public void tab(int t) {
        if (t == TAB_TASK) loadTasks();
        else refresh(t);
    }

    @Override public void close() { dismiss(true); }

    /** Screenshot: the menu goes, then the screenshot key (KEYCODE_SYSRQ, which PhoneWindowManager takes as one) */
    private void screenshot() {
        dismiss(true);
        worker.postDelayed(() -> {
            try { new Instrumentation().sendKeyDownUpSync(KeyEvent.KEYCODE_SYSRQ); } catch (RuntimeException e) { Log.w(TAG, "screenshot", e); }
        }, 400);
    }

    /**
     * Close game: asks once (a second press within 3 s), then the game's task is removed and Home shown. The
     * question is on the button itself ("Press again": MenuView.setConfirm), where the thumb and the eye already
     * are, and goes away by itself after the 3 s. With no game behind the menu the button is off.
     */
    private void closeGame() {
        if (game == null) return;
        if (!confirm.press(GAME, SystemClock.uptimeMillis())) {
            unask();
            if (view != null) view.setConfirm(true);
            ui.removeCallbacks(disarm);
            ui.postDelayed(disarm, Confirm.WINDOW_MS);
            return;
        }
        final Tasks.Entry g = game;
        game = null;
        dismiss(false);
        worker.post(() -> { tasks.close(g); home(); });
    }

    /** (worker) Home where the player is: the TV's while docked (the top panel is dark then), else the top screen's */
    private void home() {
        if (dock.active()) dock.home(); else tasks.home();
    }

    /** the question is withdrawn (3 s passed, or the menu closed): Close game's and a row's */
    private final Runnable disarm = new Runnable() {
        @Override public void run() {
            ui.removeCallbacks(this);
            confirm.clear();
            if (view != null) view.setConfirm(false);
            unask();
        }
    };

    /** the row that asked (if one did) shows its value again */
    private void unask() {
        if (askingRow == null) return;
        askingRow.asking = "";
        askingRow.askingHelp = "";
        askingRow = null;
        if (view != null) view.invalidate();
    }

    /** for MenuActivity: the key events its window gets that are the Thor key itself (when no key handler ran) */
    boolean thorKey(KeyEvent e) {
        if (!KeyHandler.isThorKey(e)) return false;
        if (e.getAction() == KeyEvent.ACTION_UP && e.isCanceled()) key.forget(); // (the focus gone mid-press: no tap)
        else if (e.getRepeatCount() == 0) key.edge(e.getAction() == KeyEvent.ACTION_DOWN, ThorKey.HWD);
        return true;
    }

    View view() { return view; }
}
