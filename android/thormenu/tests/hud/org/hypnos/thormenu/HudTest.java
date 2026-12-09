package org.hypnos.thormenu;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;

import java.awt.Color;
import java.awt.GradientPaint;
import java.awt.Graphics2D;
import java.awt.RenderingHints;
import java.awt.image.BufferedImage;
import java.io.File;
import java.lang.management.ManagementFactory;

/**
 * The in-game strip on a PC (docs/gaming-lineage/hud.md): HudModel's rules and HudView's drawing, through the Java2D
 * stand-ins in tests/hud/shim (never packaged). Run by tests/hud-test.sh.
 *   checks          what each mode shows, the frame rate hidden without a source or once stale, the text of every
 *                   field at its edges, format() telling a change from none, when the strip is on screen, the
 *                   temperature read from hwd's STATS, the clock's arithmetic.
 *   alloc           a tick (HudModel.format) and a frame (HudView.onDraw) allocate 0 bytes, over an hour of ticks in
 *                   each mode with every value changing; a strip whose text did not change is not redrawn; Off draws
 *                   nothing. Run with -Xint.
 *   control         the same with an allocating text measure: the count sees allocations.
 *   render <dir>    overlay-r3-*.png: the strip in the corner of a made-up game frame at the top screen's size
 *                   (1920x1080, density 2), and a sheet of its states enlarged.
 * Host renders with made-up values and a made-up picture: not device screenshots.
 */
public final class HudTest {
    static final float DP = 2f;
    static final int W = 1920, H = 1080;
    static int run, failed;

    static void check(boolean ok, String what) {
        run++;
        if (!ok) { failed++; System.out.println("FAIL " + what); }
    }

