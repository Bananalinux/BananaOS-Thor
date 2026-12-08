package org.hypnos.thormenu;

import android.content.Context;
import android.graphics.Canvas;

import java.awt.Color;
import java.awt.Graphics2D;
import java.awt.RenderingHints;
import java.awt.image.BufferedImage;
import java.io.File;
import java.io.PrintWriter;
import java.util.ArrayList;
import java.util.List;

/**
 * The in-game strip as a film for the visual audit (tests/hud-test.sh with HUD_FILM=<dir>): HudModel and HudView as
 * Hud drives them, at 60 fps over a game: Off, Basic appearing, Full (the window shown again on a mode change, the
 * temperature and the frame rate arriving on later ticks), values changing at their widths' edges (1, 2 and 3 digit
 * frame rates, a temperature of 100, the battery going low and charging, 12-hour time going 9:59 to 10:00), the frame
 * rate going stale (a paused game), a game with no frame-rate source, then Off. The game behind changes every few
 * seconds: dark and bright pictures (HUD_BG: a list of picture files separated by '|'; else made-up ones), one panning.
 *
 * Each frame is the top-right corner of the 1920x1080 top screen (CROP_W x CROP_H px), events.csv says what happened.
 * Hud's own timing: the strip is shown SETTLE_MS (250) after a mode other than Off is chosen, and fades in; a mode
 * changed while it shows keeps the window (the fields Full adds keep their places until they arrive); a game changed
 * shows a new window while the old one fades out; a tick a second calls format() and redraws only if it changed; the
 * temperature is read on the worker on the first of every third tick. While HudView asks for frames (its motion), each
 * frame is drawn, as the device's choreographer does.
 */
public final class HudFilm {
    static final int W = HudTest.W, H = HudTest.H, CROP_W = 800, CROP_H = 140;
    static final long SETTLE_MS = 250;

    final HudModel m = new HudModel();
    HudView view;                   // null: no window
    BufferedImage layer;            // the window's last drawn content (the compositor shows it until a redraw)
    HudView fading;                 // a window going away (fading out), and its last drawn content
    BufferedImage fadingLayer;
    boolean animating, fadingAnimating;
    long showAt = -1, nextTick = Long.MAX_VALUE, fpsFrom = -1, fpsUntil = Long.MAX_VALUE;
    float fpsValue = 59.6f;
    int ticks, temp = 47;
    boolean fpsSource = true;
    int redraws;

    void setMode(int mode, long now) {
        m.mode(mode);
        if (mode == HudModel.OFF) { hide(); return; }
        if (view == null) { showAt = now + SETTLE_MS; return; }
        // (Hud.remode: the same window; the frame rate asked for with Full, the new fields' places kept)
        fpsFrom = HudModel.wantsFps(mode) && fpsSource ? now + 450 : -1;
        ticks = 0;
        expect(now);
        tick(now);
    }

    void expect(long now) {
        m.expect(HudModel.FPS, HudModel.wantsFps(m.mode()) && fpsSource ? now + 2000 : 0);
        m.expect(HudModel.TEMP, HudModel.wantsTemp(m.mode()) ? now + 2000 : 0);
    }

    /** the window goes: it fades out (drawn every frame), then it is taken away */
    void hide() {
        if (view != null) {
            fading = view; fadingLayer = layer; fadingAnimating = true;
            final HudView v = view;
            v.fadeOut(() -> { if (fading == v) { fading = null; fadingLayer = null; } });
        }
        view = null; layer = null; nextTick = Long.MAX_VALUE; fpsFrom = -1; showAt = -1;
    }

    /** a new game in front (a new task): the old strip fades out, a new one is shown SETTLE_MS later */
    void newGame(long now) { hide(); showAt = now + SETTLE_MS; }

    void show(long now) {
        view = HudTest.view(m);
        view.fadeIn();
        ticks = 0;
        m.noFps();
        m.temp(HudModel.UNKNOWN);
        fpsFrom = HudModel.wantsFps(m.mode()) && fpsSource ? now + 450 : -1;
        expect(now);
        tick(now);
    }

    void tick(long now) {
        if (HudModel.wantsTemp(m.mode()) && ticks++ % HudModel.TEMP_EVERY == 0) pendingTemp = now + 40;
        if (m.format(now)) redraw();
        nextTick = now + HudModel.TICK_MS;
    }
    long pendingTemp = -1;

    void redraw() {
        redraws++;
        int before = view.animationFrames;
        layer = draw(view);
        animating = view.animationFrames > before;
    }

    static BufferedImage draw(HudView v) {
        int ww = Math.round(HudView.WINDOW_W * HudTest.DP), wh = Math.round(HudView.WINDOW_H * HudTest.DP);
        BufferedImage img = new BufferedImage(ww, wh, BufferedImage.TYPE_INT_ARGB);
        Graphics2D g = img.createGraphics();
        v.hostDraw(new Canvas(g));
        g.dispose();
        return img;
    }

    /** a frame: the windows still moving are drawn again (the choreographer's frames while a view asks for them) */
    void frame() {
        if (view != null && animating) redraw();
        if (fading != null && fadingAnimating) {
            HudView v = fading;
            int before = v.animationFrames;
            BufferedImage img = draw(v);
            if (fading == v) { fadingLayer = img; fadingAnimating = v.animationFrames > before; }
        }
    }

    /** time moves to now: the window shown, the frame rate reported (every 500 ms), the temperature read, ticks */
    void advance(long now) {
        if (showAt >= 0 && now >= showAt) { showAt = -1; show(now); }
        // (as Hud: the first frame rate and the first temperature show at once, later ones with the tick)
        if (fpsFrom >= 0 && now >= fpsFrom && now < fpsUntil) {
            m.fps(fpsValue, now); fpsFrom += 500;
            if (view != null && m.len[HudModel.FPS] == 0 && m.format(now)) redraw();
        }
        if (pendingTemp >= 0 && now >= pendingTemp) {
            pendingTemp = -1;
            boolean first = m.len[HudModel.TEMP] == 0;
            m.temp(temp);
            if (view != null && first && m.format(now)) redraw();
        }
        while (view != null && now >= nextTick) tick(nextTick);
    }

