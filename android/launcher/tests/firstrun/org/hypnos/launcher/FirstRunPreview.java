package org.hypnos.launcher;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.os.SystemClock;
import android.view.KeyEvent;
import android.view.MotionEvent;

import java.awt.Graphics2D;
import java.awt.image.BufferedImage;
import java.io.File;
import java.lang.management.ManagementFactory;
import java.util.ArrayList;
import java.util.List;

/**
 * The first run's pages (FirstRunView over FirstRun) on a PC, through the same Java2D stand-ins as Preview
 * (tests/preview/shim, never packaged). It lives in tests/firstrun and uses nothing of Preview: preview.sh compiles
 * tests/preview whole, and the two can change apart. docs/gaming-lineage/firstrun.md.
 *   checks           the view driven with the pad and by touch: the pages in order, Skip (Y and its button) on every
 *                    page, B and the Back hint, a row tapped, the list scrolled to keep the focus in view.
 *   alloc            onDraw allocates 0 bytes per frame through every page, its slide, the focus and its squeeze, a
 *                    scroll and a busy row; and asks for no frame once settled. Run with -Xint.
 *   control          the same with an allocating text measure: the count sees allocations.
 *   contrast         the pages' text on their surfaces, 4.5:1 or more in two palettes.
 *   render <dir>     firstrun-r3-*.png: each page at the top screen's size (1920x1080, density 2), and the states
 *                    worth seeing (Wi-Fi connected, the erase question, formatting).
 *   film <dir>       the pages walked through at 60 fps, numbered PNGs (frame-NNNN.png).
 * Host renders of the real onDraw with made-up networks and a made-up card: not device screenshots.
 */
public final class FirstRunPreview {
    /** the top screen: 1920x1080 at density 2 */
    static final int W = 1920, H = 1080;
    static final float DP = 2f;
    /** a dark scheme from a blue seed, in android.R.color.system_*_dark's order (the shim's ids), as tests/preview's */
    static final int[] BLUE = {
        0xFF9ECAFF, 0xFF003258, 0xFF00497D, 0xFFD1E4FF, 0xFFBBC7DB, 0xFF3B4858, 0xFFD7E3F7, 0xFFD6BEE4, 0xFF523F5F,
        0xFFF2DAFF, 0xFF101418, 0xFF101418, 0xFF0B0E13, 0xFF191C20, 0xFF1D2024, 0xFF272A2F, 0xFF32353A, 0xFFE1E2E8,
        0xFFC3C7CF, 0xFF8D9199, 0xFF43474E, 0xFFFFB4AB, 0xFF000000 };

    static Tokens tokens(int[] palette) {
        Context c = new Context();
        c.palette = palette;	// (null: Tokens.from falls back to the HypnOS violet, as the host renders do)
        return Tokens.from(c);
    }
    static final long FRAME60 = 1_000_000_000L / 60;
    static final Canvas NONE = new Canvas(null, W, H);
    static int run, failed;

    static void check(boolean ok, String what) {
        run++;
        if (!ok) { failed++; System.out.println("FAIL " + what); }
    }

    /** a Host that answers at once, as a Thor with the helper would after a moment */
    static final class Fake implements FirstRun.Host {
        FirstRun m;
        final List<String> calls = new ArrayList<>();
        boolean wifiOn;
        String joined = "";
        @Override public void setLocale(String tag) { calls.add("locale " + tag); }
        @Override public void localeSettings() { }
        @Override public void setWifi(boolean on) { wifiOn = on; if (!on) joined = ""; m.wifi(on, joined); if (on) nets(); }
        @Override public void connect(String ssid) { calls.add("connect " + ssid); }
        @Override public void wifiPanel() { calls.add("panel"); }
        @Override public void setTimeZone(String id) { calls.add("zone " + id); }
        @Override public void dateSettings() { }
        @Override public void setAutoTime(boolean on) { }
        @Override public void useCard() { calls.add("useCard"); m.card(FirstRun.CARD_READY, "SD card", "128 GB", "SD card > roms", true); }
        @Override public void formatCard() { calls.add("format"); }
        @Override public void guide() { calls.add("guide"); }
        @Override public void finish() { calls.add("finish"); }
        @Override public void page(int page) { }
        void nets() {
            m.networks(new String[] { "Bananenrepublik", "Canopy 5G", "Cafe Mango (guests)", "Peel-Net", "Starfruit", "printer-setup" },
                new String[] { "sae", "psk", "open", "psk", "psk", "open" }, new int[] { 4, 4, 3, 2, 2, 1 });
        }
    }

