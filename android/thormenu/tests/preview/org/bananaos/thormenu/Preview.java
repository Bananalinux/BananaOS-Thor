package org.bananaos.thormenu;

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
            g.setColor(new Color(color, true));
            g.fillOval(l, t, s, s);
            g.setColor(new Color(0xFF1F1B13, true));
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

    static final String[] TABS = { "Mode", "Task", "Settings" };
    static final String STATS = "CPU 23% 48°C · GPU 61% · RAM 5.2/16 GB · Fan 40% · -6.8 W · 82%"; // (Menu.statsLine's form)
    static final String[][] TASKS = {
        { "Dolphin", "Playing · Top screen" }, { "RetroArch", "Top screen" }, { "Cocoon", "Bottom screen" },
        { "Chrome", "" }, { "Files", "" } };
    static final int[] TASK_COLORS = { 0xFFD2BCFD, 0xFFF0B7C5, 0xFFCDC2DB, 0xFFFFB4AB, 0xFFCBC4CF };

    @SuppressWarnings("unchecked")
    static List<Row>[] model() {
        List<Row>[] rows = new List[] { new ArrayList<Row>(), new ArrayList<Row>(), new ArrayList<Row>() };
        rows[0].add(Row.choice("screen", "Screens", Options.screenChoices(false), 0));
        rows[0].add(Row.slider("top", "Top screen brightness", 0.65f, 0.05f));
        rows[0].add(Row.slider("bottom", "Bottom screen brightness", 0.40f, 0.05f));
        rows[0].add(Row.slider("volume", "Volume", 0.5f, 1f / 15));
        rows[0].add(Row.action("record", "Screen recording", "Start"));
        for (String[] t : TASKS) rows[1].add(Row.action("task", t[0], t[1]));
        rows[1].add(Row.action("clean", "Clean memory", "Closes every app but the game"));
        List<Row> s = rows[2];
        Row perf = Row.choice("perf", "Performance mode", labels(Options.PERF), 2);
        perf.hint = "Dolphin";
        s.add(perf);
        s.add(Row.choice("fan", "Fan", labels(Options.FAN), 1));
        s.add(Row.choice("pad", "Handle style", labels(Options.PAD_STYLE), 0));
        s.add(Row.choice("triggers", "L2/R2 mode", labels(Options.TRIGGERS), 0));
        s.add(Row.choice("autolock", "Auto-lock (controller screen)", labels(Options.AUTO_LOCK), 1));
        s.add(Row.toggle("bypass", "Direct power supply", false));
        s.add(Row.toggle("haptics", "Vibration", true));
        s.add(Row.choice("leds", "Ambient LED", labels(Options.LEDS), 1));
        s.add(Row.choice("ledlevel", "LED brightness", new String[] { "Low", "Medium", "High" }, 1));
        s.add(Row.toggle("landscape", "Force landscape", false));
        s.add(Row.choice("rate", "Frame rate (top screen)", new String[] { "60 Hz", "90 Hz", "120 Hz" }, 2));
        s.add(Row.toggle("wifi", "Wi-Fi", true));
        s.add(Row.toggle("bt", "Bluetooth", true));
        s.add(Row.choice("usb", "USB", new String[] { "Charging only", "File transfer" }, 0));
        Row deep = Row.toggle("deepsleep", "Deep sleep", false);
        deep.hint = "Risky: messages and downloads wait until wake";
        s.add(deep);
        s.add(Row.action("clean", "Clean memory", ""));
        return rows;
    }

    static MenuView view(List<Row>[] rows, int tab, Drawable[] icons) {
        MenuView v = new MenuView(new Context(2f), new MenuView.Callbacks() {
            public void changed(Row r) {} public void action(Row r) {} public void footer(int i) {}
            public void tab(int i) {} public void close() {}
        }, Theme17.fallback());
        v.hostLayout(W, H);
        v.setModel(TABS, rows);
        v.setTab(tab);
        v.setIcons(icons);
        v.setStats(STATS);
        v.setTitle("Dolphin");
        return v;
    }

    static void key(MenuView v, int code, int times) {
        for (int i = 0; i < times; i++) v.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, code));
    }

    public static void main(String[] a) throws Exception {
        if (a.length > 0 && a[0].equals("render")) render(a[1]);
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
        shot(out, "settings-end", 2, null, KeyEvent.KEYCODE_DPAD_DOWN, 14, 1000);
        shot(out, "footer", 0, null, KeyEvent.KEYCODE_DPAD_DOWN, 6, 1000);
        // and one mid-move: the highlight 60 ms into a focus move (spatial fast), shape morphing and color fading
        shot(out, "focus-move", 0, null, KeyEvent.KEYCODE_DPAD_DOWN, 2, 60);
    }

    static void shot(String dir, String name, int tab, Drawable[] icons, int code, int presses, long after) throws Exception {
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
        SystemClock.now += after;
        g.setColor(new Color(0xFF203040, true)); // (where the game would show through the 96% backdrop)
        g.fillRect(0, 0, W, H);
        v.hostDraw(new Canvas(g));
        g.dispose();
        File f = new File(dir, "thormenu17-" + name + ".png");
        javax.imageio.ImageIO.write(img, "png", f);
        System.out.println(f);
    }

    /**
     * onDraw allocates nothing, even while every spring is moving. control: the same with Java2D's text measuring
     * on (it allocates), to show the check does see allocations.
     */
    static void alloc(boolean control) {
        Paint.realMetrics = control;
        Drawable icon = new Drawable() { @Override public void draw(Canvas c) { } };
        Drawable[] icons = { icon, icon, icon, icon, icon, icon };
        List<Row>[] rows = model();
        SystemClock.now = 1_000_000;
        MenuView v = view(rows, 1, icons);
        Canvas counting = new Canvas(null);
        com.sun.management.ThreadMXBean mx = (com.sun.management.ThreadMXBean) ManagementFactory.getThreadMXBean();
        long id = Thread.currentThread().getId();
        // warm up (class loading, the first frame) and the cost of asking
        for (int i = 0; i < 50; i++) { SystemClock.now += 8; v.hostDraw(counting); }
        long b0 = mx.getThreadAllocatedBytes(id);
        long b1 = mx.getThreadAllocatedBytes(id);
        long probe = b1 - b0;

        int frames = 0, animated = 0, worst = 0;
        long total = 0;
        int[] codes = { KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_BUTTON_R1, KeyEvent.KEYCODE_DPAD_DOWN,
            KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_BUTTON_L1, KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_DPAD_DOWN };
        for (int code : codes) {
            key(v, code, 1); // (a key: outside the measured frames, as on the device)
            for (int f = 0; f < 40; f++) { // 40 frames at 120 Hz, the springs moving through most of them
                SystemClock.now += 8;
                int before = v.animationFrames;
                long s = mx.getThreadAllocatedBytes(id);
                v.hostDraw(counting);
                long e = mx.getThreadAllocatedBytes(id);
                long d = Math.max(0, e - s - probe);
                total += d;
                worst = (int) Math.max(worst, d);
                frames++;
                if (v.animationFrames > before) animated++;
            }
        }
        // settled: no more frames are asked for
        int before = v.animationFrames;
        SystemClock.now += 2000;
        v.hostDraw(counting);
        boolean stops = v.animationFrames == before;
        System.out.println("onDraw: " + frames + " frames (" + animated + " mid-animation), " + counting.calls + " draw calls, "
            + total + " bytes allocated (worst frame " + worst + "), stops asking for frames once settled: " + stops);
        if (control) {
            if (total == 0) { System.out.println("FAIL: the control saw no allocation: the check is blind"); System.exit(1); }
            System.out.println("(control: allocations are seen when there are some)");
            return;
        }
        if (total != 0 || animated == 0 || !stops) { System.out.println("FAIL: allocation check"); System.exit(1); }
    }
}
