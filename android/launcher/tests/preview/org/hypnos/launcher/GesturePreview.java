package org.hypnos.launcher;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.os.SystemClock;
import android.view.View;

import java.awt.Color;
import java.awt.Graphics2D;
import java.awt.image.BufferedImage;
import java.io.File;
import java.lang.management.ManagementFactory;
import java.util.ArrayList;
import java.util.List;

/**
 * The window gestures' feedback (GestureView, driven through EdgeGesture as Gestures.java drives them on a device) on a
 * PC, through the same Java2D stand-ins as Preview (tests/preview/shim, never packaged). docs/gaming-lineage/gestures.md.
 *   alloc            GestureView.onDraw allocates 0 bytes per frame through a pull, a carry, a throw out and in, a
 *                    minimize into the tray, the tray coming out, the pad's selection and a cancel; and asks for no
 *                    frame once idle. Run with -Xint.
 *   control          the same with an allocating text measure: the count sees allocations.
 *   contrast         the chips' and the TV hint's text on their surfaces, 4.5:1 or more in both palettes.
 *   render <dir> [<media>]   gestures-*.png: both screens composed as the Thor is held (top above bottom, a 24 px
 *                    hinge): the handle, an app carried towards the other screen (it glows), mid-throw, mid-minimize,
 *                    the tray with the pad's selection, heading for the TV. With <media>, the apps' pictures come
 *                    from that folder (<System>/<Title>.snap.png) and the files are named -media.
 *   film <dir> [<media>]     a throw from the bottom screen to the top one, at 60 fps, numbered PNGs.
 *   film-pad <dir>   the pad's moves (Thor + Up, then Thor + Left) at 60 fps, numbered PNGs.
 *   film-all <dir> [<media>] every gesture and pad move, at 60 fps. The films take film.palette=blue (the blue system
 *                    palette); what is under an overlay changing crossfades there (the system's transition's stand-in).
 * Host renders of the real onDraw with made-up or your own pictures: not device screenshots.
 */
public final class GesturePreview {
    static final int TOP_W = Preview.TOP_W, TOP_H = Preview.TOP_H, BOT_W = Preview.BOTTOM_W, BOT_H = Preview.BOTTOM_H;
    static final float DP = Preview.DENSITY;
    static final int HINGE = 24, FPS = 60;
    static final long FRAME60 = 1_000_000_000L / FPS;
    /** the bottom screen's navigation bar (48dp) */
    static final float NAV = 48 * DP;

    static File media;
    static String suffix = "";

    // ---- the scene: the two screens, what is under the overlays, the overlays ------------------------------------------
    static final class Scene {
        final Tokens tk;
        final GestureView top, bottom;
        final EdgeGesture gTop, gBottom;
        BufferedImage underTop, underBottom;
        /** (the films' stand-in for the system's transition when what is under an overlay changes) */
        final Under fadeTop = new Under(), fadeBottom = new Under();
        final List<Tile> apps = new ArrayList<>(), icons = new ArrayList<>();
        final Tray tray = new Tray();
        final Tile[] chips = new Tile[Tray.MAX];

        Scene(Tokens tk) {
            this.tk = tk;
            top = new GestureView(new Context(), tk, DP, EdgeGesture.HINGE_BOTTOM);
            bottom = new GestureView(new Context(), tk, DP, EdgeGesture.HINGE_TOP);
            top.hostLayout(TOP_W, TOP_H);
            bottom.hostLayout(BOT_W, BOT_H);
            bottom.insets(0, NAV);
            gTop = new EdgeGesture(DP).size(TOP_W, TOP_H, EdgeGesture.HINGE_BOTTOM);
            gBottom = new EdgeGesture(DP).size(BOT_W, BOT_H, EdgeGesture.HINGE_TOP);
            gBottom.sides = true;
            gBottom.farInset = NAV;
            String[][] made = { { "Peel Quest: The Golden Bunch", "Disc Station" }, { "Mango Kart Turbo", "Pocket Dual" },
                { "Monkey Puzzle League", "Super 16" }, { "Canopy Tactics", "Pocket Dual" }, { "Starfruit Racer", "Disc Station" },
                { "Browser", null }, { "Files", null } };
            if (media != null) {
                for (String s : Preview.sorted(media, true))
                    for (String g : Preview.sorted(new File(media, s), false)) {
                        File snap = new File(new File(media, s), g + ".snap.png");
                        if (!snap.isFile() || apps.size() >= 5 || countSystem(s) >= 2) continue;
                        Tile t = new Tile(g, s, null);
                        t.image = Preview.load(snap, BOT_W, BOT_H);
                        apps.add(t);
                        Tile i = new Tile(g, null, null);
                        i.image = Preview.load(new File(new File(media, s), g + ".png"), 96, 96);
                        icons.add(i);
                    }
            }
            for (String[] m : made) {
                if (apps.size() >= 7) break;
                Tile t = new Tile(m[0], m[1], null);
                t.image = Preview.art(m[0] + " snap", 1240, 1080);
                apps.add(t);
                Tile i = new Tile(m[0], null, null);
                i.image = m[1] == null ? Preview.icon(m[0], 96) : Preview.art(m[0], 96, 96);
                icons.add(i);
            }
        }

        /** the system has moved the task (Gestures.moved): both screens' cards stop waiting for it */
        void moved() { top.taskMoved(); bottom.taskMoved(); }

        int countSystem(String s) { int n = 0; for (Tile t : apps) if (s.equals(t.subtitle)) n++; return n; }

        /** the chips' tiles by task, kept as Gestures keeps them (a name is cut once, at its first frame) */
        final java.util.Map<Integer, Tile> chipTiles = new java.util.HashMap<>();

        /** the tray's chips from the model, as Gestures makes them */
        void chips() {
            for (int i = 0; i < tray.size(); i++) {
                Tray.Chip c = tray.get(i);
                String where = c.display == 0 ? "Top screen" : "Bottom screen";
                Tile t = chipTiles.get(c.taskId);
                if (t == null || !where.equals(t.subtitle)) {
                    t = new Tile(c.label, where, null);
                    t.image = icons.get(c.taskId).image;
                    chipTiles.put(c.taskId, t);
                }
                chips[i] = t;
            }
            bottom.chips(chips, tray.size());
        }

        void frame(Canvas topC, Canvas botC) {
            SystemClock.now += FRAME60;
            top.hostDraw(topC);
            bottom.hostDraw(botC);
        }
    }

