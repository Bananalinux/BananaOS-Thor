package org.hypnos.thormenu;

import android.graphics.Canvas;
import android.graphics.drawable.Drawable;
import android.os.SystemClock;
import android.view.KeyEvent;
import android.view.MotionEvent;

import java.awt.Graphics2D;
import java.awt.RenderingHints;
import java.awt.image.BufferedImage;
import java.io.File;
import java.io.PrintWriter;
import java.util.ArrayList;
import java.util.List;

/**
 * Scripted films of the Thor menu and HypnOS settings for the visual audit: the real MenuView (and HubModel, PadArt)
 * driven by timed keys, touches and model events at 60 fps, written as numbered PNGs plus events.csv (frame, ms, what
 * happened), so every animation and function can be looked at frame by frame. They extend Preview's one film and
 * HubPreview's walk to what those don't show: every tab and its switch, long lists scrolling, every row kind (a slider
 * stepped and dragged, a choice cycled, a switch flipped and flipped back mid-morph, actions), dimmed rows, Close game
 * asked and let lapse, X on an app's row, the loading indicators, the icons and statistics arriving late, a menu with
 * no game, every page of HypnOS settings, the remap flow's three ends (done, timeout, Back), reset asked and let
 * lapse (hub-reset: by the pad and by taps), taps on rows, tabs and the bar (menu-touch), and both palettes (the
 * HypnOS violet fallback, and a made-up blue system palette).
 *
 *   java ... Films <film|all> <dir> [blue]       (PREVIEW_MEDIA: a folder of game screenshots behind the menu)
 *
 * Host renders through tests/preview's Java2D stand-ins: previews, not device screenshots.
 */
public final class Films {
    static final int W = Preview.W, H = Preview.H;
    static final int UP = KeyEvent.KEYCODE_DPAD_UP, DOWN = KeyEvent.KEYCODE_DPAD_DOWN, LEFT = KeyEvent.KEYCODE_DPAD_LEFT,
        RIGHT = KeyEvent.KEYCODE_DPAD_RIGHT, A = KeyEvent.KEYCODE_BUTTON_A, B = KeyEvent.KEYCODE_BUTTON_B,
        X = KeyEvent.KEYCODE_BUTTON_X, Y = KeyEvent.KEYCODE_BUTTON_Y, L1 = KeyEvent.KEYCODE_BUTTON_L1,
        R1 = KeyEvent.KEYCODE_BUTTON_R1, BACK = KeyEvent.KEYCODE_BACK;

    /** a dark scheme from a blue seed (the launcher's preview's made-up "system palette", Theme17's role order) */
    static final int[] BLUE = {
        0xFF9ECAFF, 0xFF003258, 0xFF00497D, 0xFFD1E4FF, 0xFFBBC7DB, 0xFF3B4858, 0xFFD7E3F7, 0xFFD6BEE4, 0xFF523F5F,
        0xFFF2DAFF, 0xFF101418, 0xFF101418, 0xFF0B0E13, 0xFF191C20, 0xFF1D2024, 0xFF272A2F, 0xFF32353A, 0xFFE1E2E8,
        0xFFC3C7CF, 0xFF8D9199, 0xFF43474E, 0xFFFFB4AB, 0xFF000000 };

    static Theme17 theme = Theme17.fallback();
    /** the game behind the menu: a screenshot from PREVIEW_MEDIA, scaled to cover, or null (Preview's stand-in) */
    static BufferedImage game;

    // ---- the film machine ---------------------------------------------------------------------------------------------
    /** timed steps: at ms after the start, what happens (and its name, for events.csv) */
    static final class Script {
        final List<Long> at = new ArrayList<>();
        final List<String> what = new ArrayList<>();
        final List<Runnable> run = new ArrayList<>();
        Script on(long ms, String name, Runnable r) { at.add(ms); what.add(name); run.add(r); return this; }
    }

    interface Frame { BufferedImage grab(); }
    interface Tick { void tick(); }
    interface Done { boolean done(); }

    static void shoot(String out, Script s, long endMs, Tick tick, Frame frame, Done done) throws Exception {
        new File(out).mkdirs();
        final long t0 = SystemClock.now;
        int next = 0, n = 0;
        try (PrintWriter ev = new PrintWriter(new File(out, "events.csv"))) {
            ev.println("frame,ms,event");
            for (int i = 0; ; i++) {
                long ms = Math.round(i * 1000.0 / 60);
                SystemClock.now = t0 + ms;
                while (next < s.at.size() && s.at.get(next) <= ms) {
                    ev.println(n + "," + ms + "," + s.what.get(next));
                    s.run.get(next++).run();
                }
                tick.tick();
                javax.imageio.ImageIO.write(frame.grab(), "png", new File(out, String.format("frame-%04d.png", n++)));
                if (ms >= endMs || done.done()) break;
            }
        }
        System.out.println(n + " frames at 60 fps (" + (n * 1000 / 60) + " ms) in " + out);
    }

