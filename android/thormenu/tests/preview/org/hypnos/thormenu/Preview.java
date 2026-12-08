package org.hypnos.thormenu;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.drawable.Drawable;
import android.os.SystemClock;
import android.view.KeyEvent;

import java.awt.Color;
import java.awt.Font;
import java.awt.Graphics2D;
import java.awt.image.BufferedImage;
import java.io.File;
import java.lang.management.ManagementFactory;
import java.util.ArrayList;
import java.util.List;

/**
 * MenuView on the host, through the Java2D stand-ins in tests/preview/shim (never packaged):
 *   - "alloc": the allocation check. onDraw is run many times while every spring is moving (open, a tab change, a
 *     focus move) on a canvas that only counts calls; the bytes this thread allocates must be 0. Run it with -Xint
 *     (no JIT, so no escape analysis hides an allocation).
 *   - "render <dir>": preview PNGs at the bottom panel's 1240x1080, density 2 (320 dpi: odin2thor configs/display),
 *     with Theme17's host fallback colors (the HypnOS violet, as the launcher) and sample values. Fonts: the
 *     font.regular and font.medium properties (Roboto files). These are previews, not device screenshots.
 * The rows are built as Menu.buildRows/bind and loadTasks build them.
 */
public final class Preview {
    static final int W = 1240, H = 1080;

    /** a stand-in app icon (the device's comes from PackageManager): a circle with the label's initial */
    static final class Icon extends Drawable {
        final int color; final String letter;
        Icon(int color, String letter) { this.color = color; this.letter = letter; }
        @Override public void draw(Canvas c) {
            Graphics2D g = c.g;
            if (g == null) return;
            int s = r - l;
            g.setColor(new Color((color & 0xFFFFFF) | (alpha << 24), true));
            g.fillOval(l, t, s, s);
            g.setColor(new Color(0x1F1B13 | (alpha << 24), true));
            g.setFont(new Font(Font.SANS_SERIF, Font.BOLD, s / 2));
            int tw = g.getFontMetrics().stringWidth(letter);
            g.drawString(letter, l + (s - tw) / 2, t + s * 2 / 3);
        }
    }

    static String[] labels(Options.Choice[] cs) {
        String[] s = new String[cs.length];
        for (int i = 0; i < cs.length; i++) s[i] = cs[i].label;
        return s;
    }

    static final String[] TABS = { "Quick", "Apps", "Device" };
    static final String STATS = "CPU 23% 48°C · GPU 61% · RAM 5.2/16 GB · Fan 40% · -6.8 W · Battery 82%"; // (Menu.statsLine's form)
    static final String[][] TASKS = {
        { "Dolphin", "Playing · Top screen" }, { "RetroArch", "Top screen" }, { "Cocoon", "Bottom screen" },
        { "Chrome", "" }, { "Files", "" } };
    static final int[] TASK_COLORS = { 0xFFD2BCFD, 0xFFF0B7C5, 0xFFCDC2DB, 0xFFFFB4AB, 0xFFCBC4CF };

