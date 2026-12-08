package org.hypnos.thormenu;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.os.SystemClock;
import android.view.KeyEvent;

import java.awt.image.BufferedImage;
import java.io.File;
import java.util.List;

/**
 * HypnOS settings on the host: the real HubModel driving the real MenuView (and PadArt) over tests/preview's Java2D
 * stand-ins, with FakeHub as the device. Three uses, as Preview has for the Thor menu:
 *   alloc | control   every kind of motion the hub has, frame by frame, with each onDraw's allocation counted (0
 *                     bytes, or the build fails); control proves the count sees an allocation when there is one
 *   render <dir>      the hub, each page, the remap flow's three steps and Help's three pages as PNGs
 *   film <dir>        a walk through it at 60 fps as numbered PNGs (ffmpeg makes the clip)
 */
public final class HubPreview {
    static final int W = Preview.W, H = Preview.H;
    static final int UP = KeyEvent.KEYCODE_DPAD_UP, DOWN = KeyEvent.KEYCODE_DPAD_DOWN, LEFT = KeyEvent.KEYCODE_DPAD_LEFT,
        RIGHT = KeyEvent.KEYCODE_DPAD_RIGHT, A = KeyEvent.KEYCODE_BUTTON_A, B = KeyEvent.KEYCODE_BUTTON_B,
        X = KeyEvent.KEYCODE_BUTTON_X, L1 = KeyEvent.KEYCODE_BUTTON_L1, R1 = KeyEvent.KEYCODE_BUTTON_R1;

    /** HubActivity's part: the view's callbacks to the model, the model's screen to the view, keys to the model first */
    static final class Host implements MenuView.Callbacks, HubModel.Screen {
        final FakeHub hub = new FakeHub();
        final HubModel model = new HubModel(hub);
        final MenuView v;
        boolean closed;
        long closedAt;

        Host(int first) {
            v = new MenuView(new Context(2f), this, Theme17.fallback());
            v.hostLayout(W, H);
            v.setHub(HubModel.FOOTER, HubModel.FOOTER_KEY, HubModel.FOOTER_HELP);
            hub.now = SystemClock.now;
            model.attach(this, first);
        }

        @Override public void changed(Row r) { model.changed(r); }
        @Override public void action(Row r) { model.action(r); }
        @Override public void footer(int i) { model.footer(i); }
        @Override public void tab(int i) { model.tab(i); }
        @Override public void close() { model.back(); }
        @Override public void page(String[] tabs, List<Row>[] rows, int tab, int sel, int dir) { v.setPage(tabs, rows, tab, sel, dir); }
        @Override public void title(String s) { v.setTitle(s); }
        @Override public void chip(String s) { v.setStats(s); }
        @Override public void art(int mode, Guide.Label[] labels) { v.setArt(mode, labels); }
        @Override public void lit(int mask) { v.setLit(mask); }
        @Override public void redraw() { v.invalidate(); }
        @Override public int sel() { return v.sel(); }

        /** the clock moved: the model's timers that are due run; a hub left plays its exit */
        void tick() {
            if (SystemClock.now > hub.now) hub.advance(SystemClock.now - hub.now);
            if (hub.left && !v.closing() && !closed) v.animateOut(() -> { closed = true; closedAt = SystemClock.now; });
        }

