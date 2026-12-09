package org.hypnos.launcher;

import android.content.Context;
import android.graphics.Canvas;
import android.os.SystemClock;
import android.view.KeyEvent;
import android.view.MotionEvent;

import java.awt.Graphics2D;
import java.awt.image.BufferedImage;
import java.io.File;
import java.io.PrintWriter;
import java.util.ArrayList;
import java.util.List;
import java.util.function.Consumer;

/**
 * The top screen alone as films (tests/preview only, for visual audits): TopView's real onDraw, keys, touches and
 * springs at 60 fps, 1920x1080 numbered PNGs (frame-NNNN.png), and cues.csv (the frame each cue was given at and
 * what it was) plus state.csv (per frame: tab, column, page, sheet, the focused tile's drawn height, the ring).
 * Each script drives what the main and page films do not: held left and right (the repeat's acceleration), the
 * letter jumps, every tab with the strip's overflow, the game page's every pill, Y, the options sheet, touch (a tap,
 * swipes, the ring hidden and back), the loading indicator and its end, the empty library and its Rescan, the
 * blue palette with the player's avatar and status changes.
 *
 *   TopFilm <dir> <media or ""> <script>     scripts: nav, letters, page, misc, empty, blue, strip
 *
 * As HomeActivity does, the focused game's screenshot is given to the view once the focus has rested
 * (Tokens.BACKDROP_DELAY_MS after a cue). PREVIEW_MEDIA's covers if given; nothing rendered from them belongs in the
 * repository.
 */
public final class TopFilm {
    static final int W = Preview.TOP_W, H = Preview.TOP_H, FPS = 60, LEAD = 12;
    static final long FRAME = 1_000_000_000L / FPS;
    static final int R = KeyEvent.KEYCODE_DPAD_RIGHT, L = KeyEvent.KEYCODE_DPAD_LEFT, U = KeyEvent.KEYCODE_DPAD_UP,
            D = KeyEvent.KEYCODE_DPAD_DOWN, A = KeyEvent.KEYCODE_BUTTON_A, B = KeyEvent.KEYCODE_BUTTON_B,
            X = KeyEvent.KEYCODE_BUTTON_X, Y = KeyEvent.KEYCODE_BUTTON_Y, L1 = KeyEvent.KEYCODE_BUTTON_L1,
            R1 = KeyEvent.KEYCODE_BUTTON_R1, L2 = KeyEvent.KEYCODE_BUTTON_L2, R2 = KeyEvent.KEYCODE_BUTTON_R2, START = 108;

    static final class Cue {
        final int ms; final String what; final Consumer<TopView> act;
        Cue(int ms, String what, Consumer<TopView> act) { this.ms = ms; this.what = what; this.act = act; }
    }

    static final List<Cue> cues = new ArrayList<>();
    static void at(int ms, String what, Consumer<TopView> a) { cues.add(new Cue(ms, what, a)); }
    static void key(int ms, int code, String name) { at(ms, name, v -> v.onKeyDown(code, new KeyEvent(KeyEvent.ACTION_DOWN, code))); }
    /** a key held from ms: the first press, then Android's repeats (400 ms, then every 50 ms) up to `repeats` */
    static void held(int ms, int code, String name, int repeats) {
        key(ms, code, name + " down");
        for (int n = 1; n <= repeats; n++) {
            final int rc = n;
            at(ms + 400 + 50 * (n - 1), name + " repeat " + n, v -> v.onKeyDown(code, new KeyEvent(KeyEvent.ACTION_DOWN, code, rc)));
        }
        at(ms + 400 + 50 * (repeats - 1) + 30, name + " up", v -> v.onKeyUp(code, new KeyEvent(KeyEvent.ACTION_UP, code)));
    }
    static void tap(int ms, String what, float x, float y) {
        at(ms, "tap " + what, v -> { v.onTouchEvent(new MotionEvent(MotionEvent.ACTION_DOWN, x, y)); v.onTouchEvent(new MotionEvent(MotionEvent.ACTION_UP, x, y)); });
    }
    static void swipe(int ms, String what, float x0, float y0, float x1, float y1) {
        at(ms, "swipe " + what, v -> { v.onTouchEvent(new MotionEvent(MotionEvent.ACTION_DOWN, x0, y0)); v.onTouchEvent(new MotionEvent(MotionEvent.ACTION_UP, x1, y1)); });
    }