    @SuppressWarnings("unchecked")
    static List<Row>[] model() {
        List<Row>[] rows = new List[] { new ArrayList<Row>(), new ArrayList<Row>(), new ArrayList<Row>() };
        // (the rows, their order, groups and help as Menu.buildRows makes them)
        Row perf = help(Row.choice("perf", "Performance", labels(Options.PERF), 2), "More speed uses more battery and fan");
        perf.hint = noGame ? "" : "this game only";
        rows[0].add(perf);
        rows[0].add(Row.slider("top", "Top screen brightness", 0.65f, 0.05f));
        rows[0].add(Row.slider("bottom", "Bottom screen brightness", 0.40f, 0.05f));
        rows[0].add(help(Row.choice("fan", "Fan", labels(Options.FAN), 1), "Quiet runs warmer; Max is loud"));
        rows[0].add(Row.slider("volume", "Volume", 0.5f, 1f / 15));
        rows[0].add(help(Row.choice("screen", "Screens", Options.screenChoices(false), 0), "Hold the Thor button to turn the bottom screen off or on"));
        rows[0].add(help(Row.action("record", "Screen recording", "Start"), "Video only, saved to Movies/ThorMenu"));
        for (String[] t : TASKS) {
            Row r = help(Row.action("task", t[0], t[1]), "Go to this app, on the screen it is on");
            r.closable = !t[1].startsWith("Playing"); // (as Menu.loadTasks: the game's row is Close game's)
            rows[1].add(r);
        }
        rows[1].get(0).section = "Running";
        Row all = help(Row.action("clean", "Close all other apps", ""), "Frees memory; the game keeps running");
        all.section = "Memory";
        rows[1].add(all);
        List<Row> s = rows[2];
        s.add(section("Controller", help(Row.choice("pad", "Face buttons", new String[] { Options.PAD_STYLE[0].label, Options.PAD_STYLE[1].label }, 0), "Where A and B, X and Y sit")));
        s.add(help(Row.choice("triggers", "Triggers (L2/R2)", labels(Options.TRIGGERS), 0), "Analog for racing games, digital for old systems"));
        s.add(help(Row.choice("autolock", "Controller plays on", labels(Options.AUTO_LOCK), 1), "The screen the buttons act on"));
        s.add(Row.choice("leds", "Stick lights", labels(Options.LEDS), 1));
        s.add(Row.choice("ledlevel", "Stick light brightness", new String[] { "Low", "Medium", "High" }, 1));
        s.add(Row.toggle("haptics", "Vibration", true));
        s.add(help(Row.toggle("padlock", "Lock controller", false), "Buttons and sticks do nothing. Touch this switch to unlock"));
        s.add(help(Row.action("hub:controller", "More controller settings", "Open"), "Back buttons, dead zones, mouse mode, remap a button"));
        s.add(section("Display", help(Row.choice("rate", "Refresh rate (top screen)", new String[] { "60 Hz", "90 Hz", "120 Hz" }, 2), "Higher is smoother and uses more battery")));
        s.add(help(Row.toggle("landscape", "Force landscape", false), "For apps that insist on portrait"));
        s.add(section("Power", help(Row.toggle("bypass", "Charge bypass", false), "Plugged in, the charger runs the Thor and the battery rests")));
        Row deep = help(Row.toggle("deepsleep", "Deep sleep", false), "Risky: messages and downloads wait until wake");
        deep.hint = "Risky";
        s.add(deep);
        s.add(section("Connections", Row.toggle("wifi", "Wi-Fi", true)));
        s.add(Row.toggle("bt", "Bluetooth", true));
        s.add(Row.choice("usb", "USB", new String[] { "Charging only", "File transfer" }, 0));
        s.add(section("System", help(Row.action("clean", "Close background apps", ""), "Frees memory; the game keeps running")));
        s.add(help(Row.action("hub", "HypnOS settings", "Open"), "Library, emulators, controller, updates, the button guide"));
        s.add(help(Row.action("settings", "All settings", "Open"), "Language, accounts, storage, updates: Android's Settings"));
        if (dimmed) {
            // (as Menu.bind with hypnos-hwd answering but no stick lights, and "Only bottom screen": the top panel off)
            for (List<Row> page : rows) for (Row r : page) {
                if (r.key.equals("leds") || r.key.equals("ledlevel") || r.key.equals("bypass") || r.key.equals("top")
                        || r.key.equals("rate")) {
                    r.enabled = false;
                    r.off = Options.offReason(r.key, "fan perf pad");
                    r.offShort = Options.offShort(r.key, "fan perf pad");
                }
                if (r.key.equals("rate")) { r.off = Options.OFF_TOP_OFF; r.offShort = Options.SHORT_TOP_OFF; }
                if (r.key.equals("top")) { r.value = -1; r.text(); } // (as Menu.set: an unknown brightness)
            }
        }
        return rows;
    }

    /** the next views have rows dimmed, each with its reason (the line under its label) */
    static boolean dimmed;

    static Row help(Row r, String help) { r.help = help; return r; }
    static Row section(String name, Row r) { r.section = name; return r; }

    /** MenuView's host, as Menu: a changed switch or choice waits on its backend (busy) for WAIT_MS */
    static final class Host implements MenuView.Callbacks {
        static final long WAIT_MS = 600;
        MenuView v;
        Row waiting, closedRow;
        int footers;
        boolean closed;
        long closedAt = -1;
        public void changed(Row r) { if (r.kind != Row.SLIDER) { r.busyAt = SystemClock.now; r.idleAt = -1; waiting = r; } }
        public void action(Row r) {}
        public void footer(int i) { footers++; if (i == MenuView.CLOSE_GAME) v.setConfirm(true); } // (Close game asks, as Menu.closeGame)
        // (as Menu: an app's row closes that app, asked once; the game's own row is Close game's)
        final Confirm confirm = new Confirm();
        public boolean closeRow(Row r) {
            if (!r.key.equals("task") || !r.closable) return false;
            if (!confirm.press(r, SystemClock.now)) { r.asking = MenuView.ASK_ROW; r.askingHelp = "Press X once more to close " + r.label + " (unsaved progress is lost)"; return true; }
            r.asking = "";
            closedRow = r;
            return true;
        }
        public void tab(int i) {}
        public void close() { v.animateOut(() -> { closed = true; closedAt = SystemClock.now; }); }
        /** (each frame) the backend answers */
        void tick() {
            if (waiting != null && SystemClock.now - waiting.busyAt >= WAIT_MS) { waiting.idleAt = SystemClock.now; waiting = null; }
        }
    }

    static MenuView view(List<Row>[] rows, int tab, Drawable[] icons) { return view(rows, tab, icons, new Host()); }