    static final class Scene {
        final Fake host = new Fake();
        final FirstRun m;
        final FirstRunView v;
        Scene(Tokens tk) { this(tk, 0); }
        Scene(Tokens tk, int page) {
            m = new FirstRun(host, page);
            host.m = m;
            String[] tags = { "ca-ES", "cs-CZ", "da-DK", "de-DE", "en-AU", "en-GB", "en-US", "es-ES", "es-US", "fr-CA", "fr-FR", "it-IT",
                "nl-NL", "nb-NO", "pl-PL", "pt-BR", "pt-PT", "fi-FI", "sv-SE", "tr-TR", "el-GR", "ru-RU", "uk-UA", "ja-JP", "ko-KR", "zh-CN" };
            String[] names = new String[tags.length];
            for (int i = 0; i < tags.length; i++) {
                java.util.Locale l = java.util.Locale.forLanguageTag(tags[i]);
                String n = l.getDisplayName(l);
                names[i] = n.substring(0, 1).toUpperCase(l) + n.substring(1);
            }
            m.locales(tags, names, "en-US");
            long now = 1_780_000_000_000L;
            List<String> ids = new ArrayList<>();
            for (String id : java.util.TimeZone.getAvailableIDs()) if (FirstRun.zoneListed(id)) ids.add(id);
            ids.sort((x, y) -> {
                int a = java.util.TimeZone.getTimeZone(x).getOffset(now), b = java.util.TimeZone.getTimeZone(y).getOffset(now);
                return a != b ? Integer.compare(a, b) : x.substring(x.lastIndexOf('/') + 1).compareTo(y.substring(y.lastIndexOf('/') + 1));
            });
            String[] z = ids.toArray(new String[0]), zl = new String[z.length];
            for (int i = 0; i < z.length; i++) zl[i] = FirstRun.zoneLabel(z[i], java.util.TimeZone.getTimeZone(z[i]).getOffset(now) / 60000);
            m.zones(z, zl, "Europe/Berlin");
            m.autoTime(true);
            m.wifi(false, "");
            m.card(FirstRun.CARD_PLAIN, "SD card", "128 GB", "", true);
            m.guideAvailable(true);
            v = new FirstRunView(new Context(), tk, DP, m);
            v.hostLayout(W, H);
            v.changed();
        }
        void key(int code) { v.onKeyDown(code, new KeyEvent(KeyEvent.ACTION_DOWN, code)); }
        void tap(float x, float y) {
            v.onTouchEvent(new MotionEvent(MotionEvent.ACTION_DOWN, x, y));
            v.onTouchEvent(new MotionEvent(MotionEvent.ACTION_UP, x, y));
        }
        void frame(Canvas c) { SystemClock.now += FRAME60; v.hostDraw(c); }
        void settle() {
            for (int i = 0; i < 900; i++) { frame(NONE); if (v.settled()) return; }
            throw new IllegalStateException("the first run's view never settles");
        }
    }