    /** the view drawn over the game (a screenshot, or Preview's stand-in) */
    static BufferedImage grab(MenuView v) {
        if (game == null) return Preview.grab(v);
        BufferedImage img = new BufferedImage(W, H, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        g.drawImage(game, 0, 0, null);
        v.hostDraw(new Canvas(g));
        g.dispose();
        return img;
    }

    static BufferedImage cover(File f) throws Exception {
        BufferedImage src = javax.imageio.ImageIO.read(f);
        BufferedImage img = new BufferedImage(W, H, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        g.setRenderingHint(RenderingHints.KEY_INTERPOLATION, RenderingHints.VALUE_INTERPOLATION_BILINEAR);
        double s = Math.max(W / (double) src.getWidth(), H / (double) src.getHeight());
        int w = (int) Math.ceil(src.getWidth() * s), h = (int) Math.ceil(src.getHeight() * s);
        g.drawImage(src, (W - w) / 2, (H - h) / 2, w, h, null);
        g.dispose();
        return img;
    }

    // ---- the Thor menu's host: Menu's behaviour where the films need it ---------------------------------------------
    /**
     * As Menu: a switch or choice waits on its backend (busy, WAIT_MS); Close game and X on an app's row ask once and
     * the question lapses after Confirm.WINDOW_MS; an app closed shows "Closing…", then the list is read again without
     * it; the Apps tab's list and icons arrive TASKS_MS after the tab is shown (Menu.loadTasks on the worker).
     */
    static final class MHost implements MenuView.Callbacks {
        static final long WAIT_MS = 600, TASKS_MS = 90;
        MenuView v;
        List<Row>[] rows;
        Drawable[] icons;
        final Confirm confirm = new Confirm();
        Row askingRow;
        final List<Long> laterAt = new ArrayList<>();
        final List<Runnable> later = new ArrayList<>();
        final List<Row> waiting = new ArrayList<>();
        boolean closed;
        long closedAt = -1;
        int footers;
        long waitMs = WAIT_MS;

        void later(long ms, Runnable r) { laterAt.add(SystemClock.now + ms); later.add(r); }

        @Override public void changed(Row r) {
            if (r.kind == Row.SLIDER) return;
            r.busyAt = SystemClock.now; r.idleAt = -1;
            if (!waiting.contains(r)) waiting.add(r);
        }
        @Override public void action(Row r) {
            if (r.key.equals("clean")) { r.busyAt = SystemClock.now; r.idleAt = -1; waiting.add(r); }
        }
        @Override public void footer(int i) {
            footers++;
            if (i == MenuView.CLOSE_GAME) {
                if (confirm.press("game", SystemClock.now)) { close(); return; }
                unask();
                v.setConfirm(true);
                later(Confirm.WINDOW_MS, this::disarm);
            } else close();
        }
        void disarm() { confirm.clear(); v.setConfirm(false); unask(); }
        void unask() { if (askingRow != null) { askingRow.asking = ""; askingRow.askingHelp = ""; askingRow = null; v.invalidate(); } }
        @Override public boolean closeRow(Row r) {
            if (!r.key.equals("task") || !r.closable) return false;
            if (r.busy()) return true;
            if (!confirm.press(r, SystemClock.now)) {
                v.setConfirm(false);
                unask();
                askingRow = r;
                r.asking = MenuView.ASK_ROW;
                r.askingHelp = "Press X once more to close " + r.label + " (unsaved progress is lost)";
                later(Confirm.WINDOW_MS, () -> { if (askingRow == r) disarm(); });
                return true;
            }
            disarm();
            r.valueText = "Closing…";
            r.busyAt = SystemClock.now; r.idleAt = -1;
            later(450, () -> {
                r.idleAt = SystemClock.now;
                // (Menu.loadTasks: the list read again, without the app)
                int at = rows[1].indexOf(r);
                List<Row> rs = new ArrayList<>(rows[1]);
                rs.remove(r);
                if (at == 0 && !rs.isEmpty()) rs.get(0).section = "Running";
                Drawable[] ic = new Drawable[rs.size() + 1];
                for (int i = 0, j = 0; i < icons.length && j < ic.length; i++) if (i != at) ic[j++] = icons[i];
                rows[1].clear(); rows[1].addAll(rs);
                icons = ic;
                v.setModel(Preview.TABS, rows);
                if (v.tab() == 1) v.setIcons(icons);
            });
            return true;
        }
        @Override public void tab(int i) {
            if (i == 1) later(TASKS_MS, () -> { v.setModel(Preview.TABS, rows); if (v.tab() == 1) v.setIcons(icons); });
        }
        @Override public void close() { v.animateOut(() -> { closed = true; closedAt = SystemClock.now; }); }

        void tick() {
            for (int i = waiting.size() - 1; i >= 0; i--) {
                Row r = waiting.get(i);
                if (SystemClock.now - r.busyAt >= waitMs) { r.idleAt = SystemClock.now; waiting.remove(i); }
            }
            for (boolean ran = true; ran; ) {
                ran = false;
                for (int i = 0; i < later.size(); i++) if (laterAt.get(i) <= SystemClock.now) {
                    laterAt.remove(i); Runnable r = later.remove(i); r.run(); ran = true; break;
                }
            }
        }
    }

    static Drawable[] icons() {
        Drawable[] icons = new Drawable[Preview.TASKS.length + 1];
        for (int i = 0; i < Preview.TASKS.length; i++) icons[i] = new Preview.Icon(Preview.TASK_COLORS[i], Preview.TASKS[i][0].substring(0, 1));
        return icons;
    }

    /** a menu opened on tab (its first frame is the film's first) */
    static MHost menu(int tab) {
        MHost h = new MHost();
        h.rows = Preview.model();
        h.icons = icons();
        MenuView v = new MenuView(new android.content.Context(2f), h, theme);
        h.v = v;
        v.hostLayout(W, H);
        v.setModel(Preview.TABS, h.rows);
        v.setTab(tab);
        if (tab == 1) v.setIcons(h.icons);
        v.setStats(Preview.STATS);
        v.setTitle(Preview.noGame ? "No game running" : "Dolphin");
        v.setGame(!Preview.noGame);
        return h;
    }

    static Runnable key(MenuView v, int code) {
        return () -> { v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, code)); v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_UP, code)); };
    }
    static Runnable down(MenuView v, int code) { return () -> v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, code)); }
    static Runnable up(MenuView v, int code) { return () -> v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_UP, code)); }
    static Runnable repeat(MenuView v, int code, int n) { return () -> v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, code, n)); }
    static Runnable touch(MenuView v, int action, float x, float y) { return () -> v.onTouchEvent(new MotionEvent(action, x, y)); }

    static void menuFilm(String out, MHost h, Script s, long end) throws Exception {
        shoot(out, s, end, h::tick, () -> grab(h.v), () -> h.closed && SystemClock.now - h.closedAt > 150);
    }

    // ---- the Thor menu's films -----------------------------------------------------------------------------------------
    /** every tab and its switch both ways (and round), the Apps tab's list arriving late, long lists scrolling */
    static void tabs(String out) throws Exception {
        SystemClock.now = 1_000_000;
        MHost h = menu(0);
        MenuView v = h.v;
        Script s = new Script();
        long t = 700;
        s.on(t, "R1 Apps (list and icons arrive 90 ms later)", key(v, R1));
        s.on(t += 900, "R1 Device", key(v, R1));
        s.on(t += 900, "R1 Quick (round)", key(v, R1));
        s.on(t += 900, "L1 Device (round back)", key(v, L1));
        s.on(t += 900, "L1 Apps", key(v, L1));
        s.on(t += 700, "L1 Quick", key(v, L1));
        s.on(t += 700, "R1 R1 fast (Apps, Device mid-motion)", key(v, R1));
        s.on(t += 120, "R1", key(v, R1));
        t += 900;
        for (int i = 0; i < 18; i++) s.on(t += 140, "Down (Device scrolls)", key(v, DOWN));
        s.on(t += 400, "Down x2 held (repeats)", repeat(v, DOWN, 1));
        s.on(t += 50, "repeat", repeat(v, DOWN, 2));
        s.on(t += 50, "repeat", repeat(v, DOWN, 3));
        s.on(t += 50, "up", up(v, DOWN));
        s.on(t += 600, "Down from the bar: round to the first row (scroll back to top)", key(v, DOWN));
        s.on(t += 700, "Up from the first row: the bar", key(v, UP));
        s.on(t += 600, "Up from the bar: the last row (scroll to the end)", key(v, UP));
        s.on(t += 900, "B (exit)", key(v, B));
        menuFilm(out, h, s, t + 1500);
    }

    /** every row kind: a slider stepped (to both ends) and dragged, a choice cycled, a switch flipped (and flipped back
     *  mid-morph), an action pressed (its squeeze), the bar's buttons pressed */
    static void rows(String out) throws Exception {
        SystemClock.now = 1_000_000;
        MHost h = menu(0);
        MenuView v = h.v;
        Script s = new Script();
        long t = 600;
        s.on(t, "Down (Top screen brightness)", key(v, DOWN));
        for (int i = 0; i < 8; i++) s.on(t += 90, "Right (slider steps fast)", key(v, RIGHT));
        s.on(t += 600, "Left held (repeats to 0%)", down(v, LEFT));
        for (int i = 1; i <= 16; i++) s.on(t += 50, "repeat", repeat(v, LEFT, i));
        s.on(t += 30, "up", up(v, LEFT));
        s.on(t += 700, "Right x1 from 0%", key(v, RIGHT));
        // a drag on the bottom brightness slider (row 2: y 440..544 px), from 25% to 95% and back
        final float y = 492;
        s.on(t += 700, "touch down on Bottom screen brightness", touch(v, MotionEvent.ACTION_DOWN, 700, y));
        for (int i = 1; i <= 40; i++) { final float x = 700 + i * 10; s.on(t += 16, "drag", touch(v, MotionEvent.ACTION_MOVE, x, y)); }
        for (int i = 1; i <= 30; i++) { final float x = 1100 - i * 15; s.on(t += 16, "drag", touch(v, MotionEvent.ACTION_MOVE, x, y)); }
        s.on(t += 16, "touch up", touch(v, MotionEvent.ACTION_UP, 650, y));
        s.on(t += 600, "Up x2 (Performance)", key(v, UP));
        s.on(t += 150, "Up", key(v, UP));
        s.on(t += 500, "Right (choice: High, a wait)", key(v, RIGHT));
        s.on(t += 900, "Right (choice round: Power saving)", key(v, RIGHT));
        s.on(t += 900, "Left", key(v, LEFT));
        s.on(t += 250, "A (choice moves on, squeeze)", key(v, A));
        s.on(t += 900, "Down x3 (Fan)", key(v, DOWN));
        s.on(t += 120, "Down", key(v, DOWN));
        s.on(t += 120, "Down", key(v, DOWN));
        for (int i = 0; i < 4; i++) s.on(t += 160, "Right (Fan cycled fast)", key(v, RIGHT));
        s.on(t += 900, "Down x3 (Screen recording)", key(v, DOWN));
        s.on(t += 120, "Down", key(v, DOWN));
        s.on(t += 120, "Down", key(v, DOWN));
        s.on(t += 500, "A held (action squeeze)", down(v, A));
        s.on(t += 400, "A up", up(v, A));
        s.on(t += 700, "R1 R1 (Device)", key(v, R1));
        s.on(t += 150, "R1", key(v, R1));
        for (int i = 0; i < 5; i++) s.on(t += 120 + (i == 0 ? 600 : 0), "Down (to Vibration)", key(v, DOWN));
        s.on(t += 600, "A (switch off)", key(v, A));
        s.on(t += 1000, "A (switch on)", key(v, A));
        s.on(t += 90, "A again 90 ms in (flip back mid-morph)", key(v, A));
        s.on(t += 120, "A again (on)", key(v, A));
        s.on(t += 1200, "Down (Lock controller)", key(v, DOWN));
        s.on(t += 500, "Right (switch by the side key)", key(v, RIGHT));
        s.on(t += 1100, "Up from first row to the bar (Up x7)", () -> { for (int i = 0; i < 7; i++) key(v, UP).run(); });
        s.on(t += 700, "Right along the bar", key(v, RIGHT));
        s.on(t += 400, "Right", key(v, RIGHT));
        s.on(t += 400, "Left", key(v, LEFT));
        s.on(t += 400, "A held on Home (squeeze)", down(v, A));
        s.on(t += 300, "A up (the menu goes)", up(v, A));
        menuFilm(out, h, s, t + 1500);
    }

    /** Close game asked (X, then let lapse, then X X), X on an app's row asked and done, Y's squeeze */
    static void close(String out) throws Exception {
        SystemClock.now = 1_000_000;
        MHost h = menu(0);
        MenuView v = h.v;
        Script s = new Script();
        long t = 700;
        s.on(t, "X (Close game asks: Press again)", key(v, X));
        s.on(t += 3600, "(3 s passed: the question lapsed)", () -> { });
        s.on(t += 300, "R1 (Apps)", key(v, R1));
        s.on(t += 800, "Down (RetroArch)", key(v, DOWN));
        s.on(t += 600, "X (row asks: Press X again)", key(v, X));
        s.on(t += 1200, "X (closes RetroArch: Closing…, list read again)", key(v, X));
        s.on(t += 1500, "X (Cocoon now: asks)", key(v, X));
        s.on(t += 3600, "(lapsed)", () -> { });
        s.on(t += 300, "Up (the game's row)", key(v, UP));
        s.on(t += 600, "X on the game's row (Close game asks on the bar)", key(v, X));
        s.on(t += 1200, "Down (focus moves; the bar keeps asking)", key(v, DOWN));
        s.on(t += 900, "Down x5 to the bar", () -> { for (int i = 0; i < 5; i++) key(v, DOWN).run(); });
        s.on(t += 700, "Right x3 (Close game button, asking)", () -> { for (int i = 0; i < 3; i++) key(v, RIGHT).run(); });
        s.on(t += 1500, "Y held (Screenshot squeeze)", down(v, Y));
        s.on(t += 200, "Y up", up(v, Y));
        s.on(t += 300, "X again (asks anew), then X (closes: the menu goes)", key(v, X));
        s.on(t += 900, "X", key(v, X));
        menuFilm(out, h, s, t + 1500);
    }

    /** the loading indicators: statistics awaited then arriving (and changing width), the Apps list empty then arriving,
     *  a long wait on a choice, Close all other apps' wait */
    static void loading(String out) throws Exception {
        SystemClock.now = 1_000_000;
        MHost h = menu(0);
        MenuView v = h.v;
        h.v.setStats("");
        final List<Row> apps = new ArrayList<>(h.rows[1]);
        h.rows[1].clear();
        v.setModel(Preview.TABS, h.rows);
        h.waitMs = 1800;
        Script s = new Script();
        long t = 1300;
        s.on(t, "statistics arrive", () -> v.setStats(Preview.STATS));
        s.on(t += 1100, "statistics change (shorter line)", () -> v.setStats("CPU 9% 41°C · GPU 12% · RAM 4.1/16 GB · Battery 81%"));
        s.on(t += 900, "statistics change (back)", () -> v.setStats(Preview.STATS));
        s.on(t += 600, "Right (choice waits 1.8 s)", key(v, RIGHT));
        s.on(t += 2600, "R1 (Apps: empty, loading)", () -> { h.laterAt.clear(); h.later.clear(); v.setTab(1); });
        s.on(t += 1600, "the list arrives", () -> { h.rows[1].addAll(apps); v.setModel(Preview.TABS, h.rows); });
        s.on(t += 150, "the icons arrive", () -> v.setIcons(h.icons));
        s.on(t += 900, "Down x6 (Close all other apps)", () -> { for (int i = 0; i < 6; i++) key(v, DOWN).run(); });
        s.on(t += 600, "A (Close all: waits)", key(v, A));
        s.on(t += 2400, "statistics lost (loading again)", () -> v.setStats(""));
        s.on(t += 1500, "statistics back", () -> v.setStats(Preview.STATS));
        s.on(t += 900, "B", key(v, B));
        menuFilm(out, h, s, t + 1500);
    }

    /** dimmed rows with their reasons (each tab), then a menu opened with no game behind it */
    static void dimmed(String out) throws Exception {
        SystemClock.now = 1_000_000;
        Preview.dimmed = true;
        MHost h = menu(0);
        Preview.dimmed = false;
        MenuView v = h.v;
        Script s = new Script();
        long t = 700;
        s.on(t, "Down (Top screen brightness: dimmed, unknown)", key(v, DOWN));
        s.on(t += 700, "Right on it (nothing)", key(v, RIGHT));
        s.on(t += 500, "A on it (nothing)", key(v, A));
        s.on(t += 600, "L1 (Device)", key(v, L1));
        for (int i = 0; i < 9; i++) s.on(t += (i == 0 ? 800 : 300), "Down (through dimmed rows)", key(v, DOWN));
        s.on(t += 800, "B", key(v, B));
        shoot(out, s, t + 400, h::tick, () -> grab(h.v), () -> h.closed && SystemClock.now - h.closedAt > 150);
        // no game: the first button closes the menu, Close game is off and says why
        SystemClock.now = 1_000_000;
        Preview.noGame = true;
        MHost g = menu(0);
        Preview.noGame = false;
        MenuView w = g.v;
        Script s2 = new Script();
        t = 700;
        s2.on(t, "Up (the bar: Close menu)", key(w, UP));
        s2.on(t += 600, "Right x3 (Close game: off, why)", () -> { for (int i = 0; i < 3; i++) key(w, RIGHT).run(); });
        s2.on(t += 900, "X (nothing)", key(w, X));
        s2.on(t += 600, "A (nothing)", key(w, A));
        s2.on(t += 600, "Left x3, A (Close menu)", () -> { for (int i = 0; i < 3; i++) key(w, LEFT).run(); });
        s2.on(t += 600, "A", key(w, A));
        shoot(out + "-nogame", s2, t + 1500, g::tick, () -> grab(g.v), () -> g.closed && SystemClock.now - g.closedAt > 150);
    }

    /** a tap: down, then up a little later (as a finger) */
    static void tap(Script s, long at, String what, MenuView v, float x, float y) {
        s.on(at, what, touch(v, MotionEvent.ACTION_DOWN, x, y));
        s.on(at + 90, "(up)", touch(v, MotionEvent.ACTION_UP, x, y));
    }

    /** touch: taps on rows of each kind (a choice moves on, a switch flips, an action presses), on a row half under
     *  the container's edge (the list scrolls it into view), on the tabs, and on the bar */
    static void touchFilm(String out) throws Exception {
        SystemClock.now = 1_000_000;
        MHost h = menu(0);
        MenuView v = h.v;
        Script s = new Script();
        // (rows: 216 + 112 i px down, 104 px tall, without headings; Device's first row has a 64 px heading above it)
        long t = 800;
        tap(s, t, "tap Fan (focus moves there, the choice moves on)", v, 400, 604);
        tap(s, t += 900, "tap Fan again", v, 400, 604);
        tap(s, t += 900, "tap Performance", v, 400, 268);
        tap(s, t += 900, "tap Screens (the last row shown: the choice moves on, its backend waits)", v, 400, 880);
        tap(s, t += 1100, "tap the Device tab", v, 580, 68);
        tap(s, t += 1100, "tap Vibration (half under the edge: scrolls, the switch flips)", v, 400, 880);
        tap(s, t += 1100, "tap Vibration again (flips back)", v, 400, 736);
        tap(s, t += 160, "tap it again mid-flip", v, 400, 736);
        tap(s, t += 1100, "tap the Apps tab", v, 360, 68);
        tap(s, t += 1000, "tap RetroArch", v, 600, 392);
        tap(s, t += 1100, "tap Close game on the bar (asks)", v, 1090, 810 + 120);
        tap(s, t += 1400, "tap Resume (the menu goes)", v, 130, 930);
        menuFilm(out, h, s, t + 1500);
    }

    /** the Controller page's reset: asked, let lapse, asked again and done, by the pad; then asked and done by taps */
    static void hubReset(String out) throws Exception {
        SystemClock.now = 1_000_000;
        HubPreview.Host h = hub(HubModel.CONTROLLER);
        Script s = new Script();
        long t = 900;
        s.on(t, "Up (the bar)", hk(h, UP));
        s.on(t += 500, "Up (the last row: Reset controller settings)", hk(h, UP));
        s.on(t += 900, "A (Reset asks: Press A again)", hk(h, A));
        s.on(t += 3500, "(3 s: lapsed)", () -> { });
        s.on(t += 500, "A (asks)", hk(h, A));
        s.on(t += 900, "A (reset done)", hk(h, A));
        s.on(t += 1500, "Up x2", () -> { h.key(UP); h.key(UP); });
        s.on(t += 900, "Down x2 (Reset again)", () -> { h.key(DOWN); h.key(DOWN); });
        // (the last row, scrolled to the end: its middle about 830 px down)
        s.on(t += 900, "tap Reset (asks)", touch(h.v, MotionEvent.ACTION_DOWN, 900, 830));
        s.on(t += 90, "(up)", touch(h.v, MotionEvent.ACTION_UP, 900, 830));
        s.on(t += 900, "tap Reset again (done)", touch(h.v, MotionEvent.ACTION_DOWN, 900, 830));
        s.on(t += 90, "(up)", touch(h.v, MotionEvent.ACTION_UP, 900, 830));
        s.on(t += 1500, "B (hub)", hk(h, B));
        s.on(t += 1000, "B (close)", hk(h, B));
        hubFilm(out, h, s, t + 1500);
    }

    /** Preview's own film (open, focus, a slider, a tab, a choice, a switch, close), in the palette chosen */
    static void walk(String out) throws Exception {
        SystemClock.now = 1_000_000;
        MHost h = menu(0);
        MenuView v = h.v;
        long[][] events = {
            { 650, DOWN }, { 880, DOWN }, { 1100, RIGHT }, { 1250, RIGHT }, { 1550, L1 }, { 2050, RIGHT },
            { 2900, DOWN }, { 3050, DOWN }, { 3200, DOWN }, { 3350, DOWN }, { 3500, DOWN }, { 3800, A }, { 4800, B } };
        Script s = new Script();
        for (long[] e : events) s.on(e[0], KeyEvent.class.getSimpleName() + " " + e[1], key(v, (int) e[1]));
        menuFilm(out, h, s, 7000);
    }

    // ---- HypnOS settings' films -----------------------------------------------------------------------------------------
    static Runnable hk(HubPreview.Host h, int code) { return () -> h.key(code); }

    static HubPreview.Host hub(int page) {
        HubPreview.Host h = new HubPreview.Host(page);
        h.v.setTheme(theme);
        return h;
    }

    static void hubFilm(String out, HubPreview.Host h, Script s, long end) throws Exception {
        shoot(out, s, end, h::tick, () -> grab(h.v), () -> h.closed && SystemClock.now - h.closedAt > 150);
    }

    /** every page of HypnOS settings, opened from the hub and back, with what each page's rows do */
    static void hubPages(String out) throws Exception {
        SystemClock.now = 1_000_000;
        HubPreview.Host h = hub(HubModel.HUB);
        Script s = new Script();
        long t = 800;
        // Library: rescan (Reading…), backdrops
        s.on(t, "A (Library)", hk(h, A));
        s.on(t += 900, "Down (Rescan)", hk(h, DOWN));
        s.on(t += 500, "A (Rescan: Reading…)", () -> { h.hub.hold = true; h.key(A); });
        s.on(t += 900, "the rescan is done", () -> { h.hub.hold = false; h.hub.runWorker(); });
        s.on(t += 700, "Down x2", () -> { h.key(DOWN); h.key(DOWN); });
        s.on(t += 700, "B (back to the hub)", hk(h, B));
        // Emulators: a long list of facts
        s.on(t += 900, "Down, A (Emulators)", () -> { h.key(DOWN); h.key(A); });
        for (int i = 0; i < 11; i++) s.on(t += (i == 0 ? 900 : 160), "Down (scroll)", hk(h, DOWN));
        s.on(t += 700, "B", hk(h, B));
        // Screens and dock: the navigation bar switch (its wait), the screens now
        s.on(t += 900, "Down x2, A (Screens and dock)", () -> { h.key(DOWN); h.key(DOWN); h.key(A); });
        s.on(t += 900, "A (navigation bar on, waits 500 ms)", () -> { h.hub.hold = true; h.key(A); });
        s.on(t += 500, "applied", () -> { h.hub.hold = false; h.hub.runWorker(); });
        s.on(t += 700, "Down x2", () -> { h.key(DOWN); h.key(DOWN); });
        s.on(t += 700, "B", hk(h, B));
        // Updates (no OTA: the four steps)
        s.on(t += 900, "Down, A (Updates)", () -> { h.key(DOWN); h.key(A); });
        for (int i = 0; i < 4; i++) s.on(t += (i == 0 ? 900 : 300), "Down", hk(h, DOWN));
        s.on(t += 700, "B", hk(h, B));
        // Help: the three pages, round both ways
        s.on(t += 900, "Down, A (Help)", () -> { h.key(DOWN); h.key(A); });
        s.on(t += 1300, "R1", hk(h, R1));
        s.on(t += 1300, "R1", hk(h, R1));
        s.on(t += 1300, "R1 (round)", hk(h, R1));
        s.on(t += 1000, "L1 (round back)", hk(h, L1));
        s.on(t += 1000, "Down (the bar)", hk(h, DOWN));
        s.on(t += 600, "B", hk(h, B));
        // About
        s.on(t += 900, "Down, A (About)", () -> { h.key(DOWN); h.key(A); });
        for (int i = 0; i < 7; i++) s.on(t += (i == 0 ? 900 : 250), "Down", hk(h, DOWN));
        s.on(t += 500, "Right (the bar: Android settings)", hk(h, RIGHT));
        s.on(t += 700, "B", hk(h, B));
        s.on(t += 900, "B (close)", hk(h, B));
        hubFilm(out, h, s, t + 1500);
    }

    /** the Controller page: the pad drawing's light following the focus down the whole list; the remap flow done,
     *  let time out, and cancelled with Back; reset asked, let lapse, then done; a page with the daemon gone */
    static void hubRemap(String out) throws Exception {
        SystemClock.now = 1_000_000;
        HubPreview.Host h = hub(HubModel.CONTROLLER);
        Script s = new Script();
        long t = 900;
        // (16 rows, then the bar's two buttons)
        for (int i = 0; i < 17; i++) s.on(t += 260, "Down (the light follows; 16, 17: the bar)", hk(h, DOWN));
        s.on(t += 600, "Down (round to the first row)", hk(h, DOWN));
        for (int i = 0; i < 4; i++) s.on(t += (i == 0 ? 700 : 200), "Down (to Remap a button)", hk(h, DOWN));
        s.on(t += 700, "A (Press the button to change)", hk(h, A));
        s.on(t += 1200, "Y (lit; Now press what Y should be)", hk(h, Y));
        s.on(t += 1500, "R1 (done: Y is R1)", hk(h, R1));
        s.on(t += 1500, "A (again)", hk(h, A));
        s.on(t += 1200, "B (lit; now press what B should be)", hk(h, B));
        s.on(t += 400, "(wait 8 s: the flow times out)", () -> { });
        t += 8400;
        s.on(t += 400, "A (again)", hk(h, A));
        s.on(t += 1200, "Back (cancel)", hk(h, BACK));
        for (int i = 0; i < 11; i++) s.on(t += (i == 0 ? 800 : 120), "Down (to Reset)", hk(h, DOWN));
        s.on(t += 700, "A (Reset asks: Press A again)", hk(h, A));
        s.on(t += 3500, "(3 s: lapsed)", () -> { });
        s.on(t += 300, "A (asks)", hk(h, A));
        s.on(t += 800, "A (reset done)", hk(h, A));
        s.on(t += 1500, "the daemon stops answering (page read again)", () -> { h.hub.caps = ""; h.model.reload(); });
        for (int i = 0; i < 3; i++) s.on(t += (i == 0 ? 600 : 400), "Up (dimmed rows)", hk(h, UP));
        s.on(t += 1200, "B (hub)", hk(h, B));
        s.on(t += 1000, "B (close)", hk(h, B));
        hubFilm(out, h, s, t + 1500);
    }

    /** HubPreview's walk, in the palette chosen */
    static void hubWalk(String out) throws Exception {
        SystemClock.now = 1_000_000;
        HubPreview.Host h = hub(HubModel.HUB);
        Script s = new Script();
        for (long[] e : HubPreview.WALK) {
            final int code = (int) e[1];
            s.on(e[0], "key " + code + (e[2] == 1 ? " down" : e[2] == 2 ? " up" : ""),
                () -> { if (e[2] != 2) h.down(code); if (e[2] != 1) h.up(code); });
        }
        hubFilm(out, h, s, HubPreview.WALK_END + 2000);
    }

    public static void main(String[] a) throws Exception {
        String which = a[0], dir = a[1];
        if (a.length > 2 && a[2].equals("blue")) theme = new Theme17(BLUE);
        String media = System.getenv("PREVIEW_MEDIA");
        if (media != null && !media.isEmpty()) {
            File f = new File(media, System.getProperty("film.game", "GameCube/Animal Crossing.snap.png"));
            if (f.isFile()) game = cover(f);
        }
        String[] all = { "menu-walk", "menu-tabs", "menu-rows", "menu-close", "menu-loading", "menu-dimmed", "hub-walk", "hub-pages", "hub-remap", "menu-touch", "hub-reset" };
        for (String f : which.equals("all") ? all : which.split(",")) {
            String out = new File(dir, f).getPath();
            switch (f) {
                case "menu-walk": walk(out); break;
                case "menu-tabs": tabs(out); break;
                case "menu-rows": rows(out); break;
                case "menu-close": close(out); break;
                case "menu-loading": loading(out); break;
                case "menu-dimmed": dimmed(out); break;
                case "hub-walk": hubWalk(out); break;
                case "hub-pages": hubPages(out); break;
                case "hub-remap": hubRemap(out); break;
                case "menu-touch": touchFilm(out); break;
                case "hub-reset": hubReset(out); break;
                default: throw new IllegalArgumentException(f);
            }
        }
    }
}