    static Tokens tk;
    static boolean entrance = true;
    static int endMs;

    /** a made-up library of many systems (the strip of tabs longer than its room), generated art */
    static List<TopView.Row> manyRows() {
        String[] names = { "Pocket Dual", "Super 16", "Disc Station", "Arcade Board", "Handheld Color", "Cartridge 64",
            "Disc Station 2", "Pocket Advance", "Mega Drive Mini", "Saturn Ring", "Neo Cabinet", "Vector Wave", "Wonder Pocket" };
        List<TopView.Row> rows = new ArrayList<>();
        List<Tile> recent = new ArrayList<>();
        for (int i = 0; i < 6; i++) recent.add(Preview.game("Recent game " + (char) ('A' + i), names[i % names.length], "3 h played", Preview.COVER_H, Preview.COVER_H, true));
        rows.add(new TopView.Row("Jump back in", true, recent));
        for (String s : names) {
            List<Tile> l = new ArrayList<>();
            for (int i = 0; i < 6; i++) l.add(Preview.game(s + " game " + (i + 1), s, "Not played yet", Preview.COVER_W, Preview.COVER_H, true));
            rows.add(new TopView.Row(s, false, l));
        }
        return rows;
    }

    static TopView build(String script) {
        tk = Preview.tokens(script.equals("blue") ? Preview.BLUE : null);
        if (script.equals("letters")) {
            TopView v = new TopView(new Context(), tk, Preview.DENSITY);
            List<Tile> many = new ArrayList<>();
            for (char ch = 'A'; ch <= 'Z'; ch++) for (int i = 0; i < 12; i++) many.add(Preview.game(ch + "ame " + (char) ('a' + i), "Pocket Dual", null, Preview.COVER_W, Preview.COVER_H, false));
            many.add(0, Preview.game("1942", "Pocket Dual", null, Preview.COVER_W, Preview.COVER_H, false));
            List<TopView.Row> rows = new ArrayList<>();
            rows.add(new TopView.Row("Pocket Dual", false, many));
            v.setData(rows, new ArrayList<>());
            v.setOther(true);
            v.setStatus("9:41", "Sun, Dec 6", "Sunday, December 6", 82, false, 3);
            v.hostLayout(W, H);
            return v;
        }
        if (script.equals("strip")) {
            File keep = Preview.media;
            Preview.media = null;
            TopView v = Preview.top(tk, true, true);
            Preview.media = keep;
            List<Tile> dock = new ArrayList<>();
            for (String a : Preview.DOCK) dock.add(Preview.app(a, 224, true));
            v.setData(manyRows(), dock);
            return v;
        }
        Preview.added = script.equals("misc");
        TopView v = Preview.top(tk, true, !script.equals("empty"));
        Preview.added = false;
        if (script.equals("blue")) v.setPlayer("Sam");
        return v;
    }