    // ---- checks -------------------------------------------------------------------------------------------------------
    static void checks() {
        Scene s = new Scene(tokens(null));
        s.settle();
        check(s.m.page() == 0 && s.v.settled(), "the language page, at rest");
        // the pad: down past the fold scrolls; the focus stays in view (drawn frames settle)
        for (int i = 0; i < 12; i++) s.key(KeyEvent.KEYCODE_DPAD_DOWN);
        check(s.m.focus() == 18, "down twelve rows from the current language");
        check(!s.v.settled(), "moving asks for frames");
        s.settle();
        s.key(KeyEvent.KEYCODE_BUTTON_R1);
        check(s.m.focus() == Math.min(25, 18 + s.v.screenful()), "R1 a screenful down");
        for (int i = 0; i < 8; i++) s.key(KeyEvent.KEYCODE_BUTTON_L1);
        check(s.m.focus() == 0, "L1 back to the top");
        // A squeezes the pill on its spring, in and back out: never a step to the squeezed size
        {
            Scene p = new Scene(tokens(null), FirstRun.WIFI);
            p.settle();
            p.key(KeyEvent.KEYCODE_BUTTON_A);
            float step = 0, was = p.v.pressShown(), deepest = 0;
            for (int i = 0; i < 40; i++) {
                p.frame(NONE);
                step = Math.max(step, Math.abs(p.v.pressShown() - was));
                was = p.v.pressShown();
                deepest = Math.max(deepest, was);
            }
            check(deepest > 0.6f && step < 0.5f && Math.abs(was) < 0.01f,
                "A squeezes the pill on a spring (" + step + " a frame at most, " + deepest + " deep) and lets it go");
        }
        // a row that says something else ("Open" to "Connecting", the erase asked) fades through, never cut in a frame;
        // the focus pill takes the error tone on a spring
        {
            Scene q = new Scene(tokens(null), FirstRun.STORAGE);
            q.m.card(FirstRun.CARD_UNREADABLE, "SD card", "64 GB", "", true);
            q.v.changed();
            q.settle();
            q.key(KeyEvent.KEYCODE_DPAD_UP);
            q.frame(NONE); q.frame(NONE);	// (the first frame after a rest has no time yet)
            float tone = q.v.dangerShown();
            q.settle();
            check(tone > 0.01f && tone < 0.6f && q.v.dangerShown() > 0.99f, "the focus onto the erase row: the pill's error tone comes on a spring ("
                + tone + " a frame in)");
            q.key(KeyEvent.KEYCODE_BUTTON_A);
            int mid = 0;
            for (int i = 0; i < 40; i++) { q.frame(NONE); float w = q.v.swapShown(); if (w > 0.02f && w < 0.98f) mid++; }
            check(q.m.row(0).label.startsWith("Press A again") && mid >= 5, "the erase asked: its words fade through (" + mid + " frames between)");
            q.settle();
            check(q.v.swapShown() == 1f, "... and settle");
        }
        // a key while the pill is moving: it goes on from where it is at the speed it has (never a stop for a frame)
        {
            Scene q = new Scene(tokens(null));
            q.settle();
            q.key(KeyEvent.KEYCODE_DPAD_DOWN);
            float y0 = q.v.pillDrawnY;
            for (int i = 0; i < 3; i++) q.frame(NONE);
            float y1 = q.v.pillDrawnY;
            q.frame(NONE);
            float v1 = q.v.pillDrawnY - y1;
            q.key(KeyEvent.KEYCODE_DPAD_DOWN);
            q.frame(NONE);
            float v2 = q.v.pillDrawnY - (y1 + v1);
            check(y1 > y0 && v1 > 0 && v2 >= v1 * 0.9f, "a second key mid-move: the pill keeps its speed (" + v1 + " then " + v2 + " px a frame)");
        }
        // a page change crossfades: every frame shows the page going or the one coming (never neither)
        float least = 1f;
        s.key(KeyEvent.KEYCODE_BUTTON_Y);
        for (int i = 0; i < 40; i++) { s.frame(NONE); least = Math.min(least, s.v.pageShown()); }
        check(least > 0.5f, "a page change: never a frame without a page (" + least + " at least)");
        check(s.m.page() == FirstRun.WIFI && s.host.calls.isEmpty(), "Y skips the page and sets nothing");
        {
            // Y and B quickly (a page change overtaken by the next): each page fades from how it is drawn, never popping
            // to full or to nothing; no worse a frame than a page change on its own
            s.settle();
            float alone = 0, worst = 0;
            for (int late = 0; late <= 24; late += 3) {
                int[] seq = late == 0 ? new int[] { KeyEvent.KEYCODE_BUTTON_B } : new int[] { KeyEvent.KEYCODE_BUTTON_Y, KeyEvent.KEYCODE_BUTTON_B };
                float a0 = s.v.pageOf(FirstRun.LANGUAGE), w0 = s.v.pageOf(FirstRun.WIFI), most = 0;
                for (int k = 0; k < seq.length; k++) {
                    s.key(seq[k]);
                    for (int f = 0; f < (k == seq.length - 1 ? 60 : late); f++) {
                        s.frame(NONE);
                        float a = s.v.pageOf(FirstRun.LANGUAGE), w = s.v.pageOf(FirstRun.WIFI);
                        most = Math.max(most, Math.max(Math.abs(a - a0), Math.abs(w - w0)));
                        a0 = a; w0 = w;
                    }
                }
                s.settle();
                if (late == 0) alone = most; else worst = Math.max(worst, most);
                if (s.m.page() != FirstRun.LANGUAGE) { s.key(KeyEvent.KEYCODE_BUTTON_B); s.settle(); }
            }
            check(worst <= alone * 1.05f, "a page change overtaken by the next: each page fades from how it is drawn (worst step "
                + worst + " a frame; a change on its own " + alone + ")");
            s.key(KeyEvent.KEYCODE_BUTTON_Y);
            s.settle();
        }
        s.key(KeyEvent.KEYCODE_BUTTON_B);
        check(s.m.page() == FirstRun.LANGUAGE, "B goes back a page");
        s.key(KeyEvent.KEYCODE_BUTTON_B);
        check(s.m.page() == FirstRun.LANGUAGE, "B on the first page stays");
        s.key(KeyEvent.KEYCODE_BUTTON_A);
        check(s.m.page() == FirstRun.WIFI && s.host.calls.contains("locale ca-ES"), "A sets the focused language and goes on");
        s.settle();
        // touch: the Wi-Fi switch (the first row), a network, the Skip button, the Back hint
        float listX = W - 400, row0 = (FirstRunView.MARGIN + FirstRunView.PAD + FirstRunView.ROW_H / 2) * DP;
        float pitch = (FirstRunView.ROW_H + FirstRunView.ROW_GAP) * DP;
        s.tap(listX, row0);
        check(s.host.wifiOn && s.m.rows() == 8, "a tap on the switch turns Wi-Fi on; the networks come");
        s.tap(listX, row0 + 1 * pitch);
        check(s.host.calls.contains("panel"), "a tap on a network with a password opens the panel");
        s.tap(listX, row0 + 3 * pitch);
        check(s.host.calls.contains("connect Cafe Mango (guests)"), "a tap on an open network joins it");
        for (int i = 0; i < 30; i++) s.frame(NONE);
        check(!s.v.settled(), "a joining network's indicator keeps moving");
        // the join fails (the Host's word, or the time out): the row is retryable and the screen comes to rest
        s.m.tick(0);
        s.m.tick(FirstRun.JOIN_TIMEOUT_MS);
        s.v.changed();
        s.settle();
        check(s.m.row(3).failed && !s.m.row(3).busy && s.m.focus() == 3, "a join that never ends fails: the row says so, the focus stays");
        s.host.calls.clear();
        s.key(KeyEvent.KEYCODE_BUTTON_A);
        check(s.host.calls.contains("connect Cafe Mango (guests)") && s.m.row(3).busy, "A on the failed network tries again");
        s.m.wifi(true, "Cafe Mango (guests)");
        s.v.changed();
        // joined, the network goes first: the focus pill goes with its row, not ahead of it
        float apart = 0;
        for (int i = 0; i < 40; i++) { s.frame(NONE); apart = Math.max(apart, Math.abs(s.v.pillDrawnY - s.v.rowDrawnY)); }
        check(s.m.focus() == 1 && apart < 1f, "the network joined goes first: the focus pill rides on its row (" + apart + " px apart at worst)");
        s.settle();
        {
            // a new scan turns the list round, and a second one turns it back while the rows are still moving: each row
            // goes on from where it is drawn, at the speed it was moving (no jump, no frame standing still)
            // (first the strongest drops to the end; then, mid-move, it is one place higher: it keeps going down)
            String[] rs = { "Canopy 5G", "Cafe Mango (guests)", "Peel-Net", "Starfruit", "printer-setup", "Bananenrepublik" };
            String[] rsec = { "psk", "open", "psk", "psk", "open", "sae" };
            String[] ss = { "Canopy 5G", "Cafe Mango (guests)", "Peel-Net", "Starfruit", "Bananenrepublik", "printer-setup" };
            String[] sec = { "psk", "open", "psk", "psk", "sae", "open" };
            int[] rlv = { 4, 3, 2, 2, 1, 1 }, lv = rlv;
            s.m.networks(rs, rsec, rlv); s.v.changed();
            float[] was = new float[rs.length], step = new float[rs.length];
            for (int f = 0; f < 6; f++) {
                s.frame(NONE);
                for (int k = 0; k < rs.length; k++) { float p = rowOf(s, rs[k]); step[k] = p - was[k]; was[k] = p; }
            }
            s.m.networks(ss, sec, lv); s.v.changed();
            float worstJump = 0, slowest = 9;
            s.frame(NONE);
            for (int k = 0; k < rs.length; k++) {
                float p = rowOf(s, rs[k]), d = p - was[k];
                worstJump = Math.max(worstJump, Math.abs(d) - Math.abs(step[k]));
                // (a row whose way is the same as before keeps most of its speed)
                if (Math.abs(step[k]) > 0.05f && Math.signum(d) == Math.signum(step[k])) slowest = Math.min(slowest, Math.abs(d) / Math.abs(step[k]));
            }
            check(worstJump < 0.25f && slowest > 0.45f, "a scan turning the list back mid-reorder: rows go on from where they are drawn ("
                + worstJump + " rows more than a frame's move at worst, " + slowest + " of their speed at least)");
            s.settle();
        }
        float footY = H - FirstRunView.FOOT * DP / 2;
        s.tap(W - FirstRunView.MARGIN * DP - 40, footY);
        check(s.m.page() == FirstRun.TIMEZONE, "a tap on Skip goes on");
        s.settle();
        // the time zone page opens with the current zone in view, far down a long list
        check(s.m.row(s.m.focus()).label.startsWith("Berlin") && s.m.focus() > 20, "the current zone has the focus");
        // (the Back hint is the third thing at the foot: found by walking its x from the left, as the view lays it out)
        float bx = FirstRunView.MARGIN * DP + s.v.d.updownWidth("Choose") + 24 * DP + s.v.d.hintWidth("A", "Select") + 24 * DP + 10 * DP;
        s.tap(bx, footY);
        check(s.m.page() == FirstRun.WIFI, "a tap on the Back hint goes back");
        // a drag scrolls and is not a tap
        s.key(KeyEvent.KEYCODE_BUTTON_Y);
        s.settle();
        int f = s.m.focus();
        s.v.onTouchEvent(new MotionEvent(MotionEvent.ACTION_DOWN, listX, 600));
        s.v.onTouchEvent(new MotionEvent(MotionEvent.ACTION_MOVE, listX, 400));
        s.v.onTouchEvent(new MotionEvent(MotionEvent.ACTION_UP, listX, 400));
        check(s.m.focus() == f && s.m.page() == FirstRun.TIMEZONE, "a drag in the list scrolls it and picks nothing");
        s.key(KeyEvent.KEYCODE_BUTTON_A);
        check(s.m.page() == FirstRun.STORAGE, "A picks the zone");
        s.key(KeyEvent.KEYCODE_BUTTON_A);
        check(s.host.calls.contains("useCard") && s.m.done(), "A makes the games folder on the card");
        s.key(KeyEvent.KEYCODE_BUTTON_Y);
        check(s.m.page() == FirstRun.DONE && !s.m.finished(), "Next: the last page");
        s.key(KeyEvent.KEYCODE_DPAD_DOWN);
        s.key(KeyEvent.KEYCODE_BUTTON_A);
        check(s.m.finished() && s.host.calls.contains("finish") && !s.host.calls.contains("guide"), "Start playing ends the first run");
        s.settle();
        // a held A (repeats) acts once
        Scene r = new Scene(tokens(null));
        r.v.onKeyDown(KeyEvent.KEYCODE_BUTTON_A, new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_BUTTON_A));
        r.v.onKeyDown(KeyEvent.KEYCODE_BUTTON_A, new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_BUTTON_A, 1));
        r.v.onKeyDown(KeyEvent.KEYCODE_BUTTON_Y, new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_BUTTON_Y, 2));
        check(r.m.page() == FirstRun.WIFI, "a held button acts once");
        System.out.println("FirstRunView: " + run + " checks, " + failed + " failed");
        if (failed != 0) System.exit(1);
    }

    // ---- allocation ---------------------------------------------------------------------------------------------------
    /** where the row with this label is drawn, in rows */
    static float rowOf(Scene s, String label) {
        for (int i = 0; i < s.m.rows(); i++) if (s.m.row(i).label.equals(label)) return s.v.rowAt(i);
        throw new IllegalStateException("no row " + label);
    }

    static void measured(Scene s, int n, long[] totals, com.sun.management.ThreadMXBean mx, long id) {
        for (int i = 0; i < n; i++) {
            SystemClock.now += FRAME60;
            long a = totals == null ? 0 : mx.getThreadAllocatedBytes(id);
            int before = s.v.animationFrames;
            s.v.hostDraw(NONE);
            if (totals == null) continue;
            long b = mx.getThreadAllocatedBytes(id), probe = mx.getThreadAllocatedBytes(id) - b;
            if (b - a - probe > 0 && System.getenv("FIRSTRUN_DEBUG") != null) System.out.println("frame " + totals[1] + " (page " + s.m.page() + "): " + (b - a - probe) + " bytes");
            totals[0] += Math.max(0, b - a - probe);
            totals[1]++;
            if (s.v.animationFrames > before) totals[2]++;
        }
    }

    static void script(Scene s, long[] totals, com.sun.management.ThreadMXBean mx, long id) {
        measured(s, 40, totals, mx, id);                                    // the entrance
        for (int i = 0; i < 6; i++) { s.key(KeyEvent.KEYCODE_DPAD_DOWN); measured(s, 6, totals, mx, id); }
        s.key(KeyEvent.KEYCODE_BUTTON_R1); measured(s, 30, totals, mx, id); // a scroll
        s.key(KeyEvent.KEYCODE_BUTTON_A); measured(s, 40, totals, mx, id);  // the squeeze, the page's slide
        s.key(KeyEvent.KEYCODE_BUTTON_A); measured(s, 30, totals, mx, id);  // Wi-Fi on: rows come
        s.key(KeyEvent.KEYCODE_DPAD_DOWN); s.key(KeyEvent.KEYCODE_DPAD_DOWN);
        s.key(KeyEvent.KEYCODE_BUTTON_A); measured(s, 40, totals, mx, id);  // an open network joining: a busy row
        s.m.wifi(true, "Cafe Mango (guests)"); s.v.changed(); measured(s, 30, totals, mx, id);
        s.key(KeyEvent.KEYCODE_BUTTON_Y); measured(s, 40, totals, mx, id);  // the zones: a long list
        s.key(KeyEvent.KEYCODE_BUTTON_L1); measured(s, 30, totals, mx, id);
        s.key(KeyEvent.KEYCODE_BUTTON_B); measured(s, 30, totals, mx, id);
        s.key(KeyEvent.KEYCODE_BUTTON_Y); s.key(KeyEvent.KEYCODE_BUTTON_Y); measured(s, 40, totals, mx, id); // storage
        s.m.card(FirstRun.CARD_FORMATTING, "SD card", "128 GB", "", true); s.v.changed(); measured(s, 60, totals, mx, id);
        s.m.card(FirstRun.CARD_READY, "SD card", "128 GB", "SD card > roms", true); s.v.changed(); measured(s, 30, totals, mx, id);
        s.key(KeyEvent.KEYCODE_BUTTON_Y); measured(s, 60, totals, mx, id);  // you're set
        s.key(KeyEvent.KEYCODE_BUTTON_B); measured(s, 30, totals, mx, id);
    }

    static void alloc(boolean control) {
        Tokens tk = tokens(null);
        com.sun.management.ThreadMXBean mx = (com.sun.management.ThreadMXBean) ManagementFactory.getThreadMXBean();
        long id = Thread.currentThread().getId();
        Paint.realMetrics = false;
        script(new Scene(tk), null, mx, id);            // warm up: classes loaded
        Scene s = new Scene(tk);
        s.frame(NONE);                                  // (a view's very first frame sizes its paths' buffers, once)
        Paint.realMetrics = control;
        long[] totals = new long[3];
        script(s, totals, mx, id);
        Paint.realMetrics = false;
        s.settle();
        int before = s.v.animationFrames;
        SystemClock.now += 2_000_000_000L;
        s.v.hostDraw(NONE);
        boolean stops = s.v.animationFrames == before && s.v.settled();
        System.out.println("FirstRunView.onDraw: " + totals[1] + " frames (" + totals[2] + " mid-animation), " + totals[0]
            + " bytes allocated, no frame asked for once settled: " + stops);
        if (control) {
            if (totals[0] == 0) { System.out.println("FAIL: the control saw no allocation: the check is blind"); System.exit(1); }
            System.out.println("(control: allocations are seen when there are some)");
            return;
        }
        if (totals[0] != 0 || totals[2] < 100 || !stops) { System.out.println("FAIL: first run allocation check"); System.exit(1); }
    }

    // ---- contrast -----------------------------------------------------------------------------------------------------
    static void contrast() {
        boolean bad = false;
        for (int[] pal : new int[][] { null, BLUE }) {
            Tokens t = tokens(pal);
            int shape = Draw.mix(t.surface, t.primaryContainer, 0.55f), danger = FirstRunView.dangerFill(t);
            int[][] pairs = {
                { t.onSurface, t.surface }, { t.onSurfaceVariant, t.surface }, { t.primary, t.surface },
                { t.onSurface, shape }, { t.onSurfaceVariant, shape }, { t.primary, shape },
                { t.onSurface, t.surfaceContainerLow }, { t.onSurfaceVariant, t.surfaceContainerLow }, { t.error, t.surfaceContainerLow },
                { t.onPrimaryContainer, t.primaryContainer }, { FirstRunView.ON_ERROR_CONTAINER, danger }, { FirstRunView.ON_ERROR_CONTAINER, danger },
                { t.onSecondaryContainer, t.secondaryContainer }, { t.onPrimary, t.primary },
            };
            String[] names = { "text on the surface", "body on the surface", "the step on the surface", "title on the shape", "body on the shape",
                "the step on the shape", "a row", "a row's value", "the erase row", "the focused row", "the focused erase row", "its value",
                "Skip", "Next" };
            for (int i = 0; i < pairs.length; i++) {
                float c = Draw.contrast(pairs[i][0], pairs[i][1]);
                if (c < 4.5f) { bad = true; System.out.println("FAIL contrast " + names[i] + ": " + c + (pal == null ? " (violet)" : " (blue)")); }
            }
        }
        System.out.println("FirstRunView: 14 text and surface pairs in two palettes, 4.5:1 or more: " + !bad);
        if (bad) System.exit(1);
    }

    // ---- renders ------------------------------------------------------------------------------------------------------
    static void save(Scene s, String dir, String name) throws Exception {
        s.settle();
        // (a busy row never settles: a few frames on, so its indicator is mid-morph)
        BufferedImage img = new BufferedImage(W, H, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        s.frame(new Canvas(g, W, H));
        g.dispose();
        File f = new File(dir, "firstrun-r3-" + name + ".png");
        f.getParentFile().mkdirs();
        javax.imageio.ImageIO.write(img, "png", f);
        System.out.println(f);
    }

    static void busySettle(Scene s) { for (int i = 0; i < 90; i++) s.frame(NONE); }

    static void render(String dir) throws Exception {
        Tokens tk = tokens(null);
        Scene s = new Scene(tk);
        save(s, dir, "1-language");
        s.key(KeyEvent.KEYCODE_BUTTON_A);
        save(s, dir, "2-wifi-off");
        s.key(KeyEvent.KEYCODE_BUTTON_A);
        s.key(KeyEvent.KEYCODE_DPAD_DOWN);
        save(s, dir, "2-wifi-networks");
        s.host.joined = "Cafe Mango (guests)";
        s.m.wifi(true, s.host.joined);
        s.v.changed();
        save(s, dir, "2-wifi-connected");
        s.key(KeyEvent.KEYCODE_BUTTON_Y);
        save(s, dir, "3-timezone");
        s.key(KeyEvent.KEYCODE_BUTTON_A);
        save(s, dir, "4-storage-card");
        s.key(KeyEvent.KEYCODE_BUTTON_A);
        save(s, dir, "4-storage-ready");
        s.key(KeyEvent.KEYCODE_BUTTON_Y);
        save(s, dir, "5-done");
        // the other card states
        Scene c = new Scene(tk, FirstRun.STORAGE);
        c.m.card(FirstRun.CARD_NONE, "the card", "", "", false);
        c.v.changed();
        save(c, dir, "4-storage-none");
        c.m.card(FirstRun.CARD_UNREADABLE, "SD card", "64 GB", "", true);
        c.v.changed();
        c.key(KeyEvent.KEYCODE_DPAD_UP);
        c.key(KeyEvent.KEYCODE_BUTTON_A);
        save(c, dir, "4-storage-erase-question");
        c.key(KeyEvent.KEYCODE_BUTTON_A);
        busySettle(c);
        BufferedImage img = new BufferedImage(W, H, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        c.frame(new Canvas(g, W, H));
        g.dispose();
        File f = new File(dir, "firstrun-r3-4-storage-formatting.png");
        javax.imageio.ImageIO.write(img, "png", f);
        System.out.println(f);
        // another palette (the system's dynamic colors), and the page mid-slide
        Scene b = new Scene(tokens(BLUE), FirstRun.TIMEZONE);
        save(b, dir, "3-timezone-blue");
        Scene mid = new Scene(tk);
        mid.settle();
        mid.key(KeyEvent.KEYCODE_BUTTON_Y);
        for (int i = 0; i < 5; i++) mid.frame(NONE);
        img = new BufferedImage(W, H, BufferedImage.TYPE_INT_RGB);
        g = img.createGraphics();
        mid.frame(new Canvas(g, W, H));
        g.dispose();
        f = new File(dir, "firstrun-r3-motion-page.png");
        javax.imageio.ImageIO.write(img, "png", f);
        System.out.println(f);
    }

    // ---- film ---------------------------------------------------------------------------------------------------------
    static int frameNo;

    static void film(Scene s, String dir, int frames) throws Exception {
        for (int i = 0; i < frames; i++) {
            BufferedImage img = new BufferedImage(W, H, BufferedImage.TYPE_INT_RGB);
            Graphics2D g = img.createGraphics();
            s.frame(new Canvas(g, W, H));
            g.dispose();
            javax.imageio.ImageIO.write(img, "png", new File(dir, String.format("frame-%04d.png", frameNo++)));
        }
    }

    static void film(String dir) throws Exception {
        new File(dir).mkdirs();
        Scene s = new Scene(tokens("blue".equals(System.getProperty("film.palette", "")) ? BLUE : null));	// (film.palette=blue)
        int D = KeyEvent.KEYCODE_DPAD_DOWN, U = KeyEvent.KEYCODE_DPAD_UP, A = KeyEvent.KEYCODE_BUTTON_A, B = KeyEvent.KEYCODE_BUTTON_B,
            Y = KeyEvent.KEYCODE_BUTTON_Y;
        film(s, dir, 70);                                   // the entrance, a rest
        for (int i = 0; i < 3; i++) { s.key(U); film(s, dir, 12); }
        for (int i = 0; i < 3; i++) { s.key(D); film(s, dir, 12); }
        film(s, dir, 20);
        s.key(A); film(s, dir, 60);                         // English: Wi-Fi
        s.key(A); film(s, dir, 45);                         // on
        s.key(D); film(s, dir, 14); s.key(D); film(s, dir, 14); s.key(D); film(s, dir, 24); // (the focus stays on the switch)
        s.key(A); film(s, dir, 70);                         // an open network: joining
        s.host.joined = "Cafe Mango (guests)";
        s.m.wifi(true, s.host.joined); s.v.changed(); film(s, dir, 60);
        s.key(A); film(s, dir, 60);                         // connected: on to the time zone
        s.key(D); film(s, dir, 12); s.key(D); film(s, dir, 12); s.key(U); film(s, dir, 12); s.key(U); film(s, dir, 25);
        s.key(B); film(s, dir, 45);                         // B: back a page
        s.key(Y); film(s, dir, 45);                         // Next
        s.key(A); film(s, dir, 60);                         // Berlin: storage
        s.key(A); film(s, dir, 70);                         // use the card
        s.key(A); film(s, dir, 70);                         // continue: you're set
        s.key(D); film(s, dir, 30);
        s.key(A); film(s, dir, 30);
        System.out.println(frameNo + " frames in " + dir);
    }

    /**
     * FILM-STATES <dir>: what the walk-through film leaves out, at 60 fps: the Wi-Fi page turned on, a network with a
     * password (the panel), an open one joining and failing, Wi-Fi turned off again (the networks going); Skip and Back
     * tapped; the storage page through every card state (checking, none, inserted and unreadable, the erase asked, B
     * taking it back, asked again and confirmed, formatting, ready); the last page with the button guide offered and
     * the guide picked. film.palette=blue: the blue system palette.
     */
    static void filmStates(String dir) throws Exception {
        new File(dir).mkdirs();
        Tokens tk = tokens("blue".equals(System.getProperty("film.palette", "")) ? BLUE : null);
        int D = KeyEvent.KEYCODE_DPAD_DOWN, U = KeyEvent.KEYCODE_DPAD_UP, A = KeyEvent.KEYCODE_BUTTON_A, B = KeyEvent.KEYCODE_BUTTON_B,
            Y = KeyEvent.KEYCODE_BUTTON_Y;
        Scene s = new Scene(tk, FirstRun.WIFI);
        film(s, dir, 60);
        s.key(A); film(s, dir, 50);                         // Wi-Fi on: the networks come
        s.key(D); film(s, dir, 14);
        s.key(A); film(s, dir, 30);                         // a network with a password: the panel (nothing changes here)
        s.key(D); film(s, dir, 14); s.key(D); film(s, dir, 14); s.key(A); film(s, dir, 60); // an open one: joining (the focus stayed on the switch: two down)
        s.m.joinFailed("Cafe Mango (guests)"); s.v.changed(); film(s, dir, 60); // it failed: "Couldn't connect"
        s.key(A); film(s, dir, 40);                         // A tries again
        s.m.tick(0); s.m.tick(FirstRun.JOIN_TIMEOUT_MS); s.v.changed(); film(s, dir, 40); // no answer in time: failed again
        s.key(U); film(s, dir, 14); s.key(U); film(s, dir, 14); s.key(U); film(s, dir, 14);
        s.key(A); film(s, dir, 50);                         // Wi-Fi off: the networks go
        float footY = H - FirstRunView.FOOT * DP / 2;
        s.tap(W - FirstRunView.MARGIN * DP - 40, footY); film(s, dir, 50);      // Skip, tapped
        float bx = FirstRunView.MARGIN * DP + s.v.d.updownWidth("Choose") + 24 * DP + s.v.d.hintWidth("A", "Select") + 24 * DP + 10 * DP;
        s.tap(bx, footY); film(s, dir, 50);                 // Back, tapped
        s.key(Y); film(s, dir, 30); s.key(Y); film(s, dir, 50); // on to storage
        s.m.card(FirstRun.CARD_CHECKING, "SD card", "", "", true); s.v.changed(); film(s, dir, 50);
        s.m.card(FirstRun.CARD_NONE, "the card", "", "", false); s.v.changed(); film(s, dir, 50);
        s.m.card(FirstRun.CARD_UNREADABLE, "SD card", "64 GB", "", true); s.v.changed(); film(s, dir, 40);
        s.key(U); film(s, dir, 14);
        s.key(A); film(s, dir, 50);                         // erase? asked
        s.key(B); film(s, dir, 40);                         // taken back
        s.key(A); film(s, dir, 40); s.key(A); film(s, dir, 80); // asked again, confirmed: formatting
        s.m.card(FirstRun.CARD_READY, "SD card", "64 GB", "SD card > roms", true); s.v.changed(); film(s, dir, 50);
        s.key(Y); film(s, dir, 50);                         // the last page: the guide offered, the focus on Start playing
        s.key(U); film(s, dir, 20);
        s.key(A); film(s, dir, 40);                         // the guide
        System.out.println(frameNo + " frames in " + dir);
    }

    public static void main(String[] a) throws Exception {
        String mode = a.length > 0 ? a[0] : "checks";
        if (mode.equals("checks")) checks();
        else if (mode.equals("contrast")) contrast();
        else if (mode.equals("render")) render(a[1]);
        else if (mode.equals("film")) film(a[1]);
        else if (mode.equals("film-states")) filmStates(a[1]);
        else alloc(mode.equals("control"));
    }
}
