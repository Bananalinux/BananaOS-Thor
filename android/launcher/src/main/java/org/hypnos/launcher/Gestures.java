package org.hypnos.launcher;

import android.Manifest;
import android.annotation.SuppressLint;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.Insets;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.hardware.display.DisplayManager;
import android.hardware.input.InputManager;
import android.os.IBinder;
import android.os.SystemClock;
import android.util.Log;
import android.view.Display;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.view.WindowMetrics;
import android.widget.Toast;

import java.util.HashMap;
import java.util.Iterator;
import java.util.Map;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * The window gestures, wired to Android (docs/gaming-lineage/gestures.md): the edge strips on both screens, what a
 * gesture does, the tray of minimized apps, and the pad chords ThorMenu's key handler sends. The recognising is
 * EdgeGesture's, the picture GestureView's, the moves Moves', the list Tray's; this class only connects them.
 *
 *   the strips    a thin window along each screen's hinge edge (and the tray screen's sides). A spy window
 *                 (INPUT_FEATURE_SPY, MONITOR_INPUT) that is a trusted overlay sees a touch that lands there while
 *                 the game below gets it too; once EdgeGesture says GRABBED, pilferPointers takes the rest of the touch
 *                 from the game (it gets a cancel). Without those (unverified on a device): an ordinary touchable strip,
 *                 which keeps its 20dp from the game.
 *   the overlays  one full-screen GestureView window per screen, added once at set-up but hidden (its view GONE: no
 *                 surface), made VISIBLE when a gesture starts and hidden again when it is idle; not touchable,
 *                 except while the tray shows (its chips are tapped and dragged).
 *   the pad       a broadcast from system_server (KeyHandler.java in ThorMenu), only from a sender holding
 *                 INJECT_EVENTS: extra "do" names the chord (Chords.java's names). A pad move is drawn as a touch
 *                 gesture's card (GestureView.padLift, then a beat later its throw, minimize or the TV).
 *
 * Idle cost: the strips' windows (no frames, no input until a finger lands in one), the hidden overlays (a window
 * record each, no surface, no frame), a display listener and a receiver. Nothing polls. The IPCs (task list, snapshots, the moves) run on one worker thread.
 */
final class Gestures {
    private static final String TAG = "HypnosGestures";
    static final String ACTION_WINDOW = "org.hypnos.launcher.action.WINDOW", EXTRA_DO = "do";
    /**
     * ThorMenu's notes that a Thor press made a chord, and that it was let go: ignored. With ThorMenu installed the
     * launcher never acts on a Thor tap (Keys, Core), and without it there are no chords, so no tap is to be cancelled.
     */
    static final String THOR_CHORD = "thor_chord", THOR_CHORD_END = "thor_chord_end";
    /** the tray goes by itself after this long without a touch (touch only: the pad's tray waits for Thor's release) */
    static final long TRAY_IDLE_MS = 4000;
    /** a tray chip dragged this far (dp) towards the hinge restores it on the other screen; away from it, closes it */
    static final float CHIP_DRAG = 56;