    static void script(String s) {
        float dp = Preview.DENSITY, rowY = H - 56 * dp - 60 * dp;
        switch (s) {
            case "nav":
                endMs = 17500;
                key(1500, R, "R"); key(1950, R, "R"); key(2400, R, "R"); key(2900, L, "L"); key(3400, L, "L");
                // quick taps (before the last move settles)
                key(4000, R, "R fast"); key(4120, R, "R fast"); key(4240, R, "R fast"); key(4360, R, "R fast");
                key(5000, R1, "R1 Favourites"); key(5600, R1, "R1 system"); key(6200, R, "R"); key(6700, R2, "R2"); key(7400, L2, "L2");
                key(8100, R1, "R1"); key(8600, R1, "R1"); key(9100, R2, "R2"); key(9800, L2, "L2");
                key(10400, R1, "R1"); key(10900, R1, "R1"); key(11400, R1, "R1 dock"); key(12000, R, "R dock"); key(12500, R, "R dock");
                key(13100, A, "A open app");
                at(14600, "loaded (failed: fades)", v -> v.loaded(true));
                key(15300, R1, "R1 wrap to first"); key(15900, L1, "L1 wrap to dock"); key(16500, L1, "L1");
                break;
            case "letters":
                entrance = false;
                endMs = 12500;
                key(600, D, "Down letter"); key(1200, D, "Down letter"); key(1800, D, "Down letter"); key(2400, U, "Up letter"); key(3000, U, "Up letter");
                key(3600, R2, "R2"); key(4200, R2, "R2"); key(4800, L2, "L2");
                held(5400, R, "R held", 44);
                held(9000, L, "L held", 20);
                break;
            case "page":
                endMs = 27500;
                key(1000, R, "R"); key(1600, X, "X page");
                key(2900, R, "R pill"); key(3400, R, "R pill Performance"); key(3900, A, "A Performance"); key(4400, A, "A Performance");
                key(4900, R, "R pill Emulator"); key(5400, A, "A Emulator"); key(5900, Y, "Y favourite on page");
                key(6500, L, "L pill"); key(6800, L, "L pill"); key(7100, L, "L pill Favourite"); key(7600, A, "A Unfavourite");
                key(8300, B, "B close (cover flies back)");
                key(9300, X, "X page"); key(9450, B, "B mid-flight");
                key(10500, X, "X page"); key(11300, R, "R"); key(11500, R, "R"); key(11700, R, "R"); key(11900, R, "R Hide"); key(12500, A, "A Hide");
                at(13800, "failed (Set up)", v -> v.failed("No emulator for " + v.focusedTile().subtitle, true));
                key(15000, A, "A Set up");
                at(16000, "failed (Set up)", v -> v.failed("No emulator for " + v.focusedTile().subtitle, true));
                key(17000, R, "R clears error");
                key(18000, START, "Start options"); key(18600, D, "D"); key(19000, D, "D"); key(19400, U, "U"); key(20000, B, "B close sheet");
                key(20800, Y, "Y favourite in row"); key(21600, Y, "Y unfavourite");
                key(22600, X, "X page"); key(23800, A, "A Play from page");
                at(26000, "loaded (failed: fades)", v -> v.loaded(true));
                break;
            case "misc":
                endMs = 15500;
                key(1000, R1, "R1"); key(1600, R1, "R1 Recently added"); key(2200, R, "R"); key(2700, R, "R");
                key(3300, R1, "R1"); key(3800, R1, "R1 GBA"); key(4300, R, "R long name"); key(4800, R, "R"); key(5300, R, "R");
                tap(6000, "tile 2 (opens)", 464, rowY);	// (the row scrolled one step: tile 2 at 352..576)
                at(7600, "loaded (failed: fades)", v -> v.loaded(true));
                swipe(8400, "row left 2 tiles", 1400, rowY, 1400 - 480, rowY);
                swipe(9200, "row right", 900, rowY, 1300, rowY);
                swipe(10000, "above row: next tab", 1400, 500, 900, 500);
                tap(10800, "tab strip first", 310, 72);
                key(11600, R, "R (ring back)");
                tap(12400, "action pill", 140, 492);
                at(14200, "loaded (launcher hidden)", v -> v.loaded(false));
                break;
            case "empty":
                endMs = 7000;
                key(1200, A, "A Rescan");
                tap(2200, "Rescan pill", 960, 0);	// (y set below, from the panel)
                at(3400, "games found", v -> {
                    List<Tile> dock = new ArrayList<>();
                    for (String a : Preview.DOCK) dock.add(Preview.app(a, 224, true));
                    v.setData(Preview.media != null ? Preview.mediaRows() : Preview.rows(true, true), dock);
                });
                key(4800, R, "R"); key(5400, R1, "R1");
                break;
            case "blue":
                endMs = 10600;
                key(1500, R, "R"); key(2000, R, "R"); key(2600, R1, "R1"); key(3200, R1, "R1");
                at(3800, "status 9:42, charging, Wi-Fi 1", v -> v.setStatus("9:42", "Sun, Dec 6", "Sunday, December 6", 83, true, 1));
                at(4600, "status 10:00, 100%, no Wi-Fi, Wed", v -> v.setStatus("10:00", "Wed, Dec 9", "Wednesday, December 9", 100, false, 0));
                key(5400, START, "Start options"); key(6000, B, "B");
                key(6600, X, "X page"); key(7600, B, "B");
                key(8400, L1, "L1"); key(8900, L1, "L1"); key(9400, L1, "L1 wrap to dock");
                break;
            case "strip":
                endMs = 9500;
                for (int i = 0; i < 15; i++) key(1300 + 450 * i, R1, "R1 " + (i + 1));
                key(8200, L1, "L1"); key(8700, L1, "L1");
                break;
            default: throw new IllegalArgumentException(s);
        }
    }