        void down(int code) { tick(); if (!model.key(code, 0, true, 0)) v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, code)); tick(); }
        void up(int code) { tick(); if (!model.key(code, 0, false, 0)) v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_UP, code)); tick(); }
        void key(int code) { down(code); up(code); }
        void keys(int code, int times) { for (int i = 0; i < times; i++) { key(code); settle(); } }

        /** a second passes and a frame is drawn: every spring at rest */
        void settle() {
            SystemClock.now += 1000;
            tick();
            v.hostDraw(new Canvas(null));
        }
    }

    public static void main(String[] a) throws Exception {
        if (a.length > 1 && a[0].equals("render")) render(a[1]);
        else if (a.length > 1 && a[0].equals("film")) film(a[1]);
        else alloc(a.length > 0 && a[0].equals("control"));
    }

    // ---- renders -----------------------------------------------------------------------------------------------------
    static Host opened(int page) {
        SystemClock.now = 1_000_000;
        Host h = new Host(page);
        h.v.hostDraw(new Canvas(null)); // (the first frame: the entrance starts)
        h.settle();
        return h;
    }

    static void save(Host h, String dir, String name) throws Exception {
        Preview.save(Preview.grab(h.v), dir, "hub-r3-" + name);
    }

    static void render(String dir) throws Exception {
        new File(dir).mkdirs();
        Host h = opened(HubModel.HUB);
        h.keys(DOWN, 2);
        save(h, dir, "hub");
        h = opened(HubModel.HUB);
        h.hub.launcher = false;
        h.model.reload();
        h.settle();
        save(h, dir, "hub-no-launcher");

        h = opened(HubModel.LIBRARY);
        h.keys(DOWN, 1);
        save(h, dir, "library");
        h = opened(HubModel.EMULATORS);
        h.keys(DOWN, 5);
        save(h, dir, "emulators");

        h = opened(HubModel.CONTROLLER);
        save(h, dir, "controller");
        h.keys(DOWN, 2);
        h.key(A);
        h.settle();
        save(h, dir, "controller-swap");
        h.keys(DOWN, 3);
        h.keys(RIGHT, 4);
        save(h, dir, "controller-sticks");
        h.keys(DOWN, 6);
        save(h, dir, "controller-triggers");
        h.keys(DOWN, 2);
        h.key(A);
        h.settle();
        save(h, dir, "controller-mouse");
        // one mid-move: the light going from one control to the next, 70 ms into a focus move
        h.key(DOWN);
        SystemClock.now += 70;
        save(h, dir, "controller-light-moving");

        // the remap flow: ask, the button to change lit, done
        h = opened(HubModel.CONTROLLER);
        h.keys(DOWN, 4);
        save(h, dir, "remap-0-row");
        h.key(A);
        h.settle();
        save(h, dir, "remap-1-press-the-button");
        h.key(A);
        h.settle();
        save(h, dir, "remap-2-press-what-it-should-be");
        h.key(B);
        h.settle();
        save(h, dir, "remap-3-done");
        h.keys(DOWN, 14);
        h.key(A);
        h.settle();
        save(h, dir, "reset-asks");

        h = opened(HubModel.CONTROLLER);
        h.hub.caps = "";
        h.model.reload();
        h.settle();
        save(h, dir, "controller-no-daemon");

        h = opened(HubModel.SCREENS);
        save(h, dir, "screens");
        h = opened(HubModel.UPDATES);
        h.keys(DOWN, 1);
        save(h, dir, "updates");
        h = opened(HubModel.UPDATES);
        h.hub.updater = true;
        h.model.reload();
        h.keys(DOWN, 1);
        save(h, dir, "updates-ota");
        h = opened(HubModel.HELP);
        save(h, dir, "help-at-home");
        h.key(R1);
        h.settle();
        save(h, dir, "help-in-a-game");
        h.key(R1);
        h.settle();
        save(h, dir, "help-in-the-thor-menu");
        h = opened(HubModel.ABOUT);
        save(h, dir, "about");
    }

    // ---- the walk: the film's, and the allocation check's ------------------------------------------------------------
    /** { ms, key, 0: down and up, 1: down, 2: up } */
    static final long[][] WALK = {
        { 700, DOWN, 0 }, { 900, DOWN, 0 },                                     // the hub: to Controller
        { 1300, A, 1 }, { 1400, A, 2 },                                         // open it: the page and the pad come in
        { 2000, DOWN, 0 }, { 2250, DOWN, 0 },                                   // back buttons, then the face buttons light
        { 2600, A, 1 }, { 2700, A, 2 },                                         // Swap A/B and X/Y: the switch morphs
        { 3200, DOWN, 0 }, { 3450, DOWN, 0 },                                   // D-pad, then Remap a button
        { 3800, A, 1 }, { 3900, A, 2 },                                         // "Press the button to change"
        { 4700, X, 1 }, { 4800, X, 2 },                                         // X: it lights; "Now press what X should be"
        { 5600, L1, 1 }, { 5700, L1, 2 },                                       // L1: done, "X is L1"
        { 6400, DOWN, 0 }, { 6650, RIGHT, 0 }, { 6800, RIGHT, 0 }, { 6950, RIGHT, 0 }, // the dead zone: the sticks, the slider
        { 7500, DOWN, 0 }, { 7700, DOWN, 0 }, { 7900, DOWN, 0 }, { 8100, DOWN, 0 }, { 8300, DOWN, 0 }, { 8500, DOWN, 0 }, // to the triggers
        { 8900, RIGHT, 0 },
        { 9500, B, 0 },                                                         // back to the hub
        { 10100, DOWN, 0 }, { 10300, DOWN, 0 }, { 10500, DOWN, 0 },             // to Help
        { 10900, A, 1 }, { 11000, A, 2 },
        { 12200, R1, 0 }, { 13400, R1, 0 }, { 14600, L1, 0 },                   // its three pages
        { 15400, B, 0 },                                                        // back
        { 16000, UP, 0 }, { 16200, UP, 0 }, { 16400, UP, 0 }, { 16600, UP, 0 }, { 16800, UP, 0 }, // to Library
        { 17200, A, 1 }, { 17300, A, 2 },
        { 17900, DOWN, 0 }, { 18200, DOWN, 0 }, { 18600, A, 1 }, { 18700, A, 2 }, // backdrops off
        { 19400, B, 0 },
        { 20100, B, 0 },                                                        // and out
    };
    static final long WALK_END = 20600;

    static void film(String out) throws Exception {
        new File(out).mkdirs();
        SystemClock.now = 1_000_000;
        final long t0 = SystemClock.now;
        Host h = new Host(HubModel.HUB);
        int next = 0, n = 0;
        for (int i = 0; ; i++) {
            long ms = Math.round(i * 1000.0 / 60);
            SystemClock.now = t0 + ms;
            while (next < WALK.length && WALK[next][0] <= ms) {
                long[] e = WALK[next++];
                if (e[2] != 2) h.down((int) e[1]);
                if (e[2] != 1) h.up((int) e[1]);
            }
            h.tick();
            javax.imageio.ImageIO.write(Preview.grab(h.v), "png", new File(out, String.format("frame-%04d.png", n++)));
            if (h.closed && SystemClock.now - h.closedAt > 150 || ms > WALK_END + 2000) break;
        }
        System.out.println(n + " frames at 60 fps (" + (n * 1000 / 60) + " ms) in " + out);
    }

    /** the walk at 120 Hz on a canvas that only counts; with a meter, each onDraw's allocation */
    static Host walk(Canvas canvas, Preview.Meter m) {
        final long t0 = SystemClock.now;
        Host h = new Host(HubModel.HUB);
        int next = 0;
        for (long ms = 0; ms <= WALK_END + 600; ms += 8) {
            SystemClock.now = t0 + ms;
            while (next < WALK.length && WALK[next][0] <= ms) {
                long[] e = WALK[next++];
                if (e[2] != 2) h.down((int) e[1]);
                if (e[2] != 1) h.up((int) e[1]);
            }
            h.tick();
            int before = h.v.animationFrames;
            long b0 = m == null ? 0 : m.mx.getThreadAllocatedBytes(m.id);
            h.v.hostDraw(canvas);
            if (m != null) {
                long d = m.mx.getThreadAllocatedBytes(m.id) - b0 - m.probe;
                m.frames++;
                if (h.v.animationFrames > before) m.animated++;
                if (d > 0) { m.total += d; m.worst = (int) Math.max(m.worst, d); }
            }
        }
        return h;
    }

    static void alloc(boolean control) {
        Paint.realMetrics = control;
        Canvas counting = new Canvas(null);
        // warm up: the whole walk once (class loading, the paths' arrays reaching their size)
        SystemClock.now = 1_000_000;
        walk(counting, null);
        SystemClock.now = 2_000_000;
        Preview.Meter m = new Preview.Meter();
        Host h = walk(counting, m);
        int before = h.v.animationFrames;
        SystemClock.now += 2000;
        h.v.hostDraw(counting);
        boolean stops = h.v.animationFrames == before;
        System.out.println("HypnOS settings onDraw: " + m.frames + " frames (" + m.animated + " mid-animation: entrance, pages, the pad's "
            + "lights, switch, slider, the remap flow, Help's pages, exit), " + counting.calls + " draw calls, " + m.total
            + " bytes allocated (worst frame " + m.worst + "), closed: " + h.closed + ", stops asking for frames once settled: " + stops
            + ", lines to hypnos-hwd: " + h.hub.sent);
        if (control) {
            if (m.total == 0) { System.out.println("FAIL: the control saw no allocation: the check is blind"); System.exit(1); }
            System.out.println("(control: allocations are seen when there are some)");
            return;
        }
        if (m.total != 0 || m.animated < m.frames / 4 || !stops || !h.closed) { System.out.println("FAIL: HypnOS settings allocation check"); System.exit(1); }
    }
}