    static MenuView view(List<Row>[] rows, int tab, Drawable[] icons, Host host) {
        MenuView v = new MenuView(new Context(2f), host, Theme17.fallback());
        host.v = v;
        v.hostLayout(W, H);
        v.setModel(TABS, rows);
        v.setTab(tab);
        v.setIcons(icons);
        v.setStats(STATS);
        v.setTitle(noGame ? "No game running" : "Dolphin");
        v.setGame(!noGame);
        return v;
    }

    /** the next views are a menu opened with no game behind it (from Home) */
    static boolean noGame;

    static void key(MenuView v, int code, int times) {
        for (int i = 0; i < times; i++) {
            v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, code));
            v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_UP, code));
        }
    }

    public static void main(String[] a) throws Exception {
        if (a.length > 0 && a[0].equals("render")) { render(a[1]); motion(a[1]); }
        else if (a.length > 0 && a[0].equals("film")) film(a[1]);
        else if (a.length > 0 && a[0].equals("motion")) motionChecks();
        else if (a.length > 0 && a[0].equals("control")) alloc(true);
        else alloc(false);
    }

    static void render(String out) throws Exception {
        Drawable[] icons = new Drawable[TASKS.length + 1];
        for (int i = 0; i < TASKS.length; i++) icons[i] = new Icon(TASK_COLORS[i], TASKS[i][0].substring(0, 1));
        // each shot: the menu opened, keys pressed, then drawn once every spring has settled (1 s later)
        shot(out, "mode", 0, null, KeyEvent.KEYCODE_DPAD_DOWN, 1, 1000);
        shot(out, "task", 1, icons, 0, 0, 1000);
        shot(out, "settings", 2, null, KeyEvent.KEYCODE_DPAD_DOWN, 6, 1000);
        shot(out, "settings-end", 2, null, KeyEvent.KEYCODE_DPAD_DOWN, 17, 1000);
        shot(out, "footer", 0, null, KeyEvent.KEYCODE_DPAD_UP, 1, 1000);      // (up from the first row: the bar)
        shot(out, "close-asks", 0, null, KeyEvent.KEYCODE_BUTTON_X, 1, 1000); // (X: Close game asks on its button)
        noGame = true;
        shot(out, "no-game", 0, null, 0, 0, 1000);                           // (opened from Home: nothing to resume)
        shot(out, "no-game-close", 0, null, KeyEvent.KEYCODE_DPAD_UP, 1, 1000); // (then the bar: Close game is off; why)
        noGame = false;
        // dimmed rows, each saying why under its label (and in a sentence at the foot, the focused one)
        dimmed = true;
        shot(out, "dimmed-device", 2, null, KeyEvent.KEYCODE_DPAD_DOWN, 3, 1000);
        shot(out, "dimmed-display", 2, null, KeyEvent.KEYCODE_DPAD_DOWN, 8, 1000);
        shot(out, "dimmed-quick", 0, null, 0, 0, 1000);
        dimmed = false;
        // X on an app's row of the Apps tab: the row asks ("Press X again"), X shown beside A at the foot
        shot(out, "app-focused", 1, icons, KeyEvent.KEYCODE_DPAD_DOWN, 1, 1000);
        shot(out, "app-close-asks", 1, icons, KeyEvent.KEYCODE_DPAD_DOWN, 1, 1000, KeyEvent.KEYCODE_BUTTON_X);
        // and one mid-move: the highlight 60 ms into a focus move (spatial fast), shape morphing and color fading
        shot(out, "focus-move", 0, null, KeyEvent.KEYCODE_DPAD_DOWN, 2, 60);
    }

    static void shot(String dir, String name, int tab, Drawable[] icons, int code, int presses, long after, int... then) throws Exception {
        SystemClock.now = 1_000_000;
        List<Row>[] rows = model();
        MenuView v = view(rows, tab, icons);
        BufferedImage img = new BufferedImage(W, H, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        // (a settled first frame, so the highlight has a place to move from)
        SystemClock.now += 1000;
        v.hostDraw(new Canvas(img.createGraphics()));
        for (int i = 0; i < presses; i++) {
            key(v, code, 1);
            if (i < presses - 1) { SystemClock.now += 1000; v.hostDraw(new Canvas(img.createGraphics())); }
        }
        for (int k : then) { SystemClock.now += 1000; v.hostDraw(new Canvas(img.createGraphics())); key(v, k, 1); }
        SystemClock.now += after;
        g.setColor(new Color(0xFF203040, true)); // (where the game would show through the 96% backdrop)
        g.fillRect(0, 0, W, H);
        v.hostDraw(new Canvas(g));
        g.dispose();
        File f = new File(dir, "thormenu17-" + name + ".png");
        javax.imageio.ImageIO.write(img, "png", f);
        System.out.println(f);
    }


    // ---- the allocation check ----------------------------------------------------------------------------------------
    /** the frames' allocation, counted around each onDraw */
    static final class Meter {
        final com.sun.management.ThreadMXBean mx = (com.sun.management.ThreadMXBean) ManagementFactory.getThreadMXBean();
        final long id = Thread.currentThread().getId();
        long probe, total;
        int frames, animated, worst;
        Meter() {
            long b0 = mx.getThreadAllocatedBytes(id);
            long b1 = mx.getThreadAllocatedBytes(id);
            probe = b1 - b0;
        }
    }

    /**
     * Every kind of motion the menu has, frame by frame (8 ms apart, 120 Hz): the entrance (scrim, panel, the staggered
     * rows and buttons), focus moves, a press's squeeze, a tab change's page, a choice's value and the loading
     * indicator of its wait, a switch's thumb morphing, a slider's handle, the statistics' and an empty page's loading
     * indicators, the rows coming in when the page loads, and the exit. With a meter, each onDraw's allocation is
     * counted (the keys and model changes between frames are not: they happen outside frames on the device too).
     */
    static void scenario(MenuView v, Host host, List<Row>[] rows, Canvas canvas, Meter m) {
        int[][] steps = { // { key (0: none), frames }; negative keys: model events below
            { 0, 60 },                                                      // the entrance
            { KeyEvent.KEYCODE_DPAD_DOWN, 30 }, { KeyEvent.KEYCODE_DPAD_DOWN, 30 }, // focus moves (Quick tab)
            { KeyEvent.KEYCODE_DPAD_RIGHT, 40 },                            // a slider's handle springs on
            { KeyEvent.KEYCODE_BUTTON_A, 30 },                              // a press (squeeze)
            { KeyEvent.KEYCODE_BUTTON_R1, 30 },                             // the Apps tab
            { KeyEvent.KEYCODE_BUTTON_R1, 40 },                             // the Device tab: its page staggers in
            { KeyEvent.KEYCODE_DPAD_RIGHT, 90 },                            // a choice, and its wait (loading)
            { KeyEvent.KEYCODE_DPAD_DOWN, 10 }, { KeyEvent.KEYCODE_DPAD_DOWN, 10 }, { KeyEvent.KEYCODE_DPAD_DOWN, 10 },
            { KeyEvent.KEYCODE_DPAD_DOWN, 10 }, { KeyEvent.KEYCODE_DPAD_DOWN, 30 },
            { KeyEvent.KEYCODE_BUTTON_A, 100 },                             // the switch turns on: thumb morphs; wait
            { KeyEvent.KEYCODE_BUTTON_X, 30 },                              // Close game asks (its button squeezed, in error)
            { KeyEvent.KEYCODE_DPAD_UP, 20 }, { KeyEvent.KEYCODE_DPAD_UP, 20 }, { KeyEvent.KEYCODE_DPAD_UP, 20 },
            { KeyEvent.KEYCODE_DPAD_UP, 20 }, { KeyEvent.KEYCODE_DPAD_UP, 20 }, { KeyEvent.KEYCODE_DPAD_UP, 30 }, // round to the bar
            { -5, 30 },                                                     // Apps: X on an app asks (its row, X at the foot)
            { -6, 30 },                                                     // Device: dimmed rows, their reasons under them
            { -1, 40 },                                                     // statistics awaited: loading indicator
            { -2, 30 },                                                     // statistics arrive: the chip fades in
            { -3, 40 },                                                     // the Task tab, empty: loading indicator
            { -4, 40 },                                                     // its rows arrive: staggered in
            { KeyEvent.KEYCODE_BUTTON_B, 60 },                              // the exit
        };
        for (int[] st : steps) {
            switch (st[0]) {
                case 0: break;
                case -1: v.setStats(""); break;
                case -2: v.setStats(STATS); break;
                case -3: rows[1].clear(); v.setModel(TABS, rows); key(v, KeyEvent.KEYCODE_BUTTON_L1, 1); break;
                case -4: rows[1].addAll(model()[1]); v.setModel(TABS, rows); break;
                case -5: key(v, KeyEvent.KEYCODE_BUTTON_L1, 1); key(v, KeyEvent.KEYCODE_DPAD_DOWN, 1); key(v, KeyEvent.KEYCODE_BUTTON_X, 1); break;
                case -6:
                    for (Row r : rows[2]) if (r.key.equals("leds") || r.key.equals("rate")) { r.enabled = false; r.off = Options.offReason(r.key, ""); r.offShort = Options.offShort(r.key, ""); }
                    key(v, KeyEvent.KEYCODE_BUTTON_R1, 1); key(v, KeyEvent.KEYCODE_DPAD_DOWN, 3);
                    break;
                default: key(v, st[0], 1);
            }
            for (int f = 0; f < st[1]; f++) {
                SystemClock.now += 8;
                host.tick();
                int before = v.animationFrames;
                if (m == null) { v.hostDraw(canvas); continue; }
                long s = m.mx.getThreadAllocatedBytes(m.id);
                v.hostDraw(canvas);
                long e = m.mx.getThreadAllocatedBytes(m.id);
                long d = Math.max(0, e - s - m.probe);
                m.total += d;
                m.worst = (int) Math.max(m.worst, d);
                m.frames++;
                if (v.animationFrames > before) m.animated++;
            }
        }
    }

    /**
     * onDraw allocates nothing, even while every spring is moving and every shape morphing. control: the same with
     * Java2D's text measuring on (it allocates), to show the check does see allocations.
     */
    static void alloc(boolean control) {
        Paint.realMetrics = control;
        Drawable icon = new Drawable() { @Override public void draw(Canvas c) { } };
        Drawable[] icons = { icon, icon, icon, icon, icon, icon };
        Canvas counting = new Canvas(null);
        // warm up: the whole scenario once on another view (class loading, the paths' arrays reaching their size)
        SystemClock.now = 1_000_000;
        List<Row>[] warm = model();
        Host wh = new Host();
        scenario(view(warm, 0, icons, wh), wh, warm, counting, null);

        SystemClock.now = 2_000_000;
        List<Row>[] rows = model();
        Host host = new Host();
        MenuView v = view(rows, 0, icons, host);
        Meter m = new Meter();
        scenario(v, host, rows, counting, m);
        // closed, and settled: no more frames are asked for
        int before = v.animationFrames;
        SystemClock.now += 2000;
        v.hostDraw(counting);
        boolean stops = v.animationFrames == before;
        System.out.println("onDraw: " + m.frames + " frames (" + m.animated + " mid-animation: entrance, focus, press, "
            + "tabs, choice, switch morph, slider, loading indicators, exit), " + counting.calls + " draw calls, "
            + m.total + " bytes allocated (worst frame " + m.worst + "), closed: " + host.closed
            + ", stops asking for frames once settled: " + stops);
        if (control) {
            if (m.total == 0) { System.out.println("FAIL: the control saw no allocation: the check is blind"); System.exit(1); }
            System.out.println("(control: allocations are seen when there are some)");
            return;
        }
        if (m.total != 0 || m.animated < m.frames / 2 || !stops || !host.closed) { System.out.println("FAIL: allocation check"); System.exit(1); }
    }

    // ---- the motion checks -------------------------------------------------------------------------------------------
    static int checks, failed;

    static void check(boolean ok, String what) {
        checks++;
        if (!ok) { failed++; System.out.println("FAIL: " + what); }
    }

    /** the menu drawn at now on a canvas that only counts; returns whether it asked for another frame */
    static boolean frame(MenuView v) {
        int before = v.animationFrames;
        v.hostDraw(new Canvas(null));
        return v.animationFrames > before;
    }

    /** how long (ms) the view keeps asking for frames from now on, 8 ms a frame (to 5 s; -1: longer) */
    static long runs(MenuView v, Host host) {
        long t0 = SystemClock.now;
        while (SystemClock.now - t0 < 5000) {
            SystemClock.now += 8;
            host.tick();
            if (!frame(v)) return SystemClock.now - t0;
        }
        return -1;
    }

    /** The motion's rules, measured on the real onDraw (the springs' and shapes' own rules are in HostTests). */
    static void motionChecks() {
        Paint.realMetrics = false;
        // the entrance: it settles (every staggered item at rest) within a second; keys act from the first frame
        SystemClock.now = 1_000_000;
        Host host = new Host();
        MenuView v = view(model(), 0, null, host);
        check(frame(v), "entrance: the first frame asks for more");
        key(v, KeyEvent.KEYCODE_DPAD_DOWN, 1);
        long in = runs(v, host);
        check(in > 300 && in < 1000, "entrance settles in 0.3 to 1 s (" + in + " ms)");

        // the exit: effects-led, the window let go at about 200 to 250 ms, and no frame asked for after
        long at = SystemClock.now;
        host.close();
        long out = runs(v, host);
        check(host.closed, "exit: the host is told when the exit has played");
        check(host.closedAt - at >= 180 && host.closedAt - at <= 260, "exit: done in 180 to 260 ms (" + (host.closedAt - at) + ")");
        check(out >= 0 && out <= 300, "exit: frames stop once done (" + out + " ms)");
        check(!v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_DPAD_DOWN)), "exit: keys are no longer the menu's");

        // a switch turning on: its thumb morphs (frames for the morph spring), then rests
        host = new Host();
        v = view(model(), 2, null, host);
        frame(v);
        SystemClock.now += 2000;
        frame(v);
        key(v, KeyEvent.KEYCODE_DPAD_DOWN, 5);
        SystemClock.now += 2000;
        frame(v);
        key(v, KeyEvent.KEYCODE_BUTTON_A, 1);
        long morph = runs(v, host);
        check(morph >= Theme17.MORPH.settleMs - 16 && morph < 2000, "switch: frames while its thumb morphs (" + morph + " ms)");

        // a wait: the indicator turns for as long as it lasts, then fades, and frames stop
        SystemClock.now += 2000;
        frame(v);
        key(v, KeyEvent.KEYCODE_DPAD_UP, 5);
        key(v, KeyEvent.KEYCODE_DPAD_RIGHT, 1); // (a choice; the host waits WAIT_MS)
        long wait = runs(v, host);
        check(wait >= Host.WAIT_MS && wait < Host.WAIT_MS + 600, "wait: frames while waiting, then the fade (" + wait + " ms)");

        // animations off (animator duration scale 0): nothing moves, the first frame is at rest, closing is at once
        ValueAnimator.scale = 0;
        host = new Host();
        v = view(model(), 0, null, host);
        check(!frame(v), "scale 0: the first frame is the end, no more frames");
        key(v, KeyEvent.KEYCODE_DPAD_DOWN, 1);
        check(!frame(v), "scale 0: a focus move is at once");
        v.setStats("");
        SystemClock.now += 1000;
        check(!frame(v), "scale 0: a loading indicator stands still");
        host.close();
        frame(v);
        check(host.closed, "scale 0: closed on the next frame");
        ValueAnimator.scale = 1;

        // a slower animator (scale 2): the exit takes twice as long
        ValueAnimator.scale = 2;
        host = new Host();
        v = view(model(), 0, null, host);
        frame(v);
        SystemClock.now += 3000;
        frame(v);
        at = SystemClock.now;
        host.close();
        runs(v, host);
        check(host.closedAt - at >= 360 && host.closedAt - at <= 520, "scale 2: the exit doubles (" + (host.closedAt - at) + " ms)");
        ValueAnimator.scale = 1;

        // X on the Apps tab: on an app's row it closes that app; on the game's row, and elsewhere, it is Close game
        host = new Host();
        List<Row>[] apps = model();
        v = view(apps, 1, null, host);
        frame(v);
        key(v, KeyEvent.KEYCODE_DPAD_DOWN, 1);
        key(v, KeyEvent.KEYCODE_BUTTON_X, 1);
        Row asked = null;
        for (Row r : apps[1]) if (!r.asking.isEmpty()) asked = r;
        check(host.closedRow == null && asked != null && asked.label.equals("RetroArch") && host.footers == 0,
                "X on an app's row asks first (the row says so), it closes nothing yet");
        check(asked != null && asked.footLine().startsWith("Press X once more"), "the asking row's foot line is its question");
        frame(v);
        SystemClock.now += 500;
        key(v, KeyEvent.KEYCODE_BUTTON_X, 1);
        check(host.closedRow != null && host.closedRow.label.equals("RetroArch") && host.footers == 0,
                "X again on an app's row closes that app, not the game");
        // after the 3 s window the question is new again
        host.closedRow = null;
        key(v, KeyEvent.KEYCODE_DPAD_DOWN, 1);
        key(v, KeyEvent.KEYCODE_BUTTON_X, 1);
        SystemClock.now += Confirm.WINDOW_MS + 1;
        key(v, KeyEvent.KEYCODE_BUTTON_X, 1);
        check(host.closedRow == null, "an X after the window asks again, it closes nothing");
        key(v, KeyEvent.KEYCODE_BUTTON_X, 1);
        check(host.closedRow != null && host.closedRow.label.equals("Cocoon"), "and the X after that closes");
        key(v, KeyEvent.KEYCODE_DPAD_UP, 1);
        key(v, KeyEvent.KEYCODE_DPAD_UP, 1);
        host.closedRow = null;
        key(v, KeyEvent.KEYCODE_BUTTON_X, 1);
        check(host.closedRow == null && host.footers == 1, "X on the game's row is Close game (it asks)");
        // a held X repeats: the repeats never answer Close game's question (nor a held A flip a switch to and fro)
        for (int i = 1; i <= 10; i++) v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_BUTTON_X, i));
        v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_BUTTON_X));
        check(host.footers == 1, "a held X's repeats do nothing (" + host.footers + " presses)");
        for (int i = 1; i <= 3; i++) v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_DPAD_DOWN, i));
        key(v, KeyEvent.KEYCODE_BUTTON_X, 2); // (asked once, then closed)
        check(host.closedRow != null && host.closedRow.label.equals("Chrome"), "a held d-pad's repeats still move (" + (host.closedRow == null ? null : host.closedRow.label) + ")");

        System.out.println("motion: " + checks + " checks, " + failed + " failed");
        if (failed > 0) System.exit(1);
    }

    // ---- motion renders ----------------------------------------------------------------------------------------------
    /** a stand-in game under the menu (so the scrim and the fades show): a dusk gradient and some shapes */
    static void game(Graphics2D g) {
        g.setPaint(new java.awt.GradientPaint(0, 0, new Color(0x2B5876), W, H, new Color(0x4E4376)));
        g.fillRect(0, 0, W, H);
        g.setColor(new Color(0x40FFD27F, true));
        g.fillOval(860, 90, 260, 260);
        g.setColor(new Color(0x30000000, true));
        for (int i = 0; i < 6; i++) g.fillRect(i * 230 - 40, 760 - (i % 3) * 60, 200, 400);
    }

    static void save(BufferedImage img, String dir, String name) throws Exception {
        File f = new File(dir, name + ".png");
        javax.imageio.ImageIO.write(img, "png", f);
        System.out.println(f);
    }

    /** the menu now, over the stand-in game */
    static BufferedImage grab(MenuView v) {
        BufferedImage img = new BufferedImage(W, H, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        game(g);
        v.hostDraw(new Canvas(g));
        g.dispose();
        return img;
    }

    /** a part of an image, enlarged */
    static BufferedImage zoom(BufferedImage src, int x, int y, int w, int h, int z) {
        BufferedImage out = new BufferedImage(w * z, h * z, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = out.createGraphics();
        g.setRenderingHint(java.awt.RenderingHints.KEY_INTERPOLATION, java.awt.RenderingHints.VALUE_INTERPOLATION_BICUBIC);
        g.drawImage(src.getSubimage(x, y, w, h), 0, 0, w * z, h * z, null);
        g.dispose();
        return out;
    }

    /** a view on tab, its first frame drawn at now (the entrance starts), with icons on the Task tab */
    static MenuView opened(int tab, Host host) {
        Drawable[] icons = new Drawable[TASKS.length + 1];
        for (int i = 0; i < TASKS.length; i++) icons[i] = new Icon(TASK_COLORS[i], TASKS[i][0].substring(0, 1));
        MenuView v = view(model(), tab, tab == 1 ? icons : null, host);
        grab(v);
        return v;
    }

    static void motion(String out) throws Exception {
        Host host;
        MenuView v;
        // the entrance, at 40, 100, 180 and 320 ms: scrim, panel, then the staggered header, rows and bar
        for (int ms : new int[] { 40, 100, 180, 320 }) {
            SystemClock.now = 1_000_000;
            v = opened(1, new Host());
            SystemClock.now += ms;
            save(grab(v), out, String.format("thormenu-motion-enter-%03dms", ms));
        }
        // the exit, 90 ms in
        SystemClock.now = 1_000_000;
        v = opened(0, host = new Host());
        SystemClock.now += 2000;
        grab(v);
        host.close();
        SystemClock.now += 90;
        save(grab(v), out, "thormenu-motion-exit-090ms");
        // a tab change, 90 ms in: the Settings page's rows coming in from the right, staggered
        SystemClock.now = 1_000_000;
        v = opened(1, new Host());
        SystemClock.now += 2000;
        grab(v);
        key(v, KeyEvent.KEYCODE_BUTTON_R1, 1);
        SystemClock.now += 90;
        save(grab(v), out, "thormenu-motion-tab-090ms");
        // a switch turning on: mid-morph (circle to cookie) at 110 ms, the whole menu; and its switch enlarged
        SystemClock.now = 1_000_000;
        v = opened(2, new Host());
        SystemClock.now += 2000;
        grab(v);
        key(v, KeyEvent.KEYCODE_DPAD_DOWN, 5);
        SystemClock.now += 1500;
        grab(v);
        key(v, KeyEvent.KEYCODE_BUTTON_A, 1);
        long pressed = SystemClock.now;
        for (int ms : new int[] { 0, 60, 110, 200, 700 }) {
            SystemClock.now = pressed + ms;
            BufferedImage img = grab(v);
            if (ms == 110) save(img, out, "thormenu-motion-switch-morph");
            save(zoom(img, 1000, 777, 240, 110, 4), out, String.format("thormenu-motion-switch-zoom-%03dms", ms));
        }
        // waits: the statistics on their way and the switcher's list loading (Task tab, empty), 900 ms in
        SystemClock.now = 1_000_000;
        List<Row>[] rows = model();
        rows[1].clear();
        v = view(rows, 1, null, new Host());
        v.setStats("");
        grab(v);
        SystemClock.now += 900;
        save(grab(v), out, "thormenu-motion-loading");
        // a choice applied (the performance mode), its wait shown, 400 ms in
        SystemClock.now = 1_000_000;
        v = opened(2, new Host());
        SystemClock.now += 2000;
        grab(v);
        key(v, KeyEvent.KEYCODE_DPAD_RIGHT, 1);
        SystemClock.now += 400;
        BufferedImage busy = grab(v);
        save(busy, out, "thormenu-motion-busy");
        save(zoom(busy, 780, 270, 460, 110, 3), out, "thormenu-motion-busy-zoom");
        // a press, 45 ms in: the bar's Home button squeezed
        SystemClock.now = 1_000_000;
        v = opened(0, new Host());
        SystemClock.now += 2000;
        grab(v);
        key(v, KeyEvent.KEYCODE_DPAD_UP, 1);
        key(v, KeyEvent.KEYCODE_DPAD_RIGHT, 1);
        SystemClock.now += 1000;
        grab(v);
        v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_BUTTON_A));
        SystemClock.now += 45;
        save(grab(v), out, "thormenu-motion-press");
        shapes(out);
    }

    /** the shape library: each shape, then a morph (9-sided cookie to soft burst) at 0, 0.25 ... 1 and 1.15 */
    static void shapes(String out) throws Exception {
        int[] k = Theme17.FALLBACK;
        BufferedImage img = new BufferedImage(W, 520, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        g.setColor(new Color(k[Theme17.SURFACE]));
        g.fillRect(0, 0, W, 520);
        Canvas c = new Canvas(g);
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        android.graphics.Path path = new android.graphics.Path();
        g.setFont(new Font(Font.SANS_SERIF, Font.PLAIN, 20));
        for (int s = 0; s < Shapes.NAMES.length; s++) {
            float cx = 80 + s * 154, cy = 120;
            Shapes.outline(path, s, s, 0, cx, cy, 60, 0);
            p.setColor(k[s == Shapes.COOKIE9 ? Theme17.PRIMARY : Theme17.SECONDARY]);
            c.drawPath(path, p);
            g.setColor(new Color(k[Theme17.ON_SURFACE_VARIANT]));
            g.drawString(Shapes.NAMES[s], (int) cx - g.getFontMetrics().stringWidth(Shapes.NAMES[s]) / 2, 215);
        }
        float[] ps = { 0, 0.25f, 0.5f, 0.75f, 1, 1.15f };
        for (int i = 0; i < ps.length; i++) {
            float cx = 110 + i * 204, cy = 360;
            Shapes.outline(path, Shapes.COOKIE9, Shapes.SOFTBURST, ps[i], cx, cy, 70, 90 * ps[i]);
            p.setColor(k[Theme17.PRIMARY]);
            c.drawPath(path, p);
            g.setColor(new Color(k[Theme17.ON_SURFACE_VARIANT]));
            String t = "p = " + ps[i];
            g.drawString(t, (int) cx - g.getFontMetrics().stringWidth(t) / 2, 470);
        }
        g.dispose();
        save(img, out, "thormenu-motion-shapes");
    }

    // ---- the film: the menu opening, focus moving, a slider stepped, a tab change, a choice applied (its wait),
    // ---- a switch turned on, closing; 60 frames a second, numbered PNGs ---------------------------------------------
    static void film(String out) throws Exception {
        new File(out).mkdirs();
        SystemClock.now = 1_000_000;
        final long t0 = SystemClock.now;
        Host host = new Host();
        MenuView v = view(model(), 0, null, host);
        long[][] events = { // { ms, key, 0: down and up, 1: down, 2: up }
            { 650, KeyEvent.KEYCODE_DPAD_DOWN, 0 }, { 880, KeyEvent.KEYCODE_DPAD_DOWN, 0 },
            { 1100, KeyEvent.KEYCODE_DPAD_RIGHT, 0 }, { 1250, KeyEvent.KEYCODE_DPAD_RIGHT, 0 },
            { 1550, KeyEvent.KEYCODE_BUTTON_L1, 0 },
            { 2050, KeyEvent.KEYCODE_DPAD_RIGHT, 0 },
            { 2900, KeyEvent.KEYCODE_DPAD_DOWN, 0 }, { 3050, KeyEvent.KEYCODE_DPAD_DOWN, 0 },
            { 3200, KeyEvent.KEYCODE_DPAD_DOWN, 0 }, { 3350, KeyEvent.KEYCODE_DPAD_DOWN, 0 },
            { 3500, KeyEvent.KEYCODE_DPAD_DOWN, 0 },
            { 3800, KeyEvent.KEYCODE_BUTTON_A, 1 }, { 3900, KeyEvent.KEYCODE_BUTTON_A, 2 },
            { 4800, KeyEvent.KEYCODE_BUTTON_B, 1 },
        };
        int next = 0, n = 0;
        for (int i = 0; ; i++) {
            long ms = Math.round(i * 1000.0 / 60);
            SystemClock.now = t0 + ms;
            while (next < events.length && events[next][0] <= ms) {
                long[] e = events[next++];
                if (e[2] != 2) v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, (int) e[1]));
                if (e[2] != 1) v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_UP, (int) e[1]));
            }
            host.tick();
            javax.imageio.ImageIO.write(grab(v), "png", new File(out, String.format("frame-%04d.png", n++)));
            if (host.closed && SystemClock.now - host.closedAt > 150) break;
        }
        System.out.println(n + " frames at 60 fps (" + (n * 1000 / 60) + " ms) in " + out);
    }
}