    // ---- backgrounds --------------------------------------------------------------------------------------------------
    static BufferedImage cover(BufferedImage src) {
        BufferedImage img = new BufferedImage(W, H, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        g.setRenderingHint(RenderingHints.KEY_INTERPOLATION, RenderingHints.VALUE_INTERPOLATION_BILINEAR);
        double s = Math.max(W / (double) src.getWidth(), H / (double) src.getHeight());
        int w = (int) Math.ceil(src.getWidth() * s), h = (int) Math.ceil(src.getHeight() * s);
        g.drawImage(src, (W - w) / 2, (H - h) / 2, w, h, null);
        g.dispose();
        return img;
    }

    static BufferedImage flat(int rgb) {
        BufferedImage img = new BufferedImage(W, H, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        g.setColor(new Color(rgb));
        g.fillRect(0, 0, W, H);
        g.dispose();
        return img;
    }

    public static void main(String[] a) throws Exception {
        String out = a[0];
        new File(out).mkdirs();
        List<BufferedImage> bgs = new ArrayList<>();
        List<String> names = new ArrayList<>();
        bgs.add(HudTest.scene()); names.add("made-up dusk");
        String list = System.getenv("HUD_BG");
        if (list != null && !list.isEmpty())
            for (String f : list.split("\\|")) { bgs.add(cover(javax.imageio.ImageIO.read(new File(f)))); names.add(new File(f).getName()); }
        bgs.add(flat(0xFFFFFF)); names.add("white");
        bgs.add(flat(0x000000)); names.add("black");

        HudFilm f = new HudFilm();
        f.m.battery(16, false);
        f.m.time(9, 58, false);
        // { ms, what }: the script
        final long[] at = { 600, 3000, 6500, 7500, 8500, 9500, 10500, 11500, 12500, 13500, 14500, 15500, 16500, 17500, 21500, 26000, 27500 };
        final String[] what = { "Basic (shown 250 ms later)", "Full (the same strip; temp and fps keep their places till they come)",
            "fps 118 (3 digits)", "fps 9 (1 digit)", "fps 60", "battery 15 (low: error)", "charging", "time 9:59", "time 10:00 (12 h: wider)",
            "temp 100", "temp 71", "fps 120", "not charging, 82%", "game paused: no frame-rate reports (stale after 2.5 s)",
            "another game, with no frame-rate source: a new strip without it", "Off", "end" };
        int next = 0, n = 0, bg = 0;
        long bgAt = 0;
        try (PrintWriter ev = new PrintWriter(new File(out, "events.csv"))) {
            ev.println("frame,ms,event");
            for (int i = 0; ; i++) {
                long ms = Math.round(i * 1000.0 / 60);
                long now = 1_000_000 + ms;
                while (next < at.length && at[next] <= ms) {
                    ev.println(n + "," + ms + "," + what[next]);
                    switch (next) {
                        case 0: f.setMode(HudModel.BASIC, now); break;
                        case 1: f.setMode(HudModel.FULL, now); break;
                        case 2: f.fpsValue = 118.4f; break;
                        case 3: f.fpsValue = 9.2f; break;
                        case 4: f.fpsValue = 60f; break;
                        case 5: f.m.battery(15, false); break;
                        case 6: f.m.battery(15, true); break;
                        case 7: f.m.time(9, 59, false); break;
                        case 8: f.m.time(10, 0, false); break;
                        case 9: f.temp = 100; f.m.temp(100); break;
                        case 10: f.temp = 71; f.m.temp(71); break;
                        case 11: f.fpsValue = 120f; break;
                        case 12: f.m.battery(82, false); break;
                        case 13: f.fpsUntil = now; break;
                        case 14: f.fpsSource = false; f.fpsUntil = Long.MAX_VALUE; f.newGame(now); break;
                        case 15: f.setMode(HudModel.OFF, now); break;
                        default: break;
                    }
                    next++;
                }
                android.os.SystemClock.now = now;
                f.advance(now);
                f.frame();
                if (ms - bgAt >= 2600) { bg = (bg + 1) % bgs.size(); bgAt = ms; ev.println(n + "," + ms + ",background " + names.get(bg)); }
                // the frame: the top screen's top-right corner, the game (the dusk one pans) and the strip's window
                BufferedImage img = new BufferedImage(CROP_W, CROP_H, BufferedImage.TYPE_INT_RGB);
                Graphics2D g = img.createGraphics();
                int pan = bg == 0 ? (int) ((ms - bgAt) / 4) : 0;
                g.drawImage(bgs.get(bg), -(W - CROP_W) + pan, 0, null);
                if (pan > 0) g.drawImage(bgs.get(bg), -(W - CROP_W) + pan - W, 0, null);
                int mg = Math.round(HudView.MARGIN * HudTest.DP);
                if (f.fadingLayer != null) g.drawImage(f.fadingLayer, CROP_W - mg - f.fadingLayer.getWidth(), mg, null);
                if (f.layer != null) g.drawImage(f.layer, CROP_W - mg - f.layer.getWidth(), mg, null);
                g.dispose();
                javax.imageio.ImageIO.write(img, "png", new File(out, String.format("frame-%04d.png", n++)));
                if (ms >= at[at.length - 1]) break;
            }
        }
        System.out.println(n + " frames at 60 fps, " + f.redraws + " redraws of the strip, in " + out);
    }
}