    public static void main(String[] a) throws Exception {
        SystemClock.now = 1_000_000_000L;
        String dir = a[0], script = a[2];
        if (!a[1].isEmpty()) Preview.media = new File(a[1]);
        File out = new File(dir);
        out.mkdirs();
        for (File f : out.listFiles()) if (f.getName().matches("frame-\\d+\\.png")) f.delete();
        TopView v = build(script);
        script(script);
        if (script.equals("empty")) {
            // the Rescan pill's centre: the empty panel's maths (TopView.drawEmpty)
            float dp = Preview.DENSITY, tp = 96 * dp, b = H - (40 + 24) * dp, cy = (tp + b) / 2 - 36 * dp + 100 * dp + 20 * dp;
            cues.set(1, new Cue(2200, "tap Rescan pill", x -> { x.onTouchEvent(new MotionEvent(MotionEvent.ACTION_DOWN, 960, cy)); x.onTouchEvent(new MotionEvent(MotionEvent.ACTION_UP, 960, cy)); }));
        }
        cues.sort((p, q) -> Integer.compare(p.ms, q.ms));
        if (entrance) v.enterWait(); else Preview.settle(v);
        Preview.Screen top = new Preview.Screen(v, W, H);
        int lead = entrance ? LEAD : 0, frames = lead + endMs * FPS / 1000, next = 0;
        long backdropAt = entrance ? 140 : -1;
        java.util.concurrent.ExecutorService png = java.util.concurrent.Executors.newFixedThreadPool(2);
        java.util.concurrent.Semaphore queued = new java.util.concurrent.Semaphore(4);
        try (PrintWriter cw = new PrintWriter(new File(out, "cues.csv")); PrintWriter sw = new PrintWriter(new File(out, "state.csv"))) {
            cw.println("frame,ms,cue");
            sw.println("frame,ms,tab,col,page,sheet,focused_h,rest_h,ring,place,action,error");
            for (int f = 0; f < frames; f++) {
                SystemClock.now += FRAME;
                long ms = (long) (f - lead) * 1000 / FPS;
                if (f == lead && entrance) v.enterPlay();
                while (next < cues.size() && f >= lead && cues.get(next).ms <= ms) {
                    Cue q = cues.get(next++);
                    q.act.accept(v);
                    cw.println(f + "," + ms + ",\"" + q.what + "\"");
                    backdropAt = ms + Tokens.BACKDROP_DELAY_MS;
                }
                if (f >= lead && backdropAt >= 0 && ms >= backdropAt) { Preview.backdrop(v); backdropAt = -1; cw.println(f + "," + ms + ",\"backdrop (screenshot given)\""); }
                top.frame();
                sw.println(f + "," + ms + "," + v.tab() + "," + v.column() + "," + v.pageOpen() + "," + v.sheetOpen() + ","
                        + v.drawnFocused + "," + v.drawnRest + "," + v.ringShown() + ",\"" + v.place() + "\",\"" + v.actionLine() + "\",\""
                        + (v.errorShown() == null ? "" : v.errorShown()) + "\"");
                BufferedImage img = new BufferedImage(W, H, BufferedImage.TYPE_INT_RGB);
                Graphics2D g = img.createGraphics();
                g.drawImage(top.img, 0, 0, null);
                g.dispose();
                final File file = new File(out, String.format("frame-%04d.png", f));
                queued.acquire();
                png.execute(() -> {
                    try { javax.imageio.ImageIO.write(img, "png", file); } catch (Exception e) { e.printStackTrace(); }
                    finally { queued.release(); }
                });
                if (f % 120 == 0) System.out.println(script + ": frame " + f + " / " + frames);
            }
        }
        png.shutdown();
        png.awaitTermination(10, java.util.concurrent.TimeUnit.MINUTES);
        try (PrintWriter w = new PrintWriter(new File(out, "screens.txt"))) {
            w.println("script " + script);
            w.println("fps " + FPS);
            w.println("frames " + frames);
            w.println("top " + W + "x" + H);
            w.println(entrance ? "entrance starts at frame " + LEAD : "no entrance (settled first)");
        }
        System.out.println(frames + " frames in " + out);
    }
}