    static String shown(HudModel m) {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < HudModel.FIELDS; i++) if (m.len[i] > 0) b.append(b.length() > 0 ? " | " : "").append(m.field(i));
        return b.toString();
    }

    static HudModel full() {
        HudModel m = new HudModel();
        m.mode(HudModel.FULL);
        m.fps(59.6f, 1000);
        m.temp(47);
        m.battery(82, false);
        m.time(14, 5, true);
        return m;
    }

    static void checks() {
        HudModel m = full();
        check(m.format(1000) && shown(m).equals("60 FPS | 47°C | 82% | 14:05"), "Full: frame rate, temperature, battery, time (" + shown(m) + ")");
        check(!m.format(1500), "nothing changed: no redraw");
        m.fps(59.4f, 2000);
        check(m.format(2000) && m.field(HudModel.FPS).equals("59 FPS"), "a new frame rate: a redraw");
        m.fps(59.3f, 2500);
        check(!m.format(2500), "the same whole number again: no redraw");
        check(m.format(2500 + HudModel.STALE_MS + 1) && shown(m).equals("47°C | 82% | 14:05"), "no report for a while: the frame rate goes");
        m.fps(120f, 9000);
        check(m.format(9000) && m.field(HudModel.FPS).equals("120 FPS"), "and comes back with the next report");
        m.noFps();
        check(m.format(9001) && m.len[HudModel.FPS] == 0 && m.fields() == 3, "no source: the field is hidden, the rest stays");
        m.temp(HudModel.UNKNOWN);
        check(m.format(9002) && shown(m).equals("82% | 14:05"), "no temperature: hidden too");
        m.mode(HudModel.BASIC);
        m.fps(60, 9003);
        m.temp(50);
        check(!m.format(9003) && shown(m).equals("82% | 14:05"), "Battery and time: only those two, whatever else is known");
        m.mode(HudModel.OFF);
        check(m.format(9004) && m.fields() == 0, "Off: nothing");
        m.mode(7);
        check(m.mode() == HudModel.OFF && HudModel.clamp(-1) == HudModel.OFF && HudModel.clamp(2) == HudModel.FULL, "a mode out of range is Off");

        // the fields at their edges
        HudModel e = new HudModel();
        e.mode(HudModel.FULL);
        e.fps(0f, 0); e.temp(-5); e.battery(0, false); e.time(0, 0, true);
        e.format(0);
        check(shown(e).equals("0 FPS | -5°C | 0% | 00:00") && e.low, "zeros, a negative temperature, midnight (" + shown(e) + ")");
        e.fps(1234.5f, 0); e.temp(105); e.battery(100, true); e.time(23, 59, true);
        e.format(0);
        check(shown(e).equals("999 FPS | 105°C | 100% | 23:59") && !e.low && e.charging, "the largest values (" + shown(e) + ")");
        e.time(0, 7, false); e.format(0);
        check(e.field(HudModel.TIME).equals("12:07"), "12-hour time: midnight is 12");
        e.time(13, 30, false); e.format(0);
        check(e.field(HudModel.TIME).equals("1:30"), "12-hour time: no leading zero");
        e.time(9, 5, true); e.format(0);
        check(e.field(HudModel.TIME).equals("09:05"), "24-hour time: a leading zero");
        e.battery(15, false); e.format(0);
        check(e.low, "15 % and not charging: low");
        e.battery(15, true);
        check(e.format(0) && !e.low, "charging: not low, and the change is a redraw");
        e.battery(16, false); e.format(0);
        check(!e.low, "16 %: not low");
        HudModel none = new HudModel();
        none.mode(HudModel.FULL);
        check(none.fields() == 0 && (none.format(0) || true) && none.fields() == 0, "nothing known yet: nothing drawn");
        check(e.text.length >= "999 FPS-99°C100%12:00".length() + 4, "the buffer holds the longest text");

        // Full shown: the frame rate's and temperature's places are kept until they come (the strip grows once, not
        // once per field), or until the wait is over
        HudModel r = new HudModel();
        r.mode(HudModel.FULL);
        r.battery(82, false); r.time(14, 5, true);
        r.expect(HudModel.FPS, 2000); r.expect(HudModel.TEMP, 2000);
        check(r.format(0) && r.fields() == 4 && r.reserved[HudModel.FPS] && r.reserved[HudModel.TEMP] && r.len[HudModel.FPS] == 0,
                "Full, nothing read yet: four places, two kept empty (" + r.fields() + ")");
        r.fps(60, 400);
        check(r.format(500) && r.fields() == 4 && !r.reserved[HudModel.FPS] && r.reserved[HudModel.TEMP], "the frame rate comes into its place");
        check(r.format(2000) && r.fields() == 3 && !r.reserved[HudModel.TEMP], "no temperature by the time: its place goes");
        r.mode(HudModel.BASIC);
        r.expect(HudModel.FPS, 9000); r.expect(HudModel.TEMP, 9000);
        r.format(2100);
        check(!r.reserved[HudModel.FPS] && !r.reserved[HudModel.TEMP], "Battery and time keeps no place for them");

        // when it is on screen, and what each mode asks for
        check(!HudModel.visible(HudModel.OFF, true, true), "Off is never on screen");
        check(HudModel.visible(HudModel.BASIC, true, true) && HudModel.visible(HudModel.FULL, true, true), "a mode, a game on top, the screen lit: shown");
        check(!HudModel.visible(HudModel.FULL, false, true), "no game on the top screen: hidden");
        check(!HudModel.visible(HudModel.FULL, true, false), "the screen off: hidden");
        check(HudModel.wantsFps(HudModel.FULL) && !HudModel.wantsFps(HudModel.BASIC) && !HudModel.wantsFps(HudModel.OFF), "only Full asks for the frame rate");
        check(HudModel.wantsTemp(HudModel.FULL) && !HudModel.wantsTemp(HudModel.BASIC), "only Full asks hwd for the temperature");
        check(HudModel.LABELS.length == 3 && HudModel.LABELS[HudModel.BASIC].equals("Battery and time"), "the row's three choices");
        check(HudModel.TICK_MS >= 1000, "at most one tick a second");

        // hwd's STATS
        check(HudModel.tempOf("cpu=12 cpu_mhz=2016 cpu_c=47 gpu_c=45 gpu=30 battery=82") == 47, "the CPU's temperature");
        check(HudModel.tempOf("cpu_c=47 gpu_c=52") == 52, "the hotter of CPU and GPU");
        check(HudModel.tempOf("gpu_c=44") == 44 && HudModel.tempOf("cpu_c=61.7 fan_pct=40") == 61, "one of the two; a fraction dropped");
        check(HudModel.tempOf("cpu=12 battery=82") == HudModel.UNKNOWN && HudModel.tempOf(null) == HudModel.UNKNOWN && HudModel.tempOf("") == HudModel.UNKNOWN, "none given: unknown");
        check(HudModel.tempOf("xcpu_c=99 cpu_c=40") == 40, "a key is matched whole");
        check(HudModel.tempOf("cpu_c=47000") == HudModel.UNKNOWN && HudModel.tempOf("cpu_c=") == HudModel.UNKNOWN, "millidegrees or nothing: not a temperature");
        check(HudModel.tempOf("cpu_c=-3") == -3, "below zero");

        // the clock
        check(HudModel.minuteOfDay(0, 0) == 0 && HudModel.minuteOfDay(86_399_999L, 0) == 1439, "the day's first and last minute");
        check(HudModel.minuteOfDay(0, 3_600_000) == 60 && HudModel.minuteOfDay(0, -3_600_000) == 1380, "east and west of UTC");
        check(HudModel.minuteOfDay(1_780_000_000_000L, 19_800_000) == (int) (((1_780_000_000_000L + 19_800_000) / 60_000) % 1440), "a half-hour zone");

        // the view: drawn only with something to show, and its pill fits the window at the longest text
        HudModel big = new HudModel();
        big.mode(HudModel.FULL);
        big.fps(999, 0); big.temp(-99); big.battery(100, true); big.time(23, 59, true);
        big.format(0);
        HudView v = view(big);
        BufferedImage img = new BufferedImage(Math.round(HudView.WINDOW_W * DP), Math.round(HudView.WINDOW_H * DP), BufferedImage.TYPE_INT_ARGB);
        Graphics2D g = img.createGraphics();
        v.hostDraw(new Canvas(g));
        g.dispose();
        check((img.getRGB(2, img.getHeight() / 2) >>> 24) == 0, "the longest text's pill leaves the window's left edge clear");
        check((img.getRGB(img.getWidth() - 20, img.getHeight() / 2) >>> 24) != 0, "the pill is at the window's right");
        Canvas count = new Canvas(null);
        HudModel off = new HudModel();
        view(off).hostDraw(count);
        check(count.calls == 0, "Off draws nothing");
        System.out.println("Hud: " + run + " checks, " + failed + " failed");
        if (failed != 0) System.exit(1);
    }

    static HudView view(HudModel m) {
        HudView v = new HudView(new Context(), m, Theme17.fallback(), DP);
        v.hostLayout(Math.round(HudView.WINDOW_W * DP), Math.round(HudView.WINDOW_H * DP));
        return v;
    }

    // ---- allocation: a tick and a frame -------------------------------------------------------------------------------
    static void alloc(boolean control) {
        com.sun.management.ThreadMXBean mx = (com.sun.management.ThreadMXBean) ManagementFactory.getThreadMXBean();
        long id = Thread.currentThread().getId();
        Canvas none = new Canvas(null);
        long bytes = 0, ticks = 0, draws = 0;
        for (int pass = 0; pass < 2; pass++) {              // (the first pass warms up: classes loaded)
            Paint.realMetrics = pass == 1 && control;
            bytes = 0; ticks = 0; draws = 0;
            for (int mode = HudModel.OFF; mode <= HudModel.FULL; mode++) {
                HudModel m = new HudModel();
                m.mode(mode);
                HudView v = view(m);
                for (int s = 0; s < 3600; s++) {
                    // as Hud's tick: the values as they come, format, a redraw only on a change
                    long now = s * 1000L;
                    long a = mx.getThreadAllocatedBytes(id);
                    if (s % 7 != 3) m.fps(30 + (s * 37 % 900) / 10f, now);      // (some seconds without a report)
                    if (s % 3 == 0) m.temp(40 + s % 45);
                    if (s % 60 == 0) m.battery(100 - s / 36, s % 600 < 60);
                    m.time(s / 3600 + 13, s / 60 % 60, s % 2 == 0 || mode == HudModel.FULL);
                    boolean changed = m.format(now);
                    if (changed) v.hostDraw(none);
                    long b = mx.getThreadAllocatedBytes(id), probe = mx.getThreadAllocatedBytes(id) - b;
                    bytes += Math.max(0, b - a - probe);
                    ticks++;
                    if (changed) draws++;
                }
            }
        }
        Paint.realMetrics = true;
        System.out.println("Hud: " + ticks + " ticks (HudModel.format), " + draws + " redraws (HudView.onDraw), " + bytes + " bytes allocated");
        if (control) {
            if (bytes == 0) { System.out.println("FAIL: the control saw no allocation: the check is blind"); System.exit(1); }
            System.out.println("(control: allocations are seen when there are some)");
            return;
        }
        // Battery and time changes once a minute (and with the percent): it must not be redrawn every second
        HudModel basic = new HudModel();
        basic.mode(HudModel.BASIC);
        basic.battery(80, false);
        int redraws = 0;
        for (int s = 0; s < 600; s++) { basic.time(10, s / 60, true); if (basic.format(s * 1000L)) redraws++; }
        System.out.println("Hud: Battery and time over 10 minutes: " + redraws + " redraws");
        if (bytes != 0 || draws < 3600 || draws > 2 * 3600 || redraws != 10) { System.out.println("FAIL: hud allocation check"); System.exit(1); }
    }

    // ---- renders ------------------------------------------------------------------------------------------------------
    /** a made-up game frame: a sky, hills, a sun (drawn here; no game's picture is used) */
    static BufferedImage scene() {
        BufferedImage img = new BufferedImage(W, H, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        g.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
        g.setPaint(new GradientPaint(0, 0, new Color(0x2B1B5A), 0, H, new Color(0xF0A070)));
        g.fillRect(0, 0, W, H);
        g.setColor(new Color(0xFFE2A8));
        g.fillOval(1280, 300, 300, 300);
        Color[] hills = { new Color(0x6B4A8C), new Color(0x4A3470), new Color(0x2C2050), new Color(0x171030) };
        for (int k = 0; k < hills.length; k++) {
            g.setColor(hills[k]);
            java.awt.Polygon p = new java.awt.Polygon();
            p.addPoint(0, H);
            for (int x = 0; x <= W; x += 16)
                p.addPoint(x, (int) (560 + k * 110 + 70 * Math.sin(x / (230.0 - k * 30) + k * 1.7) + 30 * Math.sin(x / 61.0 + k)));
            p.addPoint(W, H);
            g.fillPolygon(p);
        }
        g.setColor(new Color(0xFFFFFF));
        for (int i = 0; i < 70; i++) g.fillRect((i * 7919) % W, (i * 104729) % 380, 3, 3);
        g.dispose();
        return img;
    }

    static void strip(Graphics2D g, HudModel m, int x, int y) {
        HudView v = view(m);
        Graphics2D s = (Graphics2D) g.create();
        s.translate(x, y);
        v.hostDraw(new Canvas(s));
        s.dispose();
    }

    static void save(BufferedImage img, String dir, String name) throws Exception {
        File f = new File(dir, "overlay-r3-" + name + ".png");
        f.getParentFile().mkdirs();
        javax.imageio.ImageIO.write(img, "png", f);
        System.out.println(f);
    }

    static void render(String dir) throws Exception {
        int ww = Math.round(HudView.WINDOW_W * DP), wh = Math.round(HudView.WINDOW_H * DP), mg = Math.round(HudView.MARGIN * DP);
        HudModel full = full();
        full.format(1000);
        HudModel basic = full();
        basic.mode(HudModel.BASIC);
        basic.format(1000);
        HudModel nofps = full();
        nofps.noFps();
        nofps.format(1000);
        HudModel low = full();
        low.fps(118.7f, 1000); low.temp(71); low.battery(12, false); low.time(23, 48, true);
        low.format(1000);
        HudModel charging = full();
        charging.fps(30.2f, 1000); charging.battery(64, true); charging.time(9, 5, false);
        charging.format(1000);
        String[] names = { "full", "basic", "full-no-fps" };
        HudModel[] ms = { full, basic, nofps };
        for (int i = 0; i < ms.length; i++) {
            BufferedImage img = scene();
            Graphics2D g = img.createGraphics();
            strip(g, ms[i], W - mg - ww, mg);
            g.dispose();
            save(img, dir, names[i]);
        }
        // the states, enlarged three times over a cut of the scene
        HudModel[] all = { full, nofps, basic, low, charging };
        int rowH = wh + 2 * mg;
        BufferedImage small = new BufferedImage(ww + 2 * mg, rowH * all.length, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = small.createGraphics();
        g.drawImage(scene().getSubimage(W - small.getWidth(), 0, small.getWidth(), small.getHeight()), 0, 0, null);
        for (int i = 0; i < all.length; i++) strip(g, all[i], mg, mg + i * rowH);
        g.dispose();
        BufferedImage sheet = new BufferedImage(small.getWidth() * 3, small.getHeight() * 3, BufferedImage.TYPE_INT_RGB);
        g = sheet.createGraphics();
        g.setRenderingHint(RenderingHints.KEY_INTERPOLATION, RenderingHints.VALUE_INTERPOLATION_BICUBIC);
        g.drawImage(small, 0, 0, sheet.getWidth(), sheet.getHeight(), null);
        g.dispose();
        save(sheet, dir, "states");
    }

    public static void main(String[] a) throws Exception {
        String mode = a.length > 0 ? a[0] : "checks";
        if (mode.equals("checks")) checks();
        else if (mode.equals("render")) render(a[1]);
        else alloc(mode.equals("control"));
    }
}