    /** an app's picture as the screen under the overlay */
    static BufferedImage under(Tile app, int w, int h) {
        BufferedImage img = new BufferedImage(w, h, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        Canvas c = new Canvas(g, w, h);
        Draw d = new Draw(Tokens.fallback(), DP, 1f);
        d.art(c, app, 0, 0, w, h, 0, 0);
        g.dispose();
        return img;
    }

    /** the launcher's own screens (the real TopView and BottomView, settled) as what is under the overlays */
    static BufferedImage launcher(Tokens tk, boolean topScreen) {
        View v = topScreen ? Preview.top(tk, true, true) : Preview.bottom(tk, true, false);
        Preview.settle(v);
        int w = topScreen ? TOP_W : BOT_W, h = topScreen ? TOP_H : BOT_H;
        BufferedImage img = new BufferedImage(w, h, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        SystemClock.now += FRAME60;
        v.hostDraw(new Canvas(g, w, h));
        g.dispose();
        return img;
    }

    /** both screens as the Thor is held: the top above the bottom, centred, a thin dark hinge between */
    static BufferedImage compose(Scene s) {
        int fw = TOP_W, fh = TOP_H + HINGE + BOT_H, bx = (TOP_W - BOT_W) / 2, by = TOP_H + HINGE;
        BufferedImage img = new BufferedImage(fw, fh, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        g.setColor(new Color(0x0C0C0E));
        g.fillRect(0, 0, fw, fh);
        BufferedImage t = screen(s.top, s.underTop, TOP_W, TOP_H, s.fadeTop), b = screen(s.bottom, s.underBottom, BOT_W, BOT_H, s.fadeBottom);
        g.drawImage(t, 0, 0, null);
        g.drawImage(b, bx, by, null);
        g.dispose();
        return img;
    }

    /** the films' palette: film.palette=blue, the blue system palette; else the HypnOS violet fallback */
    static Tokens filmTokens() { return Preview.tokens("blue".equals(System.getProperty("film.palette", "")) ? Preview.BLUE : null); }

    /**
     * What is under a screen's overlay changing (the system moving a task, the home coming forward): on a device that
     * is the window manager's own transition, never a single-frame cut; the films stand in for it with a crossfade
     * (Material's effects spring, default speed) from the picture before, so the analyser's pops are the views' own.
     */
    static final class Under {
        BufferedImage shown, before;
        long at;
        BufferedImage draw(Graphics2D g, BufferedImage now) {
            if (now != shown) {
                before = shown;
                shown = now;
                at = SystemClock.now;
            }
            if (now != null) g.drawImage(now, 0, 0, null);
            if (before != null) {
                float p = Spring.at((SystemClock.now - at) / 1e9f, Tokens.EFFECTS_DEFAULT);
                if (p >= 0.999f) before = null;
                else {
                    g.setComposite(java.awt.AlphaComposite.getInstance(java.awt.AlphaComposite.SRC_OVER, 1f - p));
                    g.drawImage(before, 0, 0, null);
                    g.setComposite(java.awt.AlphaComposite.SrcOver);
                }
            }
            return now;
        }
    }

    static BufferedImage screen(GestureView v, BufferedImage under, int w, int h) { return screen(v, under, w, h, null); }

    static BufferedImage screen(GestureView v, BufferedImage under, int w, int h, Under fade) {
        BufferedImage img = new BufferedImage(w, h, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        if (fade != null) fade.draw(g, under);
        else if (under != null) g.drawImage(under, 0, 0, null);
        v.hostDraw(new Canvas(g, w, h));
        g.dispose();
        return img;
    }

    static void save(BufferedImage img, String dir, String name) throws Exception {
        File f = new File(dir, "gestures-" + name + suffix + ".png");
        javax.imageio.ImageIO.write(img, "png", f);
        System.out.println(f);
    }

    // ---- driving it as Gestures.java does ------------------------------------------------------------------------------
    static final Canvas NONE = new Canvas(null, 0, 0);
    static long ms;		// the gesture clock (ms)

    static void frames(Scene s, int n) { for (int i = 0; i < n; i++) { ms += 1000 / FPS; s.frame(NONE, NONE); } }

    /** a finger lands on the bottom screen's hinge strip */
    static void land(Scene s, float x, float y) {
        s.gBottom.down(x, y, ms);
        s.bottom.touch(x);
    }

    /** the finger moves; returns what EdgeGesture said (and does what Gestures does with it) */
    static int moveTo(Scene s, Tile app, Tile icon, float x, float y) {
        EdgeGesture g = s.gBottom;
        int r = g.move(x, y, ms);
        if (r == EdgeGesture.GRABBED) s.bottom.lift(app, icon, g.x0, g.depth(g.y0));
        if (g.state == EdgeGesture.CARRY) {
            int heading = g.heading(ms);
            s.bottom.carry(x, y, g.lift(), heading);
            s.top.glow(heading == EdgeGesture.THROW);
        } else s.bottom.pull(x, Math.max(0f, g.depth(y) - g.depth(g.y0)) / (EdgeGesture.GRAB * DP));
        return r;
    }

    /** a straight finger path over a time, a frame per sample */
    static void path(Scene s, Tile app, Tile icon, float x0, float y0, float x1, float y1, int durMs) {
        int n = Math.max(1, durMs * FPS / 1000);
        for (int i = 1; i <= n; i++) {
            float f = i / (float) n;
            ms += 1000 / FPS;
            moveTo(s, app, icon, x0 + (x1 - x0) * f, y0 + (y1 - y0) * f);
            s.frame(NONE, NONE);
        }
    }

    /** the finger lets go: the outcome, done as Gestures does it (the move itself is the system's) */
    static int letGo(Scene s, Tile app, Tile icon, float x, float y) {
        EdgeGesture g = s.gBottom;
        float va = g.vAway(ms), vx = g.vSide(ms), vy = g.hinge == EdgeGesture.HINGE_TOP ? va : -va;	// (screen pixels/s)
        int r = g.up(x, y, ms);
        s.top.glow(false);
        switch (r) {
            case EdgeGesture.THROW:
                float sc = s.bottom.cardScale(), fx = s.bottom.cardX() + (TOP_W - BOT_W) / 2f;
                s.bottom.throwOut(vx, vy);
                s.top.throwIn(app, icon, sc, fx);
                break;
            case EdgeGesture.MINIMIZE:
                s.tray.add(s.apps.indexOf(app), app.title, app.title, 1, ms);
                s.chips();
                s.bottom.showTray(0);
                s.bottom.minimize();
                break;
            default:
                s.bottom.cancelCarry();
        }
        return r;
    }

    /** frames until a pad move's beat is over (GestureView.PAD_BEAT_MS at 60 fps) */
    static final int BEAT_FRAMES = (int) Math.ceil(GestureView.PAD_BEAT_MS * FPS / 1000.0);

    /** Thor + Up, as Gestures.padMove does it: the bottom screen's card lifts and leans to the hinge, the top glows */
    static void padUp(Scene s, Tile app, Tile icon) {
        s.bottom.padLift(app, icon, EdgeGesture.THROW);
        s.top.glow(true);
    }

    /** ...and a beat later goes through the hinge, as a flick would send it, into the top screen */
    static void padUpThrow(Scene s, Tile app, Tile icon) {
        s.top.glow(false);
        float sc = s.bottom.cardScale(), fx = s.bottom.cardX() + (TOP_W - BOT_W) / 2f;
        s.bottom.padThrow();
        s.top.throwIn(app, icon, sc, fx);
    }

    /** Thor + Left, as Gestures.padSwap: both cards lift and lean to the hinge, both screens glow */
    static void padSwap(Scene s, Tile topApp, Tile topIcon, Tile botApp, Tile botIcon) {
        s.top.glow(true); s.bottom.glow(true);
        s.top.padLift(topApp, topIcon, EdgeGesture.SWAP);
        s.bottom.padLift(botApp, botIcon, EdgeGesture.SWAP);
    }

    /** ...both leave through the hinge (each card comes in on the other screen a beat later: padSwapIn) */
    static float[] padSwapOut(Scene s) {
        float[] sc = { s.top.cardScale(), s.bottom.cardScale() };
        s.top.glow(false); s.bottom.glow(false);
        s.top.padThrow(); s.bottom.padThrow();
        return sc;
    }

    static void padSwapIn(Scene s, float[] sc, Tile topApp, Tile topIcon, Tile botApp, Tile botIcon) {
        s.top.throwIn(botApp, botIcon, sc[1], TOP_W / 2f);
        s.bottom.throwIn(topApp, topIcon, sc[0], BOT_W / 2f);
    }

    // ---- render ----------------------------------------------------------------------------------------------------------
    static void render(String dir) throws Exception {
        new File(dir).mkdirs();
        Tokens tk = Preview.tokens(null);
        BufferedImage home = launcher(tk, true), homeBottom = launcher(tk, false);

        // 1. the handle: a finger has just landed on the bottom screen's hinge edge and starts to pull
        Scene s = new Scene(tk);
        Tile game = s.apps.get(0), icon = s.icons.get(0);
        s.underTop = home;
        s.underBottom = under(game, BOT_W, BOT_H);
        land(s, 700, 18);
        frames(s, 6);
        path(s, game, game, 700, 18, 704, 18 + 16 * DP, 90);
        save(compose(s), dir, "handle");

        // 2. carried towards the top screen: lifted, then heading back to the hinge (the top screen glows)
        s = new Scene(tk);
        game = s.apps.get(0); icon = s.icons.get(0);
        s.underTop = home;
        s.underBottom = under(game, BOT_W, BOT_H);
        land(s, 620, 18);
        path(s, game, icon, 620, 18, 640, 560, 420);
        frames(s, 12);
        path(s, game, icon, 640, 560, 660, 300, 130);
        save(compose(s), dir, "carry");

        // 3. mid-throw: let go flicking up; the card leaves the bottom screen and enters the top one
        letGo(s, game, icon, 660, 300);
        frames(s, 5);
        save(compose(s), dir, "throw");

        // 4. mid-minimize: two apps already in the tray, a third pulled past half and let go
        s = new Scene(tk);
        s.tray.add(2, s.apps.get(2).title, s.apps.get(2).title, 0, 1);
        s.tray.add(3, s.apps.get(3).title, s.apps.get(3).title, 1, 2);
        s.chips();
        game = s.apps.get(1); icon = s.icons.get(1);
        s.underTop = under(s.apps.get(4), TOP_W, TOP_H);
        s.underBottom = under(game, BOT_W, BOT_H);
        land(s, 600, 18);
        path(s, game, icon, 600, 18, 610, 760, 450);
        frames(s, 4);
        s.underBottom = homeBottom;		// (the system brings the bottom screen's home forward at the release)
        letGo(s, game, icon, 610, 760);
        frames(s, 5);
        save(compose(s), dir, "minimize");

        // 5. the tray, pulled up with Thor + R1, R1 again: the pad's selection on the second chip
        s = new Scene(tk);
        for (int i = 5; i >= 1; i--) s.tray.add(i, s.apps.get(i).title, s.apps.get(i).title, i % 2, i);
        s.chips();
        s.underTop = under(s.apps.get(0), TOP_W, TOP_H);
        s.underBottom = homeBottom;
        s.tray.open();
        s.bottom.showTray(0);
        s.bottom.select(0);
        frames(s, 30);
        s.tray.next();
        s.bottom.select(s.tray.selectedIndex());
        frames(s, 40);
        save(compose(s), dir, "tray");

        // 6. a TV is connected: the app carried sideways heads for it
        s = new Scene(tk);
        s.gBottom.tv = true;
        game = s.apps.get(3); icon = s.icons.get(3);
        s.underTop = home;
        s.underBottom = under(game, BOT_W, BOT_H);
        land(s, 500, 18);
        path(s, game, icon, 500, 18, 520, 520, 380);
        path(s, game, icon, 520, 520, 980, 540, 110);
        frames(s, 12); // (the finger rests there: the hint settles)
        save(compose(s), dir, "tv");

        // 7. Thor + Up: the bottom screen's app lifts as a touch would lift it, leaning to the hinge, the top glowing;
        // then mid-throw, a beat later
        s = new Scene(tk);
        game = s.apps.get(2); icon = s.icons.get(2);
        s.underTop = home;
        s.underBottom = under(game, BOT_W, BOT_H);
        padUp(s, game, icon);
        frames(s, BEAT_FRAMES - 1);
        save(compose(s), dir, "pad-up-lift");
        padUpThrow(s, game, icon);
        frames(s, 6);
        save(compose(s), dir, "pad-up-throw");

        // 8. Thor + Left: both apps lift and lean to the hinge, both screens glow
        s = new Scene(tk);
        Tile a0 = s.apps.get(0), i0 = s.icons.get(0), a1 = s.apps.get(1), i1 = s.icons.get(1);
        s.underTop = under(a0, TOP_W, TOP_H);
        s.underBottom = under(a1, BOT_W, BOT_H);
        padSwap(s, a0, i0, a1, i1);
        frames(s, BEAT_FRAMES - 1);
        save(compose(s), dir, "pad-swap-lift");
        float[] sc = padSwapOut(s);
        frames(s, BEAT_FRAMES);
        padSwapIn(s, sc, a0, i0, a1, i1);
        frames(s, 8);
        save(compose(s), dir, "pad-swap-cross");
    }

    // ---- film: Thor + Up, then Thor + Left, at 60 fps ----------------------------------------------------------------------
    static void filmPad(String dir) throws Exception {
        File out = new File(dir);
        out.mkdirs();
        File[] old = out.listFiles();
        if (old != null) for (File f : old) if (f.getName().matches("frame-\\d+\\.png")) f.delete();
        Tokens tk = filmTokens();
        BufferedImage home = launcher(tk, true), homeBottom = launcher(tk, false);
        Scene s = new Scene(tk);
        Tile a0 = s.apps.get(0), i0 = s.icons.get(0), a2 = s.apps.get(2), i2 = s.icons.get(2);
        s.underTop = home;
        s.underBottom = under(a2, BOT_W, BOT_H);
        int[] n = { 0 };
        Runnable shot = () -> {
            SystemClock.now += FRAME60;
            try { javax.imageio.ImageIO.write(compose(s), "png", new File(out, String.format("frame-%04d.png", n[0]++))); }
            catch (Exception e) { throw new RuntimeException(e); }
        };
        for (int i = 0; i < 20; i++) shot.run();
        padUp(s, a2, i2);										// Thor + Up
        for (int i = 0; i < BEAT_FRAMES; i++) shot.run();
        padUpThrow(s, a2, i2);
        for (int i = 0; i < 70; i++) {
            // (the system has moved the task, sent as the card went)
            if (i == 14) { s.underBottom = homeBottom; s.underTop = under(a2, TOP_W, TOP_H); s.moved(); }
            shot.run();
        }
        s.underBottom = under(a0, BOT_W, BOT_H);					// (another app on the bottom screen)
        for (int i = 0; i < 20; i++) shot.run();
        padSwap(s, a2, i2, a0, i0);								// Thor + Left
        for (int i = 0; i < BEAT_FRAMES; i++) shot.run();
        float[] sc = padSwapOut(s);
        for (int i = 0; i < BEAT_FRAMES; i++) {
            // (the system has swapped the apps, asked as the cards went)
            if (i == 8) { s.underTop = under(a0, TOP_W, TOP_H); s.underBottom = under(a2, BOT_W, BOT_H); s.moved(); }
            shot.run();
        }
        padSwapIn(s, sc, a2, i2, a0, i0);
        for (int i = 0; i < 80; i++) shot.run();
        System.out.println(n[0] + " frames at " + FPS + " fps in " + out);
    }

    // ---- film-all: every gesture and pad move, at 60 fps (both screens as held) ---------------------------------------
    /** film-all's frames: the gesture clock and the views' clock on by one 60 fps frame, then both screens saved */
    static int filmNo;
    static File filmDir;
    static void shot(Scene s) {
        ms += 1000 / FPS;
        SystemClock.now += FRAME60;
        try { javax.imageio.ImageIO.write(compose(s), "png", new File(filmDir, String.format("frame-%04d.png", filmNo++))); }
        catch (Exception e) { throw new RuntimeException(e); }
    }
    static void shots(Scene s, int n) { for (int i = 0; i < n; i++) shot(s); }

    /** a finger on a screen's hinge strip, as Gestures.stripTouch feeds it (g, v: that screen's; o: the other's) */
    static void fDown(EdgeGesture g, GestureView v, float x, float y) { g.down(x, y, ms); v.touch(x); }
    static void fMove(Scene s, EdgeGesture g, GestureView v, GestureView o, Tile app, Tile icon, float x, float y) {
        int r = g.move(x, y, ms);
        if (r == EdgeGesture.GRABBED) v.lift(app, icon, g.x0, g.depth(g.y0));
        else if (r == EdgeGesture.LET_GO) v.release();
        else if (r == EdgeGesture.TRAY) { s.tray.open(); s.chips(); s.bottom.showTray(g.traySide); s.bottom.select(-1); }
        if (g.state == EdgeGesture.CARRY) {
            int heading = g.heading(ms);
            v.carry(x, y, g.lift(), heading);
            o.glow(heading == EdgeGesture.THROW || heading == EdgeGesture.SWAP);
        } else if (g.state == EdgeGesture.ARMED) v.pull(x, Math.max(0f, g.depth(y) - g.depth(g.y0)) / (EdgeGesture.GRAB * DP));
    }
    /** a finger path (eased out or straight), a frame per sample */
    static void fPath(Scene s, EdgeGesture g, GestureView v, GestureView o, Tile app, Tile icon, float x0, float y0, float x1, float y1, int frames, boolean ease) {
        for (int i = 1; i <= frames; i++) {
            float f = i / (float) frames, e = ease ? 1f - (1f - f) * (1f - f) : f;
            fMove(s, g, v, o, app, icon, x0 + (x1 - x0) * e, y0 + (y1 - y0) * e);
            shot(s);
        }
    }
    /** every finger up: Gestures.letGo's outcome, on the views (ow: the other screen's width, for the throw's x) */
    static int fUp(Scene s, EdgeGesture g, GestureView v, GestureView o, Tile app, Tile icon, float x, float y, int ow) {
        boolean carried = g.state == EdgeGesture.CARRY;
        float va = g.vAway(ms), vx = g.vSide(ms), vy = g.hinge == EdgeGesture.HINGE_TOP ? va : -va;
        int r = g.up(x, y, ms);
        o.glow(false);
        if (!carried) { v.release(); return r; }
        switch (r) {
            case EdgeGesture.THROW: case EdgeGesture.SWAP: {
                float sc = v.cardScale(), fx = v.cardX() + (ow - v.getWidth()) / 2f;
                v.throwOut(vx, vy);
                o.throwIn(app, icon, sc, fx);
                return r;
            }
            case EdgeGesture.MINIMIZE:
                s.tray.add(s.apps.indexOf(app), app.title, app.title, v == s.top ? 0 : 1, ms);
                s.chips();
                s.bottom.showTray(0);
                if (v == s.bottom) v.minimize(); else v.vanish();
                return r;
            case EdgeGesture.TV:
                v.throwSide(vx < 0 ? -1 : 1, vx, vy);
                return r;
            default:
                v.cancelCarry();
                return r;
        }
    }
    /** a touch on the shown tray (Gestures.trayTouch): a chip restored, or flicked down and closed; else the tray goes */
    static void trayTap(Scene s, float x, float y0, float y1) {
        int i = s.bottom.chipAt(x, y0);
        if (i < 0) { s.bottom.hideTray(); return; }
        Tray.Chip c = s.tray.get(i);
        s.tray.remove(c.taskId);
        s.chips();
        if (y1 - y0 > 24 * DP) { s.bottom.select(-1); if (s.tray.isEmpty()) s.bottom.hideTray(); }	// (flicked down: closed)
        else s.bottom.hideTray();	// (restored: the tray goes)
    }

    /** chip i's centre on the shown tray (found by probing chipAt over the sheet) */
    static float[] chipCentre(Scene s, int i) {
        float top = s.bottom.sheetTop();
        for (float y = top; y < BOT_H; y += 4) for (float x = 0; x < BOT_W; x += 8)
            if (s.bottom.chipAt(x, y) == i) return new float[] { x + 100, y + 40 };
        return new float[] { -1, -1 };
    }

    /**
     * FILM-ALL <dir> [<media>]: the gestures as a player meets them, one after another: a tap on the hinge strip (the
     * handle, let go), a drag along it (let go), a pull let go short (the card springs back), a carry past half
     * minimized into the tray (its slot opening, the chip settling), the tray going; a side swipe bringing it out, a
     * chip tapped (restored), the tray again from the other side and a chip flicked down (closed), a tap above it; a
     * throw from the top screen down to the bottom one; two fingers pulled (a swap); a sideways flick to a TV; then the
     * pad: Thor + Down, Thor + Right (the TV), Thor + L1 (minimize on the top screen: the card vanishes, the tray below
     * shows it), Thor + R1 (the tray with the selection), R1, R1, L1, X (closed), B (away).
     * film.palette=blue: the blue system palette.
     */
    static void filmAll(String dir) throws Exception {
        filmDir = new File(dir);
        filmDir.mkdirs();
        File[] old = filmDir.listFiles();
        if (old != null) for (File f : old) if (f.getName().matches("frame-\\d+\\.png")) f.delete();
        filmNo = 0;
        Tokens tk = filmTokens();
        BufferedImage home = launcher(tk, true), homeBottom = launcher(tk, false);
        Scene s = new Scene(tk);
        GestureView T = s.top, B = s.bottom;
        EdgeGesture gT = s.gTop, gB = s.gBottom;
        Tile a0 = s.apps.get(0), i0 = s.icons.get(0), a1 = s.apps.get(1), i1 = s.icons.get(1),
            a3 = s.apps.get(3), i3 = s.icons.get(3), a4 = s.apps.get(4), i4 = s.icons.get(4);
        s.underTop = under(a4, TOP_W, TOP_H);
        s.underBottom = under(a0, BOT_W, BOT_H);
        // (two apps already minimized earlier)
        s.tray.add(5, s.apps.get(5).title, s.apps.get(5).title, 0, 1);
        s.tray.add(6, s.apps.get(6).title, s.apps.get(6).title, 1, 2);
        s.chips();
        shots(s, 20);
        // 1. a tap on the hinge strip: the handle shows and goes
        fDown(gB, B, 400, 18); shots(s, 8);
        fUp(s, gB, B, T, a0, i0, 400, 18, TOP_W); shots(s, 24);
        // 2. a drag along the strip: let go (the game keeps the touch)
        fDown(gB, B, 300, 20); shots(s, 3);
        fPath(s, gB, B, T, a0, i0, 300, 20, 560, 26, 14, false); shots(s, 6);
        fUp(s, gB, B, T, a0, i0, 560, 26, TOP_W); shots(s, 24);
        // 3. a pull let go short: the card springs back
        fDown(gB, B, 620, 18); shots(s, 4);
        fPath(s, gB, B, T, a0, i0, 620, 18, 640, 360, 26, true); shots(s, 30);
        fUp(s, gB, B, T, a0, i0, 640, 360, TOP_W); shots(s, 45);
        // 4. carried past half and let go: minimized into the tray (its slot opens), the tray going after a while
        fDown(gB, B, 600, 18); shots(s, 4);
        fPath(s, gB, B, T, a0, i0, 600, 18, 620, 760, 34, true); shots(s, 20);
        s.underBottom = homeBottom;	// (the system brings the bottom screen's home forward at the release)
        fUp(s, gB, B, T, a0, i0, 620, 760, TOP_W); shots(s, 120);
        B.hideTray(); shots(s, 50);
        // 5. a swipe in from the right edge: the tray from that side; a chip tapped: restored (the tray goes)
        gB.down(BOT_W - 10, 600, ms); shot(s);
        for (int i = 1; i <= 6; i++) { fMove(s, gB, B, T, a0, i0, BOT_W - 10 - 18 * i, 602); shot(s); }
        gB.up(BOT_W - 118, 602, ms);
        shots(s, 60);
        { float[] r = chipCentre(s, 1); trayTap(s, r[0], r[1], r[1]); }
        s.underBottom = under(s.apps.get(6), BOT_W, BOT_H);	// (restored where it came from)
        shots(s, 50);
        // ...the tray again from the left edge; a chip flicked down: closed; a tap above the sheet: away
        s.underBottom = homeBottom;
        gB.down(10, 600, ms); shot(s);
        for (int i = 1; i <= 6; i++) { fMove(s, gB, B, T, a0, i0, 10 + 18 * i, 598); shot(s); }
        gB.up(118, 598, ms);
        shots(s, 50);
        { float[] r = chipCentre(s, 0); trayTap(s, r[0], r[1], r[1] + 120); }
        shots(s, 40);
        trayTap(s, 600, 300, 300);
        shots(s, 50);
        // 6. a throw from the top screen down to the bottom one (its hinge is its bottom edge)
        fDown(gT, T, 960, TOP_H - 18); shots(s, 4);
        fPath(s, gT, T, B, a4, i4, 960, TOP_H - 18, 940, TOP_H - 620, 30, true); shots(s, 12);
        fPath(s, gT, T, B, a4, i4, 940, TOP_H - 620, 930, TOP_H - 300, 7, false);
        fUp(s, gT, T, B, a4, i4, 930, TOP_H - 300, BOT_W);
        for (int i = 0; i < 80; i++) {
            if (i == 18) { s.underTop = home; s.underBottom = under(a4, BOT_W, BOT_H); s.moved(); }	// (the system moved it)
            shot(s);
        }
        // 7. two fingers pulled from the bottom screen's hinge edge: a swap (Gestures.letGo: the carried card out and in
        // on the top screen; the top screen's app in on the bottom one once the carried card has left it)
        s.underTop = under(a1, TOP_W, TOP_H);
        fDown(gB, B, 560, 18); gB.pointerDown(700, 16, ms); shots(s, 4);
        fPath(s, gB, B, T, a4, i4, 560, 18, 580, 420, 26, true); shots(s, 10);
        fPath(s, gB, B, T, a4, i4, 580, 420, 585, 180, 6, false);
        float swapScale = B.cardScale();
        fUp(s, gB, B, T, a4, i4, 585, 180, TOP_W);
        boolean otherIn = false;
        for (int i = 0; i < 80; i++) {
            // (the top app is on this screen as its card comes in: Gestures moves it first; the scrim holds it back)
            if (i == 18) { s.underBottom = under(a1, BOT_W, BOT_H); s.underTop = under(a4, TOP_W, TOP_H); s.moved(); }	// (swapped)
            if (!otherIn && !B.leaving()) { B.throwIn(a1, i1, swapScale, BOT_W / 2f); otherIn = true; }
            shot(s);
        }
        // 8. a TV connected: carried, then flicked sideways off the right edge
        gB.tv = true;
        fDown(gB, B, 500, 18); shots(s, 4);
        fPath(s, gB, B, T, a1, i1, 500, 18, 520, 480, 26, true); shots(s, 8);
        fPath(s, gB, B, T, a1, i1, 520, 480, 1000, 500, 7, false); shots(s, 2);
        fPath(s, gB, B, T, a1, i1, 1000, 500, 1060, 502, 1, false);
        fUp(s, gB, B, T, a1, i1, 1060, 502, TOP_W);
        for (int i = 0; i < 60; i++) { if (i == 18) { s.underBottom = homeBottom; s.moved(); } shot(s); }
        gB.tv = false;
        // 9. the pad: Thor + Down (the top screen's app down to the bottom one)
        T.padLift(a4, i4, EdgeGesture.THROW); B.glow(true);
        shots(s, BEAT_FRAMES);
        B.glow(false);
        { float sc = T.cardScale(), fx = T.cardX() + (BOT_W - TOP_W) / 2f; T.padThrow(); B.throwIn(a4, i4, sc, fx); }
        for (int i = 0; i < 70; i++) { if (i == 14) { s.underTop = home; s.underBottom = under(a4, BOT_W, BOT_H); s.moved(); } shot(s); }
        // 10. Thor + Right: the focused (bottom) app to the TV
        B.padLift(a4, i4, EdgeGesture.TV);
        shots(s, BEAT_FRAMES);
        B.throwSide(1, GestureView.PAD_FLING * DP, 0);
        for (int i = 0; i < 50; i++) { if (i == 14) { s.underBottom = homeBottom; s.moved(); } shot(s); }
        // 11. Thor + L1 with an app on the top screen: minimized; its card vanishes, the tray below shows its chip
        s.underTop = under(a3, TOP_W, TOP_H);
        shots(s, 10);
        T.padLift(a3, i3, EdgeGesture.MINIMIZE);
        shots(s, BEAT_FRAMES);
        s.tray.add(3, a3.title, a3.title, 0, ms);
        s.chips();
        B.showTray(0);
        T.vanish();
        for (int i = 0; i < 70; i++) { if (i == 10) s.underTop = home; shot(s); }
        B.hideTray(); shots(s, 40);
        // 12. Thor + R1: the tray with the pad's selection; R1, R1, L1; X closes the selected; B puts it away
        for (int i = 0; i < 3; i++) s.tray.add(i, s.apps.get(i).title, s.apps.get(i).title, i % 2, ms + i);
        s.chips();
        s.tray.open(); B.showTray(0); B.select(s.tray.selectedIndex()); shots(s, 40);
        s.tray.next(); B.select(s.tray.selectedIndex()); shots(s, 24);
        s.tray.next(); B.select(s.tray.selectedIndex()); shots(s, 24);
        s.tray.prev(); B.select(s.tray.selectedIndex()); shots(s, 30);
        { Tray.Chip c = s.tray.selection(); s.tray.remove(c.taskId); s.chips(); B.select(s.tray.selectedIndex()); }
        shots(s, 40);
        B.hideTray(); shots(s, 60);
        System.out.println(filmNo + " frames at " + FPS + " fps in " + dir);
    }

    // ---- film: a throw from the bottom screen to the top one, at 60 fps ---------------------------------------------------
    static void film(String dir) throws Exception {
        File out = new File(dir);
        out.mkdirs();
        File[] old = out.listFiles();
        if (old != null) for (File f : old) if (f.getName().matches("frame-\\d+\\.png")) f.delete();
        Tokens tk = filmTokens();
        BufferedImage home = launcher(tk, true), homeBottom = launcher(tk, false);
        Scene s = new Scene(tk);
        Tile game = s.apps.get(0), icon = s.icons.get(0);
        s.underTop = home;
        BufferedImage gameBottom = under(game, BOT_W, BOT_H), gameTop = under(game, TOP_W, TOP_H);
        s.underBottom = gameBottom;
        int[] n = { 0 };
        Runnable shot = () -> {
            SystemClock.now += FRAME60;	// (the views' clock: one 60 fps frame per shot)
            try { javax.imageio.ImageIO.write(compose(s), "png", new File(out, String.format("frame-%04d.png", n[0]++))); }
            catch (Exception e) { throw new RuntimeException(e); }
        };
        // rest, land, pull down slowly, hold, flick back up, let go, the throw, the app now on top
        for (int i = 0; i < 20; i++) { ms += 1000 / FPS; shot.run(); }
        land(s, 620, 18);
        for (int i = 0; i < 6; i++) { ms += 1000 / FPS; shot.run(); }
        float x = 620, y = 18;
        int pull = 30;
        for (int i = 1; i <= pull; i++) {
            float f = i / (float) pull, e = 1f - (1f - f) * (1f - f);
            ms += 1000 / FPS;
            moveTo(s, game, icon, 620 + 30 * e, 18 + 560 * e);
            shot.run();
        }
        x = 650; y = 578;
        for (int i = 0; i < 14; i++) { ms += 1000 / FPS; moveTo(s, game, icon, x, y); shot.run(); }
        int flick = 8;
        for (int i = 1; i <= flick; i++) {
            ms += 1000 / FPS;
            moveTo(s, game, icon, x + 10 * i / (float) flick, y - 300 * i / (float) flick);
            shot.run();
        }
        letGo(s, game, icon, x + 10, y - 300);
        boolean swapped = false;
        for (int i = 0; i < 80; i++) {
            ms += 1000 / FPS;
            // (the system has moved the task: on both screens at once, Gestures tells the views)
            if (!swapped && i == 18) { s.underBottom = homeBottom; s.underTop = gameTop; s.moved(); swapped = true; }
            shot.run();
        }
        System.out.println(n[0] + " frames at " + FPS + " fps in " + out);
    }

    // ---- the checks ----------------------------------------------------------------------------------------------------------
    static boolean bad;

    static void pair(String what, int fg, int bg) {
        float c = Draw.contrast(fg | 0xFF000000, bg | 0xFF000000);
        System.out.printf("  %-58s %5.2f:1%s%n", what, c, c < 4.5f ? "  FAIL" : "");
        if (c < 4.5f) bad = true;
    }

    static void contrast() {
        String[] names = { "fallback (violet)", "blue" };
        Tokens[] sets = { Preview.tokens(null), Preview.tokens(Preview.BLUE) };
        for (int i = 0; i < sets.length; i++) {
            Tokens t = sets[i];
            System.out.println("gestures, " + names[i]);
            pair("tray title: onSurface / surfaceContainer", t.onSurface, t.surfaceContainer);
            pair("tray count: onSurfaceVariant / surfaceContainer", t.onSurfaceVariant, t.surfaceContainer);
            pair("chip name: onSurface / surfaceContainerHighest", t.onSurface, t.surfaceContainerHighest);
            pair("chip screen: onSurfaceVariant / surfaceContainerHighest", t.onSurfaceVariant, t.surfaceContainerHighest);
            pair("selected chip: onSecondaryContainer / secondaryContainer", t.onSecondaryContainer, t.secondaryContainer);
            pair("TV hint: onPrimary / primary", t.onPrimary, t.primary);
            // a chip half-way into its focus (the colours mix on the ring's spring)
            int bg = Draw.mix(t.surfaceContainerHighest, t.secondaryContainer, 0.5f);
            pair("chip mid-focus: mixed text / mixed fill", Draw.mix(t.onSurface, t.onSecondaryContainer, 0.5f), bg);
            pair("chip mid-focus: mixed screen / mixed fill", Draw.mix(t.onSurfaceVariant, t.onSecondaryContainer, 0.5f), bg);
        }
        if (bad) { System.out.println("FAIL: contrast under 4.5:1"); System.exit(1); }
    }

    /** the allocation check over the whole vocabulary of feedback */
    static void alloc(boolean control) {
        Tokens tk = Preview.tokens(null);
        com.sun.management.ThreadMXBean mx = (com.sun.management.ThreadMXBean) ManagementFactory.getThreadMXBean();
        long id = Thread.currentThread().getId();
        Paint.realMetrics = false;
        Scene s = new Scene(tk);
        // warm up: the whole script once (class loading, the chips' names cut and kept)
        script(s, null, mx, id);
        settle(s);
        Paint.realMetrics = control;
        long[] totals = new long[3];
        script(s, totals, mx, id);
        Paint.realMetrics = false;
        settle(s);
        int before = s.top.animationFrames + s.bottom.animationFrames;
        SystemClock.now += 2_000_000_000L;
        s.frame(NONE, NONE);
        boolean stops = s.top.animationFrames + s.bottom.animationFrames == before && s.top.idle() && s.bottom.idle();
        System.out.println("GestureView.onDraw: " + totals[1] + " frames (" + totals[2] + " mid-animation), " + totals[0]
            + " bytes allocated, idle and no frame asked for once settled: " + stops);
        if (control) {
            if (totals[0] == 0) { System.out.println("FAIL: the control saw no allocation: the check is blind"); System.exit(1); }
            System.out.println("(control: allocations are seen when there are some)");
            return;
        }
        if (totals[0] != 0 || totals[2] < 100 || !stops) { System.out.println("FAIL: gestures allocation check"); System.exit(1); }
    }

    /**
     * CHECKS: the gestures' motion frame by frame: a carry let go short (cancelled), the scrim stays behind the card
     * until it covers the screen again (the app under it never shows beside its own picture); the tray's sheet changes
     * height on a spring when a chip goes (never a jump), and has no empty band for the pad's keys on a touch's tray.
     */
    static int run, failed;
    static void check(boolean ok, String what) { run++; if (!ok) { failed++; System.out.println("FAIL " + what); } }
    static void checks() {
        Scene s = new Scene(Preview.tokens(null));
        GestureView B = s.bottom;
        Tile app = s.apps.get(0), icon = s.icons.get(0);
        B.lift(app, icon, 600, 10);
        for (int i = 0; i < 30; i++) { B.carry(620, 300 + i * 4, 0.6f, EdgeGesture.CANCEL); s.frame(NONE, NONE); SystemClock.now += FRAME60; }
        float held = B.scrimShown(), worst = 1f;
        B.cancelCarry();
        for (int i = 0; i < 120; i++) {
            SystemClock.now += FRAME60;
            s.frame(NONE, NONE);
            if (B.cardScale() < 0.94f) worst = Math.min(worst, B.scrimShown() / held);
        }
        check(held > 0.9f && worst > 0.98f, "a cancelled carry: the scrim stays while the card is small (" + worst + " of it at worst)");
        settle(s);
        check(B.idle() && B.scrimShown() < 0.01f, "a cancelled carry: all gone once the card is back");
        // a swap's card thrown in (the app already under it): the scrim still up from the card that left holds the app
        // back while the new card is small, and goes as it covers the screen
        B.lift(app, icon, 600, 10);
        for (int i = 0; i < 30; i++) { B.carry(620, 300 + i * 4, 0.6f, EdgeGesture.CANCEL); s.frame(NONE, NONE); SystemClock.now += FRAME60; }
        float sLast = B.scrimShown(), sJump = 0, sSmall = 1f;
        B.throwIn(app, icon, 0.4f, 300);
        for (int i = 0; i < 120; i++) {
            SystemClock.now += FRAME60;
            s.frame(NONE, NONE);
            sJump = Math.max(sJump, Math.abs(B.scrimShown() - sLast));
            sLast = B.scrimShown();
            if (i >= 12 && B.cardScale() < 0.85f) sSmall = Math.min(sSmall, B.scrimShown());
        }
        check(sJump < 0.35f && sSmall > 0.6f, "a card thrown in: the scrim behind it never cut (" + sJump + " a frame at most), up while it is small ("
            + sSmall + ")");
        settle(s);
        check(B.idle() && B.scrimShown() < 0.01f, "a card thrown in: all gone once it has landed");
        // a throw: the screen it left keeps its scrim until the system has moved the app (its app is still under it),
        // and the card thrown in on the other screen stays until the app is there; both go once it is
        {
            Scene w = new Scene(Preview.tokens(null));
            GestureView T = w.top, Bo = w.bottom;
            Bo.lift(app, icon, 600, 10);
            for (int i = 0; i < 20; i++) { Bo.carry(620, 300 - i * 8, 0.6f, EdgeGesture.THROW); w.frame(NONE, NONE); }
            Bo.throwOut(0, -2400);
            T.throwIn(app, icon, Bo.cardScale(), TOP_W / 2f);
            float leastScrim = 1f;
            boolean cardStayed = true;
            for (int i = 0; i < 40; i++) {	// (well past the card's flight: the system is slow this time)
                w.frame(NONE, NONE);
                if (i > 20) { leastScrim = Math.min(leastScrim, Bo.scrimShown()); cardStayed &= !T.idle(); }
            }
            check(leastScrim > 0.9f && cardStayed, "a throw, the app not moved yet: the scrim stays where it was (" + leastScrim
                + " at least), the card thrown in stays over the other screen");
            w.moved();
            settle(w);
            check(Bo.idle() && T.idle(), "a throw, the app moved: the scrim and the card thrown in go");
            // ...and without word from the system, both give way after a while all the same
            Bo.lift(app, icon, 600, 10);
            for (int i = 0; i < 20; i++) { Bo.carry(620, 300 - i * 8, 0.6f, EdgeGesture.THROW); w.frame(NONE, NONE); }
            SystemClock.now += 2_000_000_000L;	// (well past the last word)
            Bo.throwOut(0, -2400);
            T.throwIn(app, icon, Bo.cardScale(), TOP_W / 2f);
            settle(w);
            check(Bo.idle() && T.idle(), "a throw the system never reports: both give way after GestureView.TASK_WAIT_MS");
            // a card thrown in comes to rest at full size without a last jump (its settling snap under a pixel)
            T.throwIn(app, icon, 0.4f, TOP_W / 2f);
            w.moved();
            float was = T.cardScale(), lastStep = 0;
            for (int i = 0; i < 120; i++) {
                w.frame(NONE, NONE);
                float step = Math.abs(T.cardScale() - was) * TOP_H;
                if (step > 0) lastStep = step;
                was = T.cardScale();
            }
            check(lastStep < 1f, "a card thrown in settles without a jump (its last step " + lastStep + " px)");
            // ...and never grows past the screen on its way (nor does a cancelled carry going back)
            float most = 0;
            T.throwIn(app, icon, 0.4f, TOP_W / 2f);
            for (int i = 0; i < 120; i++) { w.frame(NONE, NONE); most = Math.max(most, T.cardScale()); }
            Bo.lift(app, icon, 600, 10);
            for (int i = 0; i < 30; i++) { Bo.carry(620, 300 + i * 6, 0.7f, EdgeGesture.CANCEL); w.frame(NONE, NONE); }
            Bo.cancelCarry();
            for (int i = 0; i < 120; i++) { w.frame(NONE, NONE); most = Math.max(most, Bo.cardScale()); }
            check(most <= 1.0005f, "a card filling the screen (thrown in, a carry cancelled) never grows past it (" + most + " at most)");
        }
        // the tray: three chips, one goes; the sheet's height moves, it never jumps
        s.tray.add(1, s.apps.get(1).title, s.apps.get(1).title, 0, 1);
        s.tray.add(2, s.apps.get(2).title, s.apps.get(2).title, 1, 2);
        s.tray.add(3, s.apps.get(3).title, s.apps.get(3).title, 1, 3);
        s.chips();
        float sc0 = B.trayScrimShown(), scStep = 0, scLast = sc0;
        B.showTray(0);
        for (int i = 0; i < 40; i++) {
            SystemClock.now += FRAME60;
            s.frame(NONE, NONE);
            scStep = Math.max(scStep, Math.abs(B.trayScrimShown() - scLast));
            scLast = B.trayScrimShown();
        }
        settle(s);
        check(sc0 == 0f && Math.abs(B.trayScrimShown() - GestureView.TRAY_SCRIM) < 0.005f && scStep < 0.1f,
            "the tray: a scrim comes up behind its sheet with it (" + scStep + " a frame at most), what it cuts through reads as behind it");
        check(Math.abs(B.sheetDrawnTop() - B.sheetTop()) < 0.5f, "the tray at rest: drawn where it is laid out");
        float last = B.sheetDrawnTop(), jump = 0;
        s.tray.remove(s.tray.get(0).taskId);
        s.tray.remove(s.tray.get(0).taskId);
        s.chips();
        float want = B.sheetTop();
        for (int i = 0; i < 60; i++) {
            SystemClock.now += FRAME60;
            s.frame(NONE, NONE);
            jump = Math.max(jump, Math.abs(B.sheetDrawnTop() - last));
            last = B.sheetDrawnTop();
        }
        check(jump < 24 * DP && Math.abs(last - want) < 0.5f, "a chip gone: the sheet's height springs to its new one (" + jump + " px a frame at most)");
        float touchTop = B.sheetTop();
        B.select(0);
        check(B.sheetTop() < touchTop, "the pad's tray: a line for its keys under the chips; a touch's tray has none");
        B.select(-1);
        B.hideTray();
        float lastTop = B.sheetShownTop();
        for (int i = 0; i < 120 && !Float.isNaN(B.sheetShownTop()); i++) { lastTop = B.sheetShownTop(); SystemClock.now += FRAME60; s.frame(NONE, NONE); }
        check(lastTop >= BOT_H, "the tray put away: its sheet slides all the way off the screen before it goes (last drawn at "
            + lastTop + " of " + BOT_H + ")");
        settle(s);
        check(B.trayScrimShown() < 0.001f, "...and goes with it");
        System.out.println("GestureView: " + run + " checks, " + failed + " failed");
        if (failed != 0) System.exit(1);
    }

    static void settle(Scene s) {
        for (int i = 0; i < 600; i++) {
            int before = s.top.animationFrames + s.bottom.animationFrames;
            s.frame(NONE, NONE);
            if (s.top.animationFrames + s.bottom.animationFrames == before) return;
        }
        throw new IllegalStateException("the gesture views never settle");
    }

    /** measured frames: the input (outside the frames, as on a device) then frames counted one by one */
    static void measured(Scene s, int n, long[] totals, com.sun.management.ThreadMXBean mx, long id) {
        for (int i = 0; i < n; i++) {
            SystemClock.now += FRAME60;
            ms += 1000 / FPS;
            int before = s.top.animationFrames + s.bottom.animationFrames;
            long a = totals == null ? 0 : mx.getThreadAllocatedBytes(id);
            s.top.hostDraw(NONE);
            s.bottom.hostDraw(NONE);
            if (totals == null) continue;
            long b = mx.getThreadAllocatedBytes(id), probe = mx.getThreadAllocatedBytes(id) - b;
            if (b - a - probe > 0 && System.getenv("GESTURES_DEBUG") != null) System.out.println("frame " + totals[1] + ": " + (b - a - probe) + " bytes");
            totals[0] += Math.max(0, b - a - probe);
            totals[1]++;
            if (s.top.animationFrames + s.bottom.animationFrames > before) totals[2]++;
        }
    }

    static void script(Scene s, long[] totals, com.sun.management.ThreadMXBean mx, long id) {
        Tile game = s.apps.get(0), icon = s.icons.get(0);
        // a pull, a carry, a throw out (and in above)
        land(s, 620, 18);
        measured(s, 4, totals, mx, id);
        for (int i = 1; i <= 30; i++) { moveTo(s, game, icon, 620 + i, 18 + 18 * i); measured(s, 1, totals, mx, id); }
        for (int i = 1; i <= 8; i++) { moveTo(s, game, icon, 650, 558 - 35 * i); measured(s, 1, totals, mx, id); }
        letGo(s, game, icon, 650, 278);
        measured(s, 60, totals, mx, id);
        // a minimize into the tray
        land(s, 600, 18);
        for (int i = 1; i <= 30; i++) { moveTo(s, game, icon, 600, 18 + 25 * i); measured(s, 1, totals, mx, id); }
        letGo(s, game, icon, 600, 768);
        measured(s, 60, totals, mx, id);
        // the tray with the pad: open, next, next, prev; then away
        for (int i = 1; i <= 4; i++) s.tray.add(i, s.apps.get(i).title, s.apps.get(i).title, i % 2, i);
        s.chips();
        s.tray.open();
        s.bottom.showTray(-1);
        s.bottom.select(0);
        measured(s, 40, totals, mx, id);
        s.tray.next(); s.bottom.select(s.tray.selectedIndex()); measured(s, 20, totals, mx, id);
        s.tray.next(); s.bottom.select(s.tray.selectedIndex()); measured(s, 20, totals, mx, id);
        s.tray.prev(); s.bottom.select(s.tray.selectedIndex()); measured(s, 20, totals, mx, id);
        s.bottom.hideTray();
        measured(s, 40, totals, mx, id);
        // a pull let go short: back in place; a TV hint
        s.gBottom.tv = true;
        land(s, 500, 18);
        for (int i = 1; i <= 20; i++) { moveTo(s, game, icon, 500 + (i > 12 ? 50 * (i - 12) : 0), 18 + 20 * Math.min(i, 12)); measured(s, 1, totals, mx, id); }
        s.gBottom.tv = false;
        letGo(s, game, icon, 900, 258);
        measured(s, 60, totals, mx, id);
        s.tray.prune(new int[0], 0);
        s.chips();
        // the pad's moves: Thor + Up (lift, beat, throw out and in), Thor + Left (both lift, out, in)
        padUp(s, game, icon);
        measured(s, BEAT_FRAMES, totals, mx, id);
        padUpThrow(s, game, icon);
        measured(s, 60, totals, mx, id);
        Tile other = s.apps.get(1), otherIcon = s.icons.get(1);
        padSwap(s, game, icon, other, otherIcon);
        measured(s, BEAT_FRAMES, totals, mx, id);
        float[] sc = padSwapOut(s);
        measured(s, BEAT_FRAMES, totals, mx, id);
        padSwapIn(s, sc, game, icon, other, otherIcon);
        measured(s, 70, totals, mx, id);
    }

    public static void main(String[] a) throws Exception {
        SystemClock.now = 1_000_000_000L;
        String mode = a.length > 0 ? a[0] : "alloc";
        if (a.length > 2 && !a[2].isEmpty()) { media = new File(a[2]); Preview.media = media; suffix = "-media"; }
        if (mode.equals("render")) render(a[1]);
        else if (mode.equals("film")) film(a[1]);
        else if (mode.equals("film-pad")) filmPad(a[1]);
        else if (mode.equals("film-all")) filmAll(a[1]);
        else if (mode.equals("contrast")) contrast();
        else if (mode.equals("checks")) checks();
        else alloc(mode.equals("control"));
    }
}