    private static Context app;
    private static DisplayManager dm;
    private static final Tray tray = new Tray();
    private static final Map<Integer, Tile> chipTiles = new HashMap<>();
    private static final Tile[] chipArray = new Tile[Tray.MAX];
    private static final int[] alive = new int[64];
    private static final ExecutorService work = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "hypnos-windows");
        t.setDaemon(true);
        return t;
    });

    private static Screen top, bottom;
    private static int tv = -1;
    private static boolean spyOk, trusted, monitor, padTray;

    private Gestures() {}

    // ---- one screen ---------------------------------------------------------------------------------------------------

    private static final class Screen {
        final int display, w, h;
        final float dp;
        final WindowManager wm;
        final EdgeGesture g;
        final GestureView view;
        final WindowManager.LayoutParams viewLp;
        final float hingeInset, farInset;
        View hinge, left, right;
        /** the overlay's window exists (added hidden at set-up: overlay()); it shows (its view VISIBLE) */
        boolean viewAdded, shown;
        int firstPointer;
        /** what a pull here would pick up (null: not known yet, or the launcher is in front) */
        Moves.App held;
        Tile heldTile, heldIcon;
        long heldAsked;

        Screen(Context wc, Display d, int hingeSide, boolean sides) {
            display = d.getDisplayId();
            wm = wc.getSystemService(WindowManager.class);
            WindowMetrics m = wm.getCurrentWindowMetrics();
            Rect b = m.getBounds();
            w = b.width(); h = b.height();
            dp = wc.getResources().getDisplayMetrics().density;
            Insets in = m.getWindowInsets().getInsets(WindowInsets.Type.systemBars());
            hingeInset = hingeSide == EdgeGesture.HINGE_TOP ? in.top : in.bottom;
            farInset = hingeSide == EdgeGesture.HINGE_TOP ? in.bottom : in.top;
            g = new EdgeGesture(dp).size(w, h, hingeSide);
            g.hingeInset = hingeInset;
            g.farInset = farInset;
            g.sides = sides;
            view = new GestureView(wc, Core.tokens, dp, hingeSide);
            view.insets(hingeInset, farInset);
            // (laid out at once: a gesture asks for the view's size before its window has had a layout pass)
            view.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY));
            view.layout(0, 0, w, h);
            view.setListener(v -> idle(this));
            view.setOnTouchListener((v, e) -> trayTouch(this, e));
            viewLp = params(w, h, 0, 0, false, "hypnos-gestures");
            viewLp.flags |= WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE;
        }

        boolean holdsTray() { return this == trayScreen(); }
    }

    /** the screen the tray shows on: the bottom one, or the top when there is no bottom screen */
    private static Screen trayScreen() { return bottom != null ? bottom : top; }

    private static Screen other(Screen s) { return s == top ? bottom : s == bottom ? top : null; }

    // ---- start ---------------------------------------------------------------------------------------------------------

    /** from Core.start, once */
    static void start(Context c) {
        app = c.getApplicationContext();
        dm = app.getSystemService(DisplayManager.class);
        monitor = granted("android.permission.MONITOR_INPUT");
        trusted = granted("android.permission.INTERNAL_SYSTEM_WINDOW");
        // (a spy window must be a trusted overlay: without INTERNAL_SYSTEM_WINDOW the trusted flag is dropped, so no spy)
        spyOk = monitor && trusted;
        if (!granted(Manifest.permission.SYSTEM_ALERT_WINDOW)) { Log.w(TAG, "no SYSTEM_ALERT_WINDOW: no window gestures"); return; }
        dm.registerDisplayListener(displays, Core.ui);
        IntentFilter f = new IntentFilter(ACTION_WINDOW);
        // (only system_server holds INJECT_EVENTS among the senders that matter: no app can fake a chord)
        app.registerReceiver(pad, f, "android.permission.INJECT_EVENTS", Core.ui, Context.RECEIVER_EXPORTED);
        Core.ui.post(Gestures::setUp);
        Log.i(TAG, "window gestures: spy strips " + spyOk + " (MONITOR_INPUT " + monitor + ", INTERNAL_SYSTEM_WINDOW " + trusted + ")");
    }

    private static boolean granted(String p) { return app.checkSelfPermission(p) == PackageManager.PERMISSION_GRANTED; }

    /** (re)builds the screens: at start and when a display comes or goes */
    private static void setUp() {
        tearDown();
        Display d0 = dm.getDisplay(Display.DEFAULT_DISPLAY), d1 = Core.bottomDisplay(dm);
        try {
            if (d0 != null) top = screen(d0, EdgeGesture.HINGE_BOTTOM, d1 == null);
            if (d1 != null) bottom = screen(d1, EdgeGesture.HINGE_TOP, true);
        } catch (RuntimeException e) { Log.w(TAG, "no window gestures: " + e); tearDown(); return; }
        refresh();
    }

    private static Screen screen(Display d, int hingeSide, boolean sides) {
        Context wc = app.createWindowContext(d, WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY, null);
        Screen s = new Screen(wc, d, hingeSide, sides);
        EdgeGesture g = s.g;
        s.hinge = strip(s, 0, (int) g.stripTop(), s.w, (int) (EdgeGesture.EDGE * s.dp), "hypnos-gesture-hinge");
        if (sides) {
            int y0 = (int) (hingeSide == EdgeGesture.HINGE_TOP ? g.stripBottom() : s.farInset);
            int y1 = (int) (hingeSide == EdgeGesture.HINGE_TOP ? s.h - s.farInset : g.stripTop());
            int sw = (int) (EdgeGesture.SIDE * s.dp);
            s.left = strip(s, 0, y0, sw, y1 - y0, "hypnos-gesture-left");
            s.right = strip(s, s.w - sw, y0, sw, y1 - y0, "hypnos-gesture-right");
        }
        overlay(s);	// (after the strips: above them, as when it was added during a gesture; the tray's touches are its)
        return s;
    }

    private static void tearDown() {
        for (Screen s : new Screen[] { top, bottom }) {
            if (s == null) continue;
            for (View v : new View[] { s.hinge, s.left, s.right, s.viewAdded ? s.view : null })
                if (v != null) try { s.wm.removeViewImmediate(v); } catch (RuntimeException ignored) { }
        }
        top = bottom = null;
    }

    /** whether the other screen is on, and whether a TV is there */
    private static void refresh() {
        tv = Moves.tv(dm);
        boolean both = top != null && bottom != null && on(top) && on(bottom);
        for (Screen s : new Screen[] { top, bottom }) {
            if (s == null) continue;
            s.g.other = both;
            s.g.tv = tv >= 0;
        }
    }

    private static boolean on(Screen s) {
        Display d = dm.getDisplay(s.display);
        return d != null && d.getState() != Display.STATE_OFF;
    }

    private static final DisplayManager.DisplayListener displays = new DisplayManager.DisplayListener() {
        @Override public void onDisplayAdded(int id) { setUp(); }
        @Override public void onDisplayRemoved(int id) { setUp(); }
        @SuppressWarnings("deprecation")	// (getRealSize: the display's size as the strips were placed for it)
        @Override public void onDisplayChanged(int id) {
            Screen s = id == Display.DEFAULT_DISPLAY ? top : bottom != null && bottom.display == id ? bottom : null;
            if (s != null) {
                // (a new size or rotation: the strips are placed again; a screen turned off or on: only the flags)
                Display d = dm.getDisplay(id);
                android.graphics.Point p = new android.graphics.Point();
                if (d != null) d.getRealSize(p);
                if (d != null && (p.x != s.w || p.y != s.h)) { setUp(); return; }
            }
            refresh();
        }
    };

    // ---- windows -------------------------------------------------------------------------------------------------------

    private static WindowManager.LayoutParams params(int w, int h, int x, int y, boolean spy, String title) {
        WindowManager.LayoutParams lp = new WindowManager.LayoutParams(w, h, WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL
                        | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                PixelFormat.TRANSLUCENT);
        lp.gravity = Gravity.TOP | Gravity.START;
        lp.x = x; lp.y = y;
        lp.setFitInsetsTypes(0);
        lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
        lp.setTitle(title);
        if (trusted) hidden(lp, "setTrustedOverlay");
        if (spy) {
            try {
                int feature = WindowManager.LayoutParams.class.getField("INPUT_FEATURE_SPY").getInt(null);
                java.lang.reflect.Field f = WindowManager.LayoutParams.class.getField("inputFeatures");
                f.setInt(lp, f.getInt(lp) | feature);
            } catch (Exception e) { Log.w(TAG, "no INPUT_FEATURE_SPY: " + e); }
        }
        return lp;
    }

    private static void hidden(Object o, String method) {
        try { o.getClass().getMethod(method).invoke(o); } catch (Exception e) { Log.w(TAG, "no " + method + ": " + e); }
    }

    /** an edge strip: a spy window if allowed, else (or if the system refuses it) an ordinary touchable one */
    @SuppressLint("ClickableViewAccessibility")
    private static View strip(Screen s, int x, int y, int w, int h, String title) {
        View v = new View(app);
        v.setOnTouchListener((view, e) -> { stripTouch(s, view, e); return true; });
        if (spyOk) {
            try { s.wm.addView(v, params(w, h, x, y, true, title)); return v; }
            catch (RuntimeException e) { Log.w(TAG, title + " as a spy window: " + e + "; an ordinary strip instead"); spyOk = false; }
        }
        s.wm.addView(v, params(w, h, x, y, false, title));
        return v;
    }

    /**
     * The overlay window, added once per screen when the screens are set up, hidden: its view GONE, so the window has
     * no surface and draws nothing, and FLAG_NOT_TOUCHABLE. Idle it costs a window record and a few objects, no
     * buffer and no frame. A gesture only makes the view VISIBLE (one relayout gives it its surface), so the first
     * frames of a lift no longer wait for a window to be added (an addWindow round trip, a new input channel, a new
     * renderer) as they did when the window was added on touch-down.
     */
    private static void overlay(Screen s) {
        s.view.setVisibility(View.GONE);
        try { s.wm.addView(s.view, s.viewLp); s.viewAdded = true; }
        catch (RuntimeException e) { Log.w(TAG, "overlay on display " + s.display + " (added when first wanted): " + e); }
    }

    private static void show(Screen s) {
        if (s == null || s.shown) return;
        s.view.setVisibility(View.VISIBLE);
        if (!s.viewAdded) {
            try { s.wm.addView(s.view, s.viewLp); s.viewAdded = true; }
            catch (RuntimeException e) { Log.w(TAG, "overlay on display " + s.display + ": " + e); return; }
        }
        s.shown = true;
    }

    /** a screen's overlay has nothing to show: hidden again (GONE: its surface goes, the window stays for next time) */
    private static void idle(Screen s) {
        if (!s.shown || !s.view.idle() || s.g.state != EdgeGesture.IDLE) return;
        Screen o = other(s);
        if (o != null && o.g.state == EdgeGesture.CARRY) return;	// (kept ready for the card the other screen carries)
        s.view.setVisibility(View.GONE);
        s.shown = false;
    }

    private static void touchable(Screen s, boolean on) {
        int f = s.viewLp.flags;
        s.viewLp.flags = on ? f & ~WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE : f | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE;
        if (s.viewAdded && f != s.viewLp.flags) try { s.wm.updateViewLayout(s.view, s.viewLp); } catch (RuntimeException ignored) { }
    }

    /** the rest of this touch is ours: the game below gets a cancel (spy windows only; an ordinary strip has it all) */
    private static void pilfer(View strip) {
        if (!spyOk) return;
        try {
            Object root = View.class.getMethod("getViewRootImpl").invoke(strip);
            IBinder token = (IBinder) root.getClass().getMethod("getInputToken").invoke(root);
            InputManager im = app.getSystemService(InputManager.class);
            InputManager.class.getMethod("pilferPointers", IBinder.class).invoke(im, token);
        } catch (Exception e) { Log.w(TAG, "pilferPointers: " + e); }
    }

    // ---- touch on a strip ----------------------------------------------------------------------------------------------

    private static void stripTouch(Screen s, View strip, MotionEvent e) {
        EdgeGesture g = s.g;
        long t = e.getEventTime();
        int i = Math.max(0, e.findPointerIndex(s.firstPointer));
        float x = e.getRawX(i), y = e.getRawY(i);
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                s.firstPointer = e.getPointerId(0);
                if (!g.down(e.getRawX(0), e.getRawY(0), t) || g.state != EdgeGesture.ARMED) return;
                show(s);
                s.view.touch(x);
                pickUp(s);
                return;
            case MotionEvent.ACTION_POINTER_DOWN: {
                int k = e.getActionIndex();
                g.pointerDown(e.getRawX(k), e.getRawY(k), t);
                return;
            }
            case MotionEvent.ACTION_MOVE: {
                if (g.state == EdgeGesture.IDLE) return;
                int r = g.move(x, y, t);
                if (r == EdgeGesture.GRABBED) {
                    pilfer(strip);
                    if (s.heldTile == null) heldTiles(s, null, null);
                    s.view.lift(s.heldTile, s.heldIcon, g.x0, g.depth(g.y0));
                    // (the other screen's overlay is made ready now, while it would draw nothing: a throw then lands
                    // on a surface that exists, not one still being made)
                    show(other(s));
                } else if (r == EdgeGesture.LET_GO) s.view.release();
                else if (r == EdgeGesture.TRAY) { pilfer(strip); openTray(g.traySide, false); }
                if (g.state == EdgeGesture.CARRY) {
                    int heading = g.heading(t);
                    s.view.carry(x, y, g.lift(), heading);
                    Screen o = other(s);
                    if (o != null && (heading == EdgeGesture.THROW || heading == EdgeGesture.SWAP)) { show(o); o.view.glow(true); }
                    else if (o != null && o.shown) o.view.glow(false);
                } else if (g.state == EdgeGesture.ARMED)
                    s.view.pull(x, Math.max(0f, g.depth(y) - g.depth(g.y0)) / (EdgeGesture.GRAB * s.dp));
                return;
            }
            case MotionEvent.ACTION_UP:
                letGo(s, x, y, t);
                return;
            case MotionEvent.ACTION_CANCEL:
                g.cancel();
                s.view.cancelCarry();
                s.view.release();
                Screen o = other(s);
                if (o != null && o.shown) o.view.glow(false);
                return;
            default:
        }
    }

    /** a finger landed on the hinge strip: what is in front there, and its picture, fetched while the finger pulls */
    private static void pickUp(Screen s) {
        s.held = null; s.heldTile = null; s.heldIcon = null;
        final long asked = s.heldAsked = SystemClock.uptimeMillis();
        work.execute(() -> {
            Moves.App a = Moves.front(app, s.display);
            Bitmap snap = a != null ? snapshot(a) : null;
            Bitmap icon = a != null ? icon(a.pkg) : null;
            Core.ui.post(() -> {
                if (s.heldAsked != asked) return;
                s.held = a;
                if (a == null) {
                    // (the launcher is in front here: nothing to pick up; a pull already under way springs back)
                    if (s.g.state == EdgeGesture.CARRY) { s.g.cancel(); s.view.cancelCarry(); }
                    return;
                }
                heldTiles(s, a, snap);
                s.heldIcon.image = icon;
            });
        });
    }

    /** the card's tiles (filled in place when the picture comes after the lift) */
    private static void heldTiles(Screen s, Moves.App a, Bitmap snap) {
        if (s.heldTile == null) { s.heldTile = new Tile(a != null ? a.label : "", null, null); s.heldIcon = new Tile(a != null ? a.label : "", null, null); }
        else if (a != null) { s.heldTile.title = a.label; s.heldIcon.title = a.label; }
        if (snap != null) s.heldTile.image = snap;
        s.view.invalidate();
    }

    /** the task's last picture (the switcher's snapshot call), or null */
    private static Bitmap snapshot(Moves.App a) { return new Switcher.Task(a.taskId, a.display, a.label, a.pkg, 0, true).thumbnail(); }

    private static Bitmap icon(String pkg) {
        for (Apps.Entry e : Apps.list()) if (e.pkg.equals(pkg)) return e.icon((int) (GestureView.CHIP_ICON * 3));
        return null;
    }

    /** every finger up: what EdgeGesture decided, done */
    private static void letGo(Screen s, float x, float y, long t) {
        EdgeGesture g = s.g;
        boolean carried = g.state == EdgeGesture.CARRY;
        float va = g.vAway(t), vx = g.vSide(t), vy = g.hinge == EdgeGesture.HINGE_TOP ? va : -va;
        int r = g.up(x, y, t);
        Screen o = other(s);
        if (o != null && o.shown) o.view.glow(false);
        if (!carried) { s.view.release(); return; }
        Moves.App a = s.held;
        if (a == null) { s.view.cancelCarry(); return; }
        switch (r) {
            case EdgeGesture.THROW:
            case EdgeGesture.SWAP:
                if (o == null) { s.view.cancelCarry(); return; }
                float sc = s.view.cardScale(), fx = s.view.cardX() + (o.w - s.w) / 2f;
                s.view.throwOut(vx, vy);
                show(o);
                o.view.throwIn(s.heldTile, s.heldIcon, sc, fx);
                final Screen from = s, to = o;
                if (r == EdgeGesture.SWAP) {
                    // the other screen's app comes this way too: its card in through this screen's hinge once the
                    // carried one has left (one card a screen), as the pad's swap draws both
                    work.execute(() -> {
                        Tile[] oc = padTiles(Moves.front(app, to.display));
                        Moves.swap(app, top.display, bottom.display);
                        moved(from, to);
                        if (oc != null) Core.ui.post(() -> whenOut(from, () -> from.view.throwIn(oc[0], oc[1], sc, from.w / 2f), 0));
                    });
                }
                else work.execute(() -> {
                    if (!Moves.move(app, a, to.display)) fail(a.label + " can't move to the other screen");
                    moved(from, to);
                });
                Log.i(TAG, (r == EdgeGesture.SWAP ? "swap from " : a + " thrown from ") + from.display);
                return;
            case EdgeGesture.MINIMIZE:
                minimize(s, a, s.heldIcon);
                return;
            case EdgeGesture.TV:
                if (tv < 0) { s.view.cancelCarry(); return; }
                s.view.throwSide(vx < 0 ? -1 : 1, vx, vy);
                final int screen = tv;
                final Screen sent = s;
                work.execute(() -> {
                    if (!Moves.move(app, a, screen)) fail(a.label + " can't move to the TV");
                    moved(sent, null);
                });
                return;
            default:
                s.view.cancelCarry();
        }
    }

    // ---- minimize and the tray -----------------------------------------------------------------------------------------

    /** the app goes into the tray: the card shrinks into its chip (or away, when the tray is on the other screen) */
    private static void minimize(Screen s, Moves.App a, Tile icon) {
        tray.add(a.taskId, a.pkg, a.label, a.display, System.currentTimeMillis());
        Tile chip = chipTiles.get(a.taskId);
        String where = where(a.display);
        if (chip == null || !where.equals(chip.subtitle)) { chip = new Tile(a.label, where, null); chipTiles.put(a.taskId, chip); }
        if (icon != null && icon.image != null) chip.image = icon.image;
        Screen ts = trayScreen();
        chips();
        show(ts);
        ts.view.showTray(0);
        if (ts == s) s.view.minimize(); else s.view.vanish();
        if (!padTray) laterHide();
        work.execute(() -> Moves.minimize(app, a.display));
    }

    private static String where(int display) {
        return display == Display.DEFAULT_DISPLAY ? "Top screen" : display == tv ? "TV" : "Bottom screen";
    }

    /** the tray's chips from the model, into the tray screen's view (tiles kept per task: no per-frame allocation) */
    private static void chips() {
        for (Iterator<Integer> it = chipTiles.keySet().iterator(); it.hasNext(); ) if (tray.find(it.next()) == null) it.remove();
        int n = tray.size();
        for (int i = 0; i < Tray.MAX; i++) chipArray[i] = i < n ? chipTiles.get(tray.get(i).taskId) : null;
        Screen ts = trayScreen();
        if (ts != null) ts.view.chips(chipArray, n);
    }

    /** the tray comes out (side: -1/1 a side swipe's edge, 0 from below); pad: the pad's selection shows */
    private static void openTray(int side, boolean byPad) {
        Screen ts = trayScreen();
        if (ts == null) return;
        padTray = byPad;
        tray.open();
        chips();
        show(ts);
        touchable(ts, true);
        ts.view.showTray(side);
        ts.view.select(byPad ? tray.selectedIndex() : -1);
        if (!byPad) laterHide();
        // (the chips whose task is gone go: checked now, not polled)
        work.execute(() -> {
            int n = Moves.alive(app, alive);
            if (n >= 0) Core.ui.post(() -> { if (tray.prune(alive, n) > 0) { chips(); ts.view.select(padTray ? tray.selectedIndex() : -1); } });
        });
    }

    private static void hideTray() {
        Screen ts = trayScreen();
        Core.ui.removeCallbacks(hideLater);
        padTray = false;
        if (ts == null) return;
        ts.view.hideTray();
        touchable(ts, false);
    }

    private static final Runnable hideLater = Gestures::hideTray;
    private static void laterHide() { Core.ui.removeCallbacks(hideLater); Core.ui.postDelayed(hideLater, TRAY_IDLE_MS); }

    /** a chip back in front: on the screen it came from, or on the other one */
    private static void restore(Tray.Chip c, boolean otherScreen) {
        if (c == null) { hideTray(); return; }
        tray.remove(c.taskId);
        chips();
        hideTray();
        int d = c.display;
        if (otherScreen) {
            int o = EdgeGesture.otherDisplay(d, top != null ? top.display : -1, bottom != null ? bottom.display : -1);
            if (o >= 0) d = o;
        }
        if (dm.getDisplay(d) == null) d = Display.DEFAULT_DISPLAY;	// (its TV is gone: the top screen)
        final int to = d;
        work.execute(() -> { if (!Switcher.resume(app, c.taskId, to)) fail(c.label + " can't be brought back"); });
    }

    private static void close(Tray.Chip c) {
        if (c == null) return;
        tray.remove(c.taskId);
        chips();
        Screen ts = trayScreen();
        if (ts != null) ts.view.select(padTray ? tray.selectedIndex() : -1);
        if (tray.isEmpty()) hideTray();
        work.execute(() -> Switcher.close(c.taskId));
    }

    // (the tray's own touches: the overlay is touchable only while it shows)
    private static int touchChip = -1;
    private static float touchY0;

    private static boolean trayTouch(Screen s, MotionEvent e) {
        GestureView v = s.view;
        if (!v.trayShown()) return false;
        float y = e.getY();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                touchChip = v.chipAt(e.getX(), y);
                touchY0 = y;
                Core.ui.removeCallbacks(hideLater);
                return true;
            case MotionEvent.ACTION_UP: {
                int i = touchChip;
                touchChip = -1;
                if (i < 0 || i >= tray.size()) {
                    if (y < v.sheetTop()) hideTray(); else laterHide();
                    return true;
                }
                // (towards the hinge: up on the bottom screen, down on the top one)
                float toHinge = s.g.hinge == EdgeGesture.HINGE_TOP ? touchY0 - y : y - touchY0;
                Tray.Chip c = tray.get(i);
                if (toHinge > CHIP_DRAG * s.dp) restore(c, true);
                else if (toHinge < -CHIP_DRAG * s.dp) { close(c); if (!tray.isEmpty()) laterHide(); }
                else restore(c, false);
                return true;
            }
            case MotionEvent.ACTION_CANCEL:
                touchChip = -1;
                laterHide();
                return true;
            default:
                return true;
        }
    }

    // ---- the pad (ThorMenu's key handler) ------------------------------------------------------------------------------

    private static final BroadcastReceiver pad = new BroadcastReceiver() {
        @Override public void onReceive(Context c, Intent i) { chord(i.getStringExtra(EXTRA_DO)); }
    };

    private static void chord(String what) {
        if (what == null) return;
        if (THOR_CHORD.equals(what) || THOR_CHORD_END.equals(what)) return;
        if (top == null) return;
        Log.i(TAG, "chord " + what);
        switch (what) {
            case "minimize": padMove(-2); return;
            case "tray": openTray(0, true); return;
            case "tray_next": tray.next(); selectionShown(); return;
            case "tray_prev": tray.prev(); selectionShown(); return;
            case "tray_pick": case "tray_release": if (trayScreen().view.trayShown()) restore(tray.selection(), false); return;
            case "tray_close": close(tray.selection()); return;
            case "tray_cancel": hideTray(); return;
            case "up": if (bottom != null) padMove(top.display); return;
            case "down": if (bottom != null) padMove(bottom.display); return;
            case "swap":
                if (bottom == null) return;
                padSwap();
                return;
            case "tv":
                if (tv < 0) { Toast.makeText(app, "No TV connected", Toast.LENGTH_SHORT).show(); return; }
                padMove(tv);
                return;
            default:
                Log.w(TAG, "unknown chord " + what);
        }
    }

    private static void selectionShown() {
        Screen ts = trayScreen();
        if (ts != null && ts.view.trayShown()) ts.view.select(tray.selectedIndex());
    }

    /** r once the screen's thrown card has left it (checked a frame at a time, for a second at most) */
    private static void whenOut(final Screen s, final Runnable r, final int tries) {
        if (top != s && bottom != s) return;	// (the screens were set up again meanwhile)
        if (!s.view.leaving() || tries >= 60) { show(s); r.run(); return; }
        Core.ui.postDelayed(() -> whenOut(s, r, tries + 1), 16);
    }

    /** a pad move's beat (the card held, leaning, before it goes), in animator time: 0 with animations off */
    private static long padBeat() { return (long) (GestureView.PAD_BEAT_MS * Math.max(0f, Spring.durationScale)); }

    /**
     * Thor + Left: the two screens' apps swap, drawn as the touch swap's cards: both lift and lean to the hinge (both
     * screens glow), a beat later both leave through it, and each screen takes the other's card in, growing to fill it.
     */
    private static void padSwap() {
        final Screen t = top, b = bottom;
        work.execute(() -> {
            Moves.App ta = Moves.front(app, t.display), ba = Moves.front(app, b.display);
            Tile[] tc = padTiles(ta), bc = padTiles(ba);
            Core.ui.post(() -> {
                if (top != t || bottom != b) return;	// (the screens were set up again meanwhile)
                for (Screen s : new Screen[] { t, b }) { show(s); s.view.glow(true); }
                if (tc != null) t.view.padLift(tc[0], tc[1], EdgeGesture.SWAP);
                if (bc != null) b.view.padLift(bc[0], bc[1], EdgeGesture.SWAP);
                Core.ui.postDelayed(() -> {
                    final float ts = t.view.cardScale(), bs = b.view.cardScale();
                    for (Screen s : new Screen[] { t, b }) { s.view.glow(false); s.view.padThrow(); }
                    // (the apps swap as the cards go, as a touch swap's do: never under a card still held up)
                    work.execute(() -> { Moves.swap(app, t.display, b.display); moved(t, b); });
                    // (each card in on the other screen once its own has left: GestureView draws one card a screen)
                    Core.ui.postDelayed(() -> {
                        if (bc != null) t.view.throwIn(bc[0], bc[1], bs, t.w / 2f);
                        if (tc != null) b.view.throwIn(tc[0], tc[1], ts, b.w / 2f);
                    }, padBeat());
                }, padBeat());
            });
        });
    }

    /** (worker) an app's card and icon tiles for a pad move, its snapshot and icon fetched; null for no app */
    private static Tile[] padTiles(Moves.App a) {
        if (a == null) return null;
        Tile card = new Tile(a.label, null, null), ic = new Tile(a.label, null, null);
        card.image = snapshot(a);
        ic.image = icon(a.pkg);
        return new Tile[] { card, ic };
    }

    /**
     * A pad move: to (a display id) gets the app, -2 minimizes it. up/down take the other screen's app (the one away from
     * to), the others the focused one. The app's card is drawn as if it had been picked up, then thrown or minimized.
     */
    private static void padMove(int to) {
        final boolean toScreen = to >= 0 && to != tv;
        work.execute(() -> {
            Moves.App a;
            if (toScreen) a = Moves.front(app, to == top.display ? bottom.display : top.display);
            else a = Moves.focused(app);
            if (a == null) return;
            Bitmap snap = snapshot(a), icon = icon(a.pkg);
            Core.ui.post(() -> {
                if (top == null) return;	// (the screens went away meanwhile)
                Screen s = a.display == top.display ? top : bottom != null && a.display == bottom.display ? bottom : null;
                Screen d = to == top.display ? top : bottom != null && to == bottom.display ? bottom : null;
                Tile card = new Tile(a.label, null, null), ic = new Tile(a.label, null, null);
                card.image = snap; ic.image = icon;
                // the touch gesture's motion: the card lifts and leans where it goes (the other screen glows), then,
                // a beat later, goes as a release would send it
                int heading = to == -2 ? EdgeGesture.MINIMIZE : d != null ? EdgeGesture.THROW : EdgeGesture.TV;
                if (s != null) { show(s); s.view.padLift(card, ic, heading); }
                if (d != null) { show(d); d.view.glow(true); }
                Core.ui.postDelayed(() -> {
                    if (to == -2) { if (s != null) minimize(s, a, ic); return; }
                    // (the app moves as its card goes, as a touch throw's does: the other screen gets it under the card
                    // coming in, never before)
                    work.execute(() -> {
                        if (!Moves.move(app, a, to)) fail(a.label + " can't be moved");
                        moved(s, d);
                    });
                    if (d != null) d.view.glow(false);
                    if (s == null) return;
                    if (d == null) { s.view.throwSide(1, GestureView.PAD_FLING * s.dp, 0); return; }
                    float sc = s.view.cardScale(), fx = s.view.cardX() + (d.w - s.w) / 2f;
                    s.view.padThrow();
                    d.view.throwIn(card, ic, sc, fx);
                }, padBeat());
            });
        });
    }

    /**
     * (worker) the system has moved the task (or could not): the screens' cards stop waiting for it (GestureView
     * holds a thrown card's scrim and a card thrown in until then)
     */
    private static void moved(final Screen a, final Screen b) {
        Core.ui.post(() -> {
            for (Screen s : new Screen[] { a, b }) if (s != null && (s == top || s == bottom)) s.view.taskMoved();
        });
    }

    private static void fail(String why) {
        Log.w(TAG, why);
        Core.ui.post(() -> Toast.makeText(app, why, Toast.LENGTH_SHORT).show());
    }
}
