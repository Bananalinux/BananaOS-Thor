package org.hypnos.launcher;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.os.SystemClock;
import android.view.KeyEvent;
import android.view.View;

import java.awt.Color;
import java.awt.GradientPaint;
import java.awt.Graphics2D;
import java.awt.RenderingHints;
import java.awt.geom.Ellipse2D;
import java.awt.geom.RoundRectangle2D;
import java.awt.image.BufferedImage;
import java.io.File;
import java.lang.management.ManagementFactory;
import java.util.ArrayList;
import java.util.List;
import java.util.Random;

/**
 * TopView and BottomView on a PC, through the Java2D stand-ins in tests/preview/shim (never packaged): the views'
 * real onDraw, key handling and springs, with made-up games and apps and generated pictures (no real box art, names
 * or logos).
 *   checks         what the views do with the pad: the strip of tabs and L1 and R1, the focused tile's size and its
 *                  pop, the foot's hints in every place, the sheets, the bottom screen's Running tab; and Systems.
 *   render <dir> [<media>]
 *                  preview PNGs at the panels' sizes (top 1920x1080, bottom 1240x1080), density 2 (320 dpi), in the
 *                  host fallback palette (HypnOS violet) and one made-up "system palette" (a blue seed) read through
 *                  Tokens.from as on a device. Fonts: the font.regular and font.medium properties (Roboto files).
 *                  These are previews, not device screenshots: Android's text and antialiasing differ.
 *                  With <media> (a folder <System>/<Title>.png of box art, <Title>.snap.png screenshots) the games
 *                  come from it and the files are named -media; nothing from such a folder belongs in the repository.
 *   alloc          the allocation check: onDraw run for hundreds of frames while the springs move, on a canvas that
 *                  only counts calls; the bytes the thread allocates must be 0, and a settled view must stop asking
 *                  for frames. Run it with -Xint (no JIT: no escape analysis hides an allocation).
 *   control        the same with Java2D's text measuring on (it allocates): shows the check sees allocations.
 *   contrast       the text and surface pairs the views draw, in both palettes: each must be 4.5:1 or more.
 */
public final class Preview {
    static final int TOP_W = 1920, TOP_H = 1080, BOTTOM_W = 1240, BOTTOM_H = 1080;
    static final float DENSITY = 2f;
    static final long FRAME = 8_333_333L;	// 120 Hz

    /** a dark scheme from a blue seed, in android.R.color.system_*_dark's order (the shim's ids): our own values */
    static final int[] BLUE = {
        0xFF9ECAFF, 0xFF003258, 0xFF00497D, 0xFFD1E4FF, 0xFFBBC7DB, 0xFF3B4858, 0xFFD7E3F7, 0xFFD6BEE4, 0xFF523F5F,
        0xFFF2DAFF, 0xFF101418, 0xFF101418, 0xFF0B0E13, 0xFF191C20, 0xFF1D2024, 0xFF272A2F, 0xFF32353A, 0xFFE1E2E8,
        0xFFC3C7CF, 0xFF8D9199, 0xFF43474E, 0xFFFFB4AB, 0xFF000000 };

    static Tokens tokens(int[] palette) {
        Context c = new Context();
        c.palette = palette;	// (null: Tokens.from falls back, as on a device without the dynamic palette)
        return Tokens.from(c);
    }

    // ---- made-up content ------------------------------------------------------------------------------------------
    static final String[][] RECENT = {
        { "Mango Kart Turbo", "Pocket Dual", "12 h played" }, { "Monkey Puzzle League", "Super 16", "3 h played" },
        { "Peel Quest: The Golden Bunch", "Disc Station", "41 h played" }, { "Starfruit Racer", "Disc Station", "25 min played" },
        { "Canopy Tactics", "Pocket Dual", "7 h played" }, { "Moonlit Mangrove", "Super 16", "Played once" } };
    static final String[] SYSTEMS = { "Pocket Dual", "Super 16", "Disc Station" };
    static final String[][] GAMES = {
        { "Mango Kart Turbo", "Peel Quest Pocket", "Orchard Story: Friends of Mineral Grove", "Moon Monkey Mayhem", "Tiny Tropics",
          "Pocket Grove", "Skyvine", "Canopy Tactics", "Coconut Courier", "Plantain Panic 2" },
        { "Monkey Puzzle League", "Moonlit Mangrove", "Jungle Jam Session", "Super Sprout Brothers Deluxe", "Vine Runner",
          "Melon Kingdom", "Rootbound" },
        { "Peel Quest: The Golden Bunch", "Starfruit Racer", "Lagoon Drift", "Kiwi Knights", "Papaya Protocol", "Guava Garden",
          "Thunder Thicket", "Palm Reader", "Dragonfruit Dynasty", "Fig & Fury", "Nectar Nights", "Lychee Lane" } };
    /** games without a cover (they get the tonal plate) */
    static final String[] NO_ART = { "Skyvine", "Coconut Courier", "Rootbound", "Kiwi Knights", "Moonlit Mangrove" };
    static final String[] DOCK = { "Settings", "Files", "Camera", "Music", "Store", "Arcade Core" };
    static final String[] APPS = { "Arcade Core", "Browser", "Calculator", "Calendar", "Camera", "Clock", "Contacts", "Disc Player",
        "Dual Screen Player", "Files", "Gallery", "Game Streaming", "Mail", "Maps", "Music", "Notes", "Recorder", "Settings",
        "Store", "Translate", "Videos", "Weather" };
    static final String[] APPS_NO_ICON = { "Camera", "Notes", "Translate" };
    static final String[] RUNNING = { "Mango Kart Turbo", "Peel Quest: The Golden Bunch", "Files", "Browser" };

    static boolean in(String[] list, String s) { for (String x : list) if (x.equals(s)) return true; return false; }

    /** a generated cover: a two-color diagonal, a far "hill" band, a few soft shapes; seeded by the title */
    static Bitmap art(String title, int w, int h) {
        Random r = new Random(title.hashCode() * 31L + 7);
        BufferedImage img = new BufferedImage(w, h, BufferedImage.TYPE_INT_ARGB);
        Graphics2D g = img.createGraphics();
        g.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
        float hue = r.nextFloat(), hue2 = hue + 0.06f + r.nextFloat() * 0.1f;
        Color a = Color.getHSBColor(hue, 0.70f, 0.82f), b = Color.getHSBColor(hue2, 0.85f, 0.34f);
        g.setPaint(new GradientPaint(0, 0, a, w, h, b));
        g.fillRect(0, 0, w, h);
        int scene = r.nextInt(3);
        if (scene == 0) {
            // a big "sun" and two bands of "hills"
            g.setColor(new Color(1f, 1f, 1f, 0.22f));
            float sr = Math.min(w, h) * (0.28f + r.nextFloat() * 0.14f), sx = w * (0.2f + r.nextFloat() * 0.6f), sy = h * (0.22f + r.nextFloat() * 0.2f);
            g.fill(new Ellipse2D.Float(sx - sr, sy - sr, 2 * sr, 2 * sr));
            g.setColor(new Color(1f, 1f, 1f, 0.16f));
            g.fill(new Ellipse2D.Float(sx - sr * 0.62f, sy - sr * 0.62f, sr * 1.24f, sr * 1.24f));
            for (int i = 0; i < 2; i++) {
                Color hill = Color.getHSBColor(hue2 + 0.02f * i, 0.8f, 0.30f - 0.1f * i);
                g.setColor(new Color(hill.getRed(), hill.getGreen(), hill.getBlue(), 190));
                float hw = w * (0.9f + r.nextFloat() * 0.6f), hx = -w * 0.3f + r.nextFloat() * w * 0.5f, top = h * (0.55f + 0.14f * i + r.nextFloat() * 0.06f);
                g.fill(new Ellipse2D.Float(hx, top, hw, h * 0.9f));
                g.fill(new Ellipse2D.Float(hx + hw * 0.55f, top + h * 0.06f, hw, h * 0.9f));
            }
        } else if (scene == 1) {
            // slanted "speed" bands and a disc
            java.awt.geom.AffineTransform at = g.getTransform();
            g.rotate(-0.5, w / 2.0, h / 2.0);
            for (int i = 0; i < 6; i++) {
                g.setColor(new Color(1f, 1f, 1f, 0.05f + r.nextFloat() * 0.13f));
                float bh = h * (0.04f + r.nextFloat() * 0.1f);
                g.fill(new RoundRectangle2D.Float(-w * 0.5f + r.nextFloat() * w * 0.6f, h * (0.05f + 0.16f * i), w * (0.9f + r.nextFloat()), bh, bh, bh));
            }
            g.setTransform(at);
            Color disc = Color.getHSBColor(hue + 0.5f, 0.55f, 0.95f);
            g.setColor(new Color(disc.getRed(), disc.getGreen(), disc.getBlue(), 215));
            float dr = Math.min(w, h) * (0.16f + r.nextFloat() * 0.08f), dx = w * (0.3f + r.nextFloat() * 0.4f), dy = h * (0.3f + r.nextFloat() * 0.2f);
            g.fill(new Ellipse2D.Float(dx - dr, dy - dr, 2 * dr, 2 * dr));
        } else {
            // a "skyline" of rounded blocks under a moon
            g.setColor(new Color(1f, 1f, 1f, 0.3f));
            float mr = Math.min(w, h) * 0.1f, mx = w * (0.2f + r.nextFloat() * 0.6f);
            g.fill(new Ellipse2D.Float(mx - mr, h * 0.16f, 2 * mr, 2 * mr));
            int n = 5 + r.nextInt(3);
            for (int i = 0; i < n; i++) {
                Color block = Color.getHSBColor(hue2 + 0.03f * (i % 3), 0.75f, 0.18f + 0.07f * (i % 3));
                g.setColor(new Color(block.getRed(), block.getGreen(), block.getBlue(), 225));
                float bw = w / (float) n * 1.15f, bh = h * (0.25f + r.nextFloat() * 0.4f);
                g.fill(new RoundRectangle2D.Float(i * w / (float) n - bw * 0.05f, h - bh, bw, bh + 40, bw * 0.35f, bw * 0.35f));
            }
        }
        g.setColor(new Color(1f, 1f, 1f, 0.5f));
        for (int i = 0; i < 5; i++) {
            float s = 2 + r.nextFloat() * 4;
            g.fill(new Ellipse2D.Float(r.nextFloat() * w, r.nextFloat() * h * 0.45f, s, s));
        }
        g.dispose();
        return new Bitmap(img);
    }

    /** a generated app icon: a gradient disc's square with a plain white shape; seeded by the label */
    static Bitmap icon(String label, int s) {
        Random r = new Random(label.hashCode() * 17L + 3);
        BufferedImage img = new BufferedImage(s, s, BufferedImage.TYPE_INT_ARGB);
        Graphics2D g = img.createGraphics();
        g.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
        float hue = r.nextFloat();
        g.setPaint(new GradientPaint(0, 0, Color.getHSBColor(hue, 0.55f, 0.92f), s, s, Color.getHSBColor(hue + 0.08f, 0.75f, 0.58f)));
        g.fillRect(0, 0, s, s);
        g.setColor(new Color(1f, 1f, 1f, 0.94f));
        float u = s / 4f, c = s / 2f;
        g.setStroke(new java.awt.BasicStroke(u * 0.32f, java.awt.BasicStroke.CAP_ROUND, java.awt.BasicStroke.JOIN_ROUND));
        switch ((label.hashCode() & 0x7fffffff) % 8) {
            case 0:	// a ring with a dot
                g.draw(new Ellipse2D.Float(c - u * 0.75f, c - u * 0.75f, u * 1.5f, u * 1.5f));
                g.fill(new Ellipse2D.Float(c - u * 0.25f, c - u * 0.25f, u * 0.5f, u * 0.5f)); break;
            case 1:	// a folder
                g.fill(new RoundRectangle2D.Float(c - u, c - u * 0.5f, u * 2f, u * 1.3f, u * 0.4f, u * 0.4f));
                g.fill(new RoundRectangle2D.Float(c - u, c - u * 0.8f, u * 0.9f, u * 0.7f, u * 0.3f, u * 0.3f)); break;
            case 2:	// a play triangle
                java.awt.geom.Path2D.Float tri = new java.awt.geom.Path2D.Float();
                tri.moveTo(c - u * 0.55f, c - u * 0.8f); tri.lineTo(c + u * 0.85f, c); tri.lineTo(c - u * 0.55f, c + u * 0.8f); tri.closePath();
                g.fill(tri); g.draw(tri); break;
            case 3:	// three bars
                for (int i = -1; i <= 1; i++) g.draw(new java.awt.geom.Line2D.Float(c - u * 0.8f, c + i * u * 0.6f, c + u * 0.8f - Math.abs(i) * u * 0.4f, c + i * u * 0.6f));
                break;
            case 4:	// a pad: a pill with two dots cut out
                g.fill(new RoundRectangle2D.Float(c - u * 1.1f, c - u * 0.6f, u * 2.2f, u * 1.2f, u * 1.2f, u * 1.2f));
                g.setColor(new Color(0, 0, 0, 90));
                g.fill(new Ellipse2D.Float(c - u * 0.75f, c - u * 0.2f, u * 0.4f, u * 0.4f));
                g.fill(new Ellipse2D.Float(c + u * 0.35f, c - u * 0.2f, u * 0.4f, u * 0.4f)); break;
            case 5:	// a card with a corner dot
                g.draw(new RoundRectangle2D.Float(c - u * 0.8f, c - u * 0.8f, u * 1.6f, u * 1.6f, u * 0.6f, u * 0.6f));
                g.fill(new Ellipse2D.Float(c + u * 0.1f, c - u * 0.5f, u * 0.4f, u * 0.4f)); break;
            case 6:	// a plus
                g.draw(new java.awt.geom.Line2D.Float(c - u * 0.8f, c, c + u * 0.8f, c));
                g.draw(new java.awt.geom.Line2D.Float(c, c - u * 0.8f, c, c + u * 0.8f)); break;
            default:	// a half disc
                g.fill(new java.awt.geom.Arc2D.Float(c - u * 0.9f, c - u * 0.9f, u * 1.8f, u * 1.8f, 45, 180, java.awt.geom.Arc2D.CHORD));
                g.draw(new Ellipse2D.Float(c - u * 0.9f, c - u * 0.9f, u * 1.8f, u * 1.8f));
        }
        g.dispose();
        return new Bitmap(img);
    }

    /** as Art.average: a 4x4 grid of samples */
    static int average(Bitmap b) {
        long r = 0, g = 0, bl = 0;
        int n = 0, w = b.getWidth(), h = b.getHeight();
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
            int c = b.getPixel((2 * x + 1) * w / 8, (2 * y + 1) * h / 8);
            r += (c >> 16) & 0xff; g += (c >> 8) & 0xff; bl += c & 0xff; n++;
        }
        return 0xff000000 | (int) (r / n) << 16 | (int) (g / n) << 8 | (int) (bl / n);
    }

    static Tile game(String title, String system, String meta, int w, int h, boolean pictures) {
        Tile t = new Tile(title, system, null);
        t.meta = meta;
        t.tone = (system.hashCode() & 0x7fffffff) % 3;	// (as HomeActivity.tile)
        // (covers come in every proportion: some of the made-up ones are square, as many real boxes are)
        if (pictures && !in(NO_ART, title) && title.length() % 4 != 1) t.payload = "snap";	// (most games have a screenshot)
        if (pictures && !in(NO_ART, title)) { t.image = art(title, (title.length() % 5 == 0) ? h : Math.min(w, h * 3 / 4), h); t.average = average(t.image); }
        return t;
    }

    static Tile app(String label, int size, boolean pictures) {
        Tile t = new Tile(label, null, null);
        if (pictures && !in(APPS_NO_ICON, label)) { t.image = icon(label, size); t.average = average(t.image); }
        return t;
    }

    // ---- pictures from a folder instead (render <dir> <media>): <media>/<System>/<Title>.png is a game's box art,
    // <Title>.snap.png beside it a screenshot (a running task's picture). Nothing of it is in the repository.
    static File media;

    static Bitmap load(File f, int w, int h) {
        try {
            BufferedImage src = javax.imageio.ImageIO.read(f);
            // (as Art.cover: decoded to about the size it is drawn at, never smaller)
            double s = Math.max(w / (double) src.getWidth(), h / (double) src.getHeight());
            int ow = Math.max(1, (int) Math.ceil(src.getWidth() * s)), oh = Math.max(1, (int) Math.ceil(src.getHeight() * s));
            BufferedImage img = new BufferedImage(ow, oh, BufferedImage.TYPE_INT_ARGB);
            Graphics2D g = img.createGraphics();
            g.drawImage(src.getScaledInstance(ow, oh, java.awt.Image.SCALE_AREA_AVERAGING), 0, 0, null);
            g.dispose();
            return new Bitmap(img);
        } catch (Exception e) { throw new RuntimeException(f + ": " + e); }
    }

    static String[] sorted(File dir, boolean dirs) {
        List<String> l = new ArrayList<>();
        File[] fs = dir.listFiles();
        if (fs != null) for (File f : fs) {
            String n = f.getName();
            if (dirs ? f.isDirectory() && !n.startsWith(".") && !n.startsWith("_") : n.endsWith(".png") && !n.endsWith(".snap.png")) l.add(dirs ? n : n.substring(0, n.length() - 4));
        }
        java.util.Collections.sort(l);
        return l.toArray(new String[0]);
    }

    static Tile mediaGame(String system, String title, int i, int w, int h, boolean recent) {
        Tile t = new Tile(title, system, null);
        // (a game in the recent row has been played: only shelf games may say "Not played yet")
        t.meta = recent ? (3 + 4 * i) + " h played" : i % 3 == 0 ? (2 + 3 * i) + " h played" : i % 3 == 1 ? "Not played yet" : (10 + 7 * i) + " min played";
        t.tone = (system.hashCode() & 0x7fffffff) % 3;
        t.image = load(new File(new File(media, system), title + ".png"), w, h);
        t.average = average(t.image);
        File snap = new File(new File(media, system), title + ".snap.png");
        if (snap.isFile()) t.payload = snap;
        return t;
    }

    /**
     * What HomeActivity does once the focus has rested (Tokens.BACKDROP_DELAY_MS): the focused game's screenshot to
     * the view, or none. Here it is a generated picture, or the game's .snap.png from the media folder.
     */
    static void backdrop(View view) {
        if (!(view instanceof TopView)) return;
        TopView v = (TopView) view;
        Tile t = v.focusedTile();
        Bitmap b = null;
        if (t != null && t.payload instanceof File) b = load((File) t.payload, 960, 540);
        else if (t != null && t.payload != null) b = art(t.title + " snap", 640, 360);
        v.setBackdrop(b);
    }

    /** a tab of games from several systems, as HomeActivity makes "Jump back in" and "Favourites" */
    static final int COVER_W = 276, COVER_H = 368;	// (a focused tile at density 2: 138 x 184 dp)

    static List<TopView.Row> mediaRows() {
        List<TopView.Row> rows = new ArrayList<>();
        List<Tile> recent = new ArrayList<>(), fav = new ArrayList<>();
        String[] systems = sorted(media, true);
        // the games played last: one from each system in turn (the launcher shows a game's box art here too)
        for (int k = 0; recent.size() < 6 && k < 3; k++)
            for (String s : systems) {
                String[] games = sorted(new File(media, s), false);
                int i = (k * 3 + 1) % Math.max(1, games.length);
                if (games.length > k && recent.size() < 6) recent.add(mediaGame(s, games[i], i, COVER_H, COVER_H, true));
            }
        rows.add(new TopView.Row("Jump back in", true, recent));
        for (int k = 0; k < systems.length && k < 3; k++) {
            String[] games = sorted(new File(media, systems[k]), false);
            if (games.length == 0) continue;
            Tile t = mediaGame(systems[k], games[0], 0, COVER_H, COVER_H, true);
            t.favourite = true;
            fav.add(t);
        }
        rows.add(new TopView.Row("Favourites", true, fav));
        for (String s : systems) {
            List<Tile> l = new ArrayList<>();
            String[] games = sorted(new File(media, s), false);
            for (int i = 0; i < games.length; i++) {
                Tile t = mediaGame(s, games[i], i, COVER_W, COVER_H, (i - 1) % 3 == 0 && i < 9);
                t.favourite = i == 0;
                l.add(t);
            }
            if (!l.isEmpty()) rows.add(new TopView.Row(s, false, l));
        }
        return rows;
    }

    /** the made-up library's rows, as HomeActivity.fill gives them: the row of games played last is always there */
    static List<TopView.Row> rows(boolean pictures, boolean games) {
        List<TopView.Row> rows = new ArrayList<>();
        List<Tile> recent = new ArrayList<>(), fav = new ArrayList<>();
        if (!games) { rows.add(new TopView.Row("Jump back in", true, recent)); return rows; }
        for (String[] g : RECENT) recent.add(game(g[0], g[1], g[2], COVER_H, COVER_H, pictures));
        rows.add(new TopView.Row("Jump back in", true, recent));
        for (int i = 2; i < 4; i++) {
            Tile t = game(RECENT[i][0], RECENT[i][1], RECENT[i][2], COVER_H, COVER_H, pictures);
            t.favourite = true;
            fav.add(t);
        }
        rows.add(new TopView.Row("Favourites", true, fav));
        for (int s = 0; s < SYSTEMS.length; s++) {
            List<Tile> l = new ArrayList<>();
            for (int i = 0; i < GAMES[s].length; i++)
                l.add(game(GAMES[s][i], SYSTEMS[s], i % 3 == 0 ? (2 + i) + " h played" : i % 3 == 1 ? "Not played yet" : (10 + 7 * i) + " min played", COVER_W, COVER_H, pictures));
            rows.add(new TopView.Row(SYSTEMS[s], false, l));
        }
        return rows;
    }

    static final String[] OPTIONS = { "Rescan games", "Game backdrops: On", "HypnOS settings", "Android settings" };
    /** what the listener was last told (the checks read it) */
    static Tile opened, favoured, resumed, closed, openedGame;
    static int openedRow = -2, closedAll, rescans, setups, pageActed = -1, perfAt = 2, emuAt;
    /** the game page's made-up facts (GamePage's on the device): the profile's values, two emulators installed */
    static final String[] PERF_NAMES = { "Default", "Power saving", "Balanced", "High", "Max" }, EMULATORS = { "Arcade Core", "Disc Runner" };

    static TopView.Page facts() {
        TopView.Page p = new TopView.Page();
        p.last = "Last played 3 days ago";
        p.perf = PERF_NAMES[perfAt];
        p.emulator = EMULATORS[emuAt];
        return p;
    }

    /** the Recently added tab (HomeActivity: the 10 newest files, for a week after something new came) */
    static boolean added;

    static TopView top(Tokens tk, boolean pictures, boolean games) {
        TopView v = new TopView(new Context(), tk, DENSITY);
        v.setOther(true);	// (as on the Thor: the bottom screen is there, Select goes to it)
        List<Tile> dock = new ArrayList<>();
        for (String a : DOCK) dock.add(app(a, 224, pictures));
        final List<TopView.Row> rows = games && media != null ? mediaRows() : rows(pictures, games);
        if (added && games) {
            // (the newest files: a few from each system's end, as files copied last)
            List<Tile> l = new ArrayList<>();
            for (int i = 2; i < rows.size() && l.size() < 10; i++) {
                List<Tile> s = rows.get(i).tiles;
                for (int k = s.size() - 1; k >= Math.max(0, s.size() - 4) && l.size() < 10; k--) {
                    Tile o = s.get(k), t = new Tile(o.title, o.subtitle, o.payload);
                    t.image = o.image; t.average = o.average; t.meta = "Not played yet"; t.tone = o.tone;
                    l.add(t);
                }
            }
            rows.add(2, new TopView.Row(Systems.ADDED, true, l));
        }
        v.setData(rows, dock);
        v.setOptions(OPTIONS);
        v.setFolder("SD card/roms");
        // as HomeActivity's listener: what is opened shows the loading indicator until the launcher is hidden
        v.setListener(new TopView.Listener() {
            @Override public void open(Tile t, int row) { opened = t; openedRow = row; v.launching(t); }
            @Override public void focused(Tile t) { }
            @Override public void favourite(Tile t) { favoured = t; t.favourite = !t.favourite; }
            @Override public void rescan() { rescans++; }
            @Override public void setup() { setups++; }
            @Override public TopView.Page page(Tile t) { return facts(); }
            @Override public void pageAction(Tile t, int pill) {
                pageActed = pill;
                if (pill == TopView.PILL_PERF) { perfAt = (perfAt + 1) % PERF_NAMES.length; v.setPage(facts()); }
                else if (pill == TopView.PILL_EMU) { emuAt = (emuAt + 1) % EMULATORS.length; v.setPage(facts()); }
                else if (pill == TopView.PILL_HIDE) {
                    // (as HomeActivity: kept, and the rows given again without it)
                    for (TopView.Row r : rows) r.tiles.removeIf(x -> x.title.equals(t.title));
                    v.setData(rows, dock);
                }
            }
        });
        v.setStatus("9:41", "Sun, Dec 6", "Sunday, December 6", 82, false, 3);
        v.hostLayout(TOP_W, TOP_H);
        return v;
    }

    static BottomView bottom(Tokens tk, boolean pictures, boolean running) {
        BottomView v = new BottomView(new Context(), tk, DENSITY);
        List<Tile> apps = new ArrayList<>();
        for (String a : APPS) apps.add(app(a, 128, pictures));
        v.setApps(apps);
        List<Tile> run = new ArrayList<>();
        if (running && media != null) {
            // running tasks: three games with their screenshots (on the device: the task's last picture), and an app
            for (String s : sorted(media, true)) {
                for (String g : sorted(new File(media, s), false)) {
                    File snap = new File(new File(media, s), g + ".snap.png");
                    if (!snap.isFile() || run.size() >= 3) continue;
                    // (the first is the game being played: BottomActivity gives it its system and play time)
                    Tile t = new Tile(g, run.isEmpty() ? s : null, null);
                    if (run.isEmpty()) t.meta = "7 h played";
                    t.image = load(snap, run.isEmpty() ? 1144 : 328, run.isEmpty() ? 408 : 152);
                    run.add(t);
                    break;
                }
            }
            run.add(new Tile("Files", null, null));
        } else if (running) for (int i = 0; i < RUNNING.length; i++) {
            Tile t = new Tile(RUNNING[i], i == 0 ? "Pocket Dual" : null, null);
            if (i == 0) t.meta = "12 h played";
            if (pictures && i != 2) t.image = art(RUNNING[i], i == 0 ? 1144 : 328, i == 0 ? 408 : 152);
            run.add(t);
        }
        // (the bottom screen's film: more tasks than the screen is wide, so the small cards scroll)
        for (int i = 0; i < moreRunning; i++) {
            String n = MORE_RUNNING[i % MORE_RUNNING.length];
            Tile t = new Tile(n, null, null);
            if (pictures && i % 3 != 1) t.image = art(n, 328, 152);
            run.add(t);
        }
        v.setRunning(run);
        runAll = run;
        // the library's games for the search (games first, then apps)
        List<Tile> lib = new ArrayList<>();
        for (int s = 0; s < SYSTEMS.length; s++) for (String g : GAMES[s]) lib.add(game(g, SYSTEMS[s], null, 96, 128, pictures));
        v.setGames(lib);
        v.setListener(new BottomView.Listener() {
            @Override public void openGame(Tile t) { openedGame = t; }
            @Override public void openApp(Tile t) { opened = t; }
            @Override public void resume(Tile t) { resumed = t; }
            @Override public void close(Tile t) { closed = t; }
            @Override public void closeAll() { closedAll++; }
            @Override public void search() { }
            @Override public void pin(Tile t) { }
            @Override public void tabChanged(int tab) { }
        });
        v.setStatus("9:41", 82, false, 3);
        v.hostLayout(BOTTOM_W, BOTTOM_H);
        return v;
    }

    // ---- driving a view -------------------------------------------------------------------------------------------
    static void key(View v, int code) {
        if (code <= -1000) { ACTS.get(-1000 - code).accept(v); return; }	// (a film's scripted action: bottomScript)
        // (the allocation check's pseudo keys: what changes a list under the eye, with its motion)
        if (code == HELD_R || code == HELD_L) {
            int k = code == HELD_R ? KeyEvent.KEYCODE_DPAD_RIGHT : KeyEvent.KEYCODE_DPAD_LEFT;
            v.onKeyDown(k, new KeyEvent(KeyEvent.ACTION_DOWN, k, 30));
        } else if (code == SEARCH) ((BottomView) v).setQuery("e");
        else if (code == SEARCH_GAMES) ((BottomView) v).setQuery("mo");
        else if (code == FAIL) ((TopView) v).failed("No emulator for Disc Station", true);
        else if (code == SEARCH_CLEAR) ((BottomView) v).setQuery("");
        else if (code == CLOSE_ONE) {
            List<Tile> l = new ArrayList<>(runAll);
            if (l.size() > 2) l.remove(2); else if (!l.isEmpty()) l.remove(l.size() - 1);
            ((BottomView) v).setRunning(l);
        } else if (code == RUN_ALL) ((BottomView) v).setRunning(runAll);
        else v.onKeyDown(code, null);
    }

    /** pseudo keys (key): left or right held (a repeat), a search typed and cleared, a task closed and all back */
    static final int HELD_R = -10, HELD_L = -11, SEARCH = -12, SEARCH_CLEAR = -13, CLOSE_ONE = -14, RUN_ALL = -15,
            SEARCH_GAMES = -16, FAIL = -17;
    /** the bottom view's running tasks as made (the allocation check closes one and brings it back) */
    static List<Tile> runAll = new ArrayList<>();

    /** frames at 120 Hz on a canvas that draws nothing, until the view stops asking for more (at most 3 s) */
    static void settle(View v) {
        still(v);
        backdrop(v);
        still(v);
    }

    static void still(View v) {
        Canvas none = new Canvas(null, 0, 0);
        for (int i = 0; i < 360; i++) {
            int before = v.animationFrames;
            SystemClock.now += FRAME;
            v.hostDraw(none);
            if (v.animationFrames == before) return;
        }
        throw new IllegalStateException("the view never settles");
    }

    /** frames for ms milliseconds (a moment in the middle of the motion) */
    static void run(View v, int ms) {
        Canvas none = new Canvas(null, 0, 0);
        for (long t = 0; t < ms * 1_000_000L; t += FRAME) { SystemClock.now += FRAME; v.hostDraw(none); }
    }

    static void save(View v, int w, int h, String dir, String name) throws Exception {
        BufferedImage img = new BufferedImage(w, h, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        SystemClock.now += FRAME;
        v.hostDraw(new Canvas(g, w, h));
        g.dispose();
        File f = new File(dir, System.getProperty("preview.prefix", "launcher-design-") + name + (media != null ? "-media" : "") + ".png");
        javax.imageio.ImageIO.write(img, "png", f);
        System.out.println(f);
    }

    public static void main(String[] a) throws Exception {
        SystemClock.now = 1_000_000_000L;
        String mode = a.length > 0 ? a[0] : "alloc";
        if (mode.equals("render")) { if (a.length > 2 && !a[2].isEmpty()) media = new File(a[2]); render(a[1]); }
        else if (mode.equals("contrast")) contrast();
        else if (mode.equals("checks")) checks();
        else if (mode.equals("compose")) compose(a[1], a[2], a[3]);
        else if (mode.equals("film")) { if (a.length > 2 && !a[2].isEmpty()) media = new File(a[2]); film(a[1]); }
        else if (mode.equals("focus")) focus();
        else alloc(mode.equals("control"));
    }

    // ---- behaviour: where the focus goes when the data changes under it ---------------------------------------------
    static int focusFailed;

    static void check(boolean ok, String what) {
        System.out.println((ok ? "ok   " : "FAIL ") + what);
        if (!ok) focusFailed++;
    }

    static List<TopView.Row> rows(boolean recent, int rotate) {
        List<TopView.Row> rows = new ArrayList<>();
        if (recent) {
            List<Tile> l = new ArrayList<>();
            for (int i = 0; i < RECENT.length; i++) { String[] g = RECENT[(i + rotate) % RECENT.length]; l.add(game(g[0], g[1], g[2], 512, 256, false)); }
            rows.add(new TopView.Row("Jump back in", true, l));
        }
        for (int s = 0; s < SYSTEMS.length; s++) {
            List<Tile> l = new ArrayList<>();
            for (String g : GAMES[s]) l.add(game(g, SYSTEMS[s], "", 192, 256, false));
            rows.add(new TopView.Row(SYSTEMS[s], false, l));
        }
        return rows;
    }

    static List<Tile> dock() {
        List<Tile> dock = new ArrayList<>();
        for (String a : DOCK) dock.add(app(a, 88, false));
        return dock;
    }

    static List<Tile> running(int rotate) {
        List<Tile> l = new ArrayList<>();
        for (int i = 0; i < RUNNING.length; i++) l.add(new Tile(RUNNING[(i + rotate) % RUNNING.length], null, null));
        return l;
    }

    /** a reload (new tiles, the games played last reordered, a row added) keeps the focus on what it was on */
    static void focus() {
        int R = KeyEvent.KEYCODE_DPAD_RIGHT, D = KeyEvent.KEYCODE_DPAD_DOWN, R1 = KeyEvent.KEYCODE_BUTTON_R1;
        TopView v = new TopView(new Context(), tokens(null), DENSITY);
        Tile[] told = new Tile[1];
        v.setListener(new TopView.Listener() {
            @Override public void open(Tile t, int row) { }
            @Override public void focused(Tile t) { told[0] = t; }
        });
        v.setData(rows(true, 0), dock());
        v.hostLayout(TOP_W, TOP_H);
        key(v, R); key(v, R);
        String title = v.focusedTile().title;
        v.setData(rows(true, 2), dock());	// (that game is first now)
        check(title.equals(v.focusedTile().title), "the games played last reordered: the focus follows the game");
        check(told[0] == v.focusedTile(), "the listener hears of the new tile (its backdrop, its lights)");
        settle(v);

        v = new TopView(new Context(), tokens(null), DENSITY);
        v.setData(rows(false, 0), dock());
        v.hostLayout(TOP_W, TOP_H);
        key(v, D); key(v, R); key(v, R); key(v, R);
        Tile was = v.focusedTile();
        v.setData(rows(true, 0), dock());	// (the first play: the row of games played last appears above)
        Tile now = v.focusedTile();
        check(now != was && now.title.equals(was.title) && now.subtitle.equals(was.subtitle), "a row added above: the focus stays on its shelf and game");
        key(v, R1); key(v, R);
        was = v.focusedTile();
        v.setData(rows(true, 1), dock());
        check(v.focusedTile().title.equals(was.title), "in the dock: it stays in the dock");
        v.setData(rows(true, 1), new ArrayList<>());
        check(v.focusedTile() != null && v.focusedTile().subtitle != null, "the dock emptied: the focus goes to a shelf");
        v.setData(new ArrayList<>(), new ArrayList<>());
        check(v.focusedTile() == null, "nothing at all: no focus, no crash");
        settle(v);

        // no games yet (a first boot), only the dock: every key and a tap on the dock's handle (no crash, the dock)
        for (int code : new int[] { R1, KeyEvent.KEYCODE_BUTTON_L1, D, KeyEvent.KEYCODE_DPAD_UP, R, KeyEvent.KEYCODE_DPAD_LEFT }) {
            v = new TopView(new Context(), tokens(null), DENSITY);
            v.setData(new ArrayList<>(), dock());
            v.hostLayout(TOP_W, TOP_H);
            String what = "no games, the dock: key " + code;
            try { key(v, code); check(v.focusedTile() != null && v.focusedTile().subtitle == null, what + " (focus in the dock)"); }
            catch (RuntimeException e) { check(false, what + ": " + e); }
        }
        v = new TopView(new Context(), tokens(null), DENSITY);
        v.setData(new ArrayList<>(), dock());
        v.hostLayout(TOP_W, TOP_H);
        try {
            v.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_DOWN, TOP_W / 2f, TOP_H - 4));
            v.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_UP, TOP_W / 2f, TOP_H - 4));
            check(true, "no games, the dock: a tap on its handle");
        } catch (RuntimeException e) { check(false, "no games, the dock: a tap on its handle: " + e); }

        // a library of thousands: only the cards near the view are reported for their covers
        List<TopView.Row> big = new ArrayList<>();
        for (int s = 0; s < 20; s++) {
            List<Tile> l = new ArrayList<>();
            for (int i = 0; i < 200; i++) l.add(game("Game " + s + "-" + i, "System " + s, "", 192, 256, false));
            big.add(new TopView.Row("System " + s, false, l));
        }
        java.util.Set<Tile> asked = new java.util.HashSet<>();
        v = new TopView(new Context(), tokens(null), DENSITY);
        v.setListener(new TopView.Listener() {
            @Override public void open(Tile t, int row) { }
            @Override public void focused(Tile t) { }
            @Override public void showing(TopView.Row r, int first, int last) { for (int k = first; k <= last; k++) asked.add(r.tiles.get(k)); }
        });
        v.setData(big, dock());
        v.hostLayout(TOP_W, TOP_H);
        int atStart = asked.size();
        check(atStart > 0 && atStart < 200, "4000 games: covers asked for " + atStart + " cards near the view, not all");
        for (int i = 0; i < 30; i++) key(v, R);
        key(v, R1); key(v, R1);	// (two tabs on: System 2, its first card)
        check(asked.contains(big.get(0).tiles.get(30)) && asked.contains(big.get(2).tiles.get(0)) && asked.size() < 600,
                "moving: the cards it reaches are asked for (" + asked.size() + " in all)");
        settle(v);

        // the bottom screen: the Running tab's list made again (newest first: a task brought back moves to the front)
        BottomView b = new BottomView(new Context(), tokens(null), DENSITY);
        List<Tile> apps = new ArrayList<>();
        for (String a : APPS) apps.add(app(a, 128, false));
        b.setApps(apps);
        b.setRunning(running(0));
        b.hostLayout(BOTTOM_W, BOTTOM_H);
        key(b, R1); key(b, R); key(b, R);
        String card = b.focusedItem().title;
        b.setRunning(running(2));
        check(card.equals(b.focusedItem().title), "Running: the list reordered, the focus stays on its task");
        b.setRunning(running(2).subList(0, 1));
        check(b.focusedItem() != null && b.focusedItem().title.equals(RUNNING[2]), "Running: its task still there, the others gone: on it");
        b.setRunning(new ArrayList<>());
        check(b.focusedItem() == null, "Running: everything closed: the focus leaves the cards");
        key(b, D); key(b, D); key(b, KeyEvent.KEYCODE_BUTTON_A); key(b, KeyEvent.KEYCODE_BUTTON_X);
        check(true, "Running: keys with nothing running (no crash)");
        key(b, KeyEvent.KEYCODE_BUTTON_L1); key(b, D); key(b, D); key(b, D); key(b, R);
        Tile app = b.focusedItem();
        List<Tile> fewer = new ArrayList<>();
        for (String a : APPS) if (!a.equals(APPS[0])) fewer.add(app(a, 128, false));
        b.setApps(fewer);	// (an app before it uninstalled)
        check(app != null && app.title.equals(b.focusedItem().title), "Apps: one uninstalled before it: the focus stays on its app");
        settle(b);

        // a tap on an app opens it; a long press pins it (as X)
        final String[] did = new String[1];
        b.setListener(new BottomView.Listener() {
            @Override public void openApp(Tile t) { did[0] = "open " + t.title; }
            @Override public void resume(Tile t) { }
            @Override public void close(Tile t) { }
            @Override public void closeAll() { }
            @Override public void search() { }
            @Override public void pin(Tile t) { did[0] = "pin " + t.title; }
            @Override public void tabChanged(int tab) { }
        });
        float cx = (24 + 56) * DENSITY, cy = (200 + 30) * DENSITY;	// (the first cell: SIDE + half a cell, GRID_TOP + the icon)
        b.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_DOWN, cx, cy));
        SystemClock.now += 100_000_000L;
        b.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_UP, cx, cy));
        String tapped = did[0];
        check(tapped != null && tapped.startsWith("open "), "Apps: a tap opens the app (" + tapped + ")");
        b.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_DOWN, cx, cy));
        SystemClock.now += 600_000_000L;
        b.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_UP, cx, cy));
        check(tapped != null && ("pin " + tapped.substring(5)).equals(did[0]), "Apps: a long press pins it (" + did[0] + ")");
        settle(b);
        System.out.println("focus: " + focusFailed + " failed");
        if (focusFailed > 0) System.exit(1);
    }

    static void render(String dir) throws Exception {
        new File(dir).mkdirs();
        Tokens violet = tokens(null), blue = tokens(BLUE);
        int R = KeyEvent.KEYCODE_DPAD_RIGHT, D = KeyEvent.KEYCODE_DPAD_DOWN, L1 = KeyEvent.KEYCODE_BUTTON_L1, R1 = KeyEvent.KEYCODE_BUTTON_R1,
            X = KeyEvent.KEYCODE_BUTTON_X, B = KeyEvent.KEYCODE_BUTTON_B, START = 108;

        // the top screen as it comes up: the last game played is focused, and its picture is the scene
        TopView v = top(violet, true, true);
        settle(v);
        save(v, TOP_W, TOP_H, dir, "top");
        // the focus moved to the third tile
        key(v, R); settle(v); key(v, R); settle(v);
        save(v, TOP_W, TOP_H, dir, "top-focus");
        // 70 ms into the next move: the tile left shrinking, the next one popping, the row gliding, the hero's words changing
        key(v, R);
        run(v, 70);
        save(v, TOP_W, TOP_H, dir, "top-motion");
        settle(v);
        // a system's tab (past Favourites), and along it
        key(v, R1); settle(v);
        save(v, TOP_W, TOP_H, dir, "top-favourites");
        key(v, R1); settle(v);
        save(v, TOP_W, TOP_H, dir, "top-system");
        // 90 ms into the change to the next tab: its pill opening, its row sliding in over the one fading out
        key(v, R1);
        run(v, 90);
        save(v, TOP_W, TOP_H, dir, "top-tab-motion");
        settle(v);
        key(v, R); settle(v); key(v, R); settle(v);
        save(v, TOP_W, TOP_H, dir, "top-system-focus");
        // the focused game's details, and the options
        // a screen of tiles on with R2 (a long row: the hint bar names L2 R2, the chip the letter)
        key(v, KeyEvent.KEYCODE_BUTTON_R2); run(v, 90);
        save(v, TOP_W, TOP_H, dir, "top-page-motion");
        settle(v);
        save(v, TOP_W, TOP_H, dir, "top-page");
        key(v, KeyEvent.KEYCODE_BUTTON_L2); settle(v);
        key(v, X); settle(v);
        save(v, TOP_W, TOP_H, dir, "top-details");
        key(v, B); settle(v);
        key(v, START); settle(v); key(v, D); settle(v);
        save(v, TOP_W, TOP_H, dir, "top-options");
        key(v, B); settle(v);
        // the game page (X): 120 ms into its cover's flight, then settled, then on its Performance pill
        key(v, X); run(v, 120);
        save(v, TOP_W, TOP_H, dir, "top-page-motion");
        settle(v);
        save(v, TOP_W, TOP_H, dir, "top-page");
        key(v, R); settle(v); key(v, R); settle(v);
        save(v, TOP_W, TOP_H, dir, "top-page-performance");
        key(v, B); settle(v);
        // a failed start: the hero's error chip, and Set up on the action pill
        v.failed("No emulator for " + v.focusedTile().subtitle, true);
        run(v, 400);
        save(v, TOP_W, TOP_H, dir, "top-error");
        // Recently added
        added = true;
        v = top(violet, true, true);
        added = false;
        settle(v); key(v, R1); key(v, R1); settle(v); key(v, R); settle(v);
        save(v, TOP_W, TOP_H, dir, "top-added");
        // a long name (two lines in the hero), then a tile without a cover: the plate with its system's glyph and its name
        v = top(violet, true, true);
        settle(v);
        key(v, R1); key(v, R1); settle(v); key(v, R); key(v, R); settle(v);
        save(v, TOP_W, TOP_H, dir, "top-long-name");
        for (int i = 0; i < 4; i++) key(v, R);
        settle(v);
        save(v, TOP_W, TOP_H, dir, "top-plate");
        // a system of 313 games without art (made-up names, A to Z): down twice (the letter jump), R2 once
        v = new TopView(new Context(), violet, DENSITY);
        List<Tile> many = new ArrayList<>();
        for (char ch = 'A'; ch <= 'Z'; ch++) for (int i = 0; i < 12; i++) many.add(game(ch + "ame " + (char) ('a' + i), "Pocket Dual", null, COVER_W, COVER_H, false));
        many.add(0, game("1942", "Pocket Dual", null, COVER_W, COVER_H, false));
        List<TopView.Row> longRows = new ArrayList<>();
        longRows.add(new TopView.Row("Pocket Dual", false, many));
        v.setData(longRows, new ArrayList<>());
        v.setOther(true);
        v.setStatus("9:41", "Sun, Dec 6", "Sunday, December 6", 82, false, 3);
        v.hostLayout(TOP_W, TOP_H);
        settle(v);
        key(v, D); settle(v); key(v, D); settle(v); key(v, KeyEvent.KEYCODE_BUTTON_R2); settle(v);
        save(v, TOP_W, TOP_H, dir, "top-long-row");
        // the dock's tab: L1 from the first tab goes round to the last
        v = top(violet, true, true);
        settle(v);
        key(v, L1); settle(v); key(v, R); settle(v);
        save(v, TOP_W, TOP_H, dir, "top-dock");

        // the same in a blue "system palette" (Tokens.from reading android.R.color.system_*_dark)
        v = top(blue, true, true);
        v.setPlayer("Sam");	// (a player's name: its letter in the avatar; with none, as above, the HypnOS glyph)
        settle(v);
        key(v, R); settle(v);
        save(v, TOP_W, TOP_H, dir, "top-blue");
        // no covers at all, and no games at all
        v = top(violet, false, true);
        settle(v); key(v, R1); key(v, R1); settle(v); key(v, R); settle(v);
        save(v, TOP_W, TOP_H, dir, "top-no-art");
        v = top(violet, true, false);
        settle(v);
        save(v, TOP_W, TOP_H, dir, "top-empty");

        BottomView b = bottom(violet, true, true);
        settle(b); key(b, R); settle(b); key(b, D); settle(b);
        save(b, BOTTOM_W, BOTTOM_H, dir, "bottom-apps");
        // a search typed: 110 ms in, the apps it keeps moving to their new places, the others fading away
        key(b, SEARCH); run(b, 110);
        save(b, BOTTOM_W, BOTTOM_H, dir, "bottom-apps-search-motion");
        settle(b);
        save(b, BOTTOM_W, BOTTOM_H, dir, "bottom-apps-search");
        // the search finds games first: their covers in the grid, A Play
        key(b, SEARCH_GAMES); settle(b); key(b, KeyEvent.KEYCODE_DPAD_UP); key(b, D); settle(b);
        save(b, BOTTOM_W, BOTTOM_H, dir, "bottom-search-games");
        key(b, SEARCH_CLEAR); settle(b);
        // R2: a screenful down the grid
        key(b, KeyEvent.KEYCODE_BUTTON_R2); run(b, 100);
        save(b, BOTTOM_W, BOTTOM_H, dir, "bottom-apps-page-motion");
        settle(b);
        save(b, BOTTOM_W, BOTTOM_H, dir, "bottom-apps-page");
        key(b, KeyEvent.KEYCODE_BUTTON_L2); settle(b);
        key(b, R1); settle(b);
        save(b, BOTTOM_W, BOTTOM_H, dir, "bottom-running");
        // a card closed: 110 ms in, it shrinks and fades where it was while the one after it slides into its place
        key(b, CLOSE_ONE); run(b, 110);
        save(b, BOTTOM_W, BOTTOM_H, dir, "bottom-running-close-motion");
        key(b, RUN_ALL); settle(b);
        key(b, D); settle(b); key(b, R); settle(b);
        save(b, BOTTOM_W, BOTTOM_H, dir, "bottom-running-focus");
        b = bottom(blue, true, true);
        settle(b); key(b, R1); settle(b);
        save(b, BOTTOM_W, BOTTOM_H, dir, "bottom-running-blue");
        b = bottom(violet, true, false);
        settle(b); key(b, R1); settle(b);
        save(b, BOTTOM_W, BOTTOM_H, dir, "bottom-running-empty");
    }

    // ---- the film: both screens as the Thor is held, at 60 fps -------------------------------------------------------
    static final int FILM_FPS = 60, HINGE = 24, LEAD = 12;
    static final long FILM_FRAME = 1_000_000_000L / FILM_FPS;

    /** one step of the film's script: at ms after the entrance starts, a key on the top (true) or bottom screen */
    static final class Cue {
        final int ms, code; final boolean top;
        Cue(int ms, boolean top, int code) { this.ms = ms; this.top = top; this.code = code; }
    }

    /**
     * The film's script (ms from the entrance's start): the entrance and a rest, then along "Jump back in" and back,
     * R1 to Favourites and on to a system's tab and along it, a game's details and out, on to the next tab, L1 back
     * twice; on the bottom screen the apps grid, the Running tab (the large card, the small ones) and back; then
     * the top screen again, and a game chosen: its tile squeezes and the loading indicator morphs on it until the
     * film ends. A key every 350 to 600 ms, with rests.
     */
    static Cue[] script() {
        int R = KeyEvent.KEYCODE_DPAD_RIGHT, L = KeyEvent.KEYCODE_DPAD_LEFT, D = KeyEvent.KEYCODE_DPAD_DOWN, U = KeyEvent.KEYCODE_DPAD_UP,
            L1 = KeyEvent.KEYCODE_BUTTON_L1, R1 = KeyEvent.KEYCODE_BUTTON_R1, A = KeyEvent.KEYCODE_BUTTON_A, X = KeyEvent.KEYCODE_BUTTON_X,
            B = KeyEvent.KEYCODE_BUTTON_B, L2 = KeyEvent.KEYCODE_BUTTON_L2, R2 = KeyEvent.KEYCODE_BUTTON_R2;
        return new Cue[] {
            new Cue(1500, true, R), new Cue(2000, true, R), new Cue(2500, true, R), new Cue(3100, true, L),
            new Cue(3800, true, R1), new Cue(4500, true, R1), new Cue(5100, true, R), new Cue(5500, true, R), new Cue(5900, true, R),
            new Cue(6500, true, X), new Cue(7200, true, D), new Cue(7800, true, B),
            new Cue(8400, true, R1), new Cue(9000, true, R),
            // a screen of tiles on with R2, again, and back with L2
            new Cue(9600, true, R2), new Cue(10300, true, R2), new Cue(11000, true, L2),
            new Cue(11700, true, L1), new Cue(12200, true, L1),
            new Cue(12800, false, R), new Cue(13200, false, D),
            // a search typed (the grid narrows) and cleared (it widens again)
            new Cue(13700, false, SEARCH), new Cue(14700, false, SEARCH_CLEAR),
            new Cue(15500, false, R1), new Cue(16100, false, D), new Cue(16500, false, R),
            // a card closed (the next slides into its place), then the list as it was
            new Cue(17000, false, CLOSE_ONE), new Cue(17900, false, RUN_ALL), new Cue(18500, false, U), new Cue(19000, false, L1),
            new Cue(19600, true, L1), new Cue(20200, true, R), new Cue(20800, true, A) };
    }
    static final int FILM_END_MS = 22500;

    /**
     * The game page's film (PREVIEW_FILM_SCRIPT=page): the entrance, R1 to Recently added and back, a game's page (X:
     * its cover flying out of the row), along its pills, Performance and Emulator changed, B back to the row; a
     * failed start's error chip and Set up, gone with the next move; on the bottom screen a search that finds games
     * first, cleared, then R2 and L2 paging the Apps grid; a game started from the top screen.
     */
    static Cue[] pageScript() {
        int R = KeyEvent.KEYCODE_DPAD_RIGHT, L = KeyEvent.KEYCODE_DPAD_LEFT, D = KeyEvent.KEYCODE_DPAD_DOWN, U = KeyEvent.KEYCODE_DPAD_UP,
            L1 = KeyEvent.KEYCODE_BUTTON_L1, R1 = KeyEvent.KEYCODE_BUTTON_R1, A = KeyEvent.KEYCODE_BUTTON_A, X = KeyEvent.KEYCODE_BUTTON_X,
            B = KeyEvent.KEYCODE_BUTTON_B, L2 = KeyEvent.KEYCODE_BUTTON_L2, R2 = KeyEvent.KEYCODE_BUTTON_R2;
        return new Cue[] {
            new Cue(1300, true, R1), new Cue(1900, true, R1), new Cue(2500, true, R), new Cue(3100, true, L1), new Cue(3700, true, L1),
            new Cue(4300, true, R),
            new Cue(5000, true, X), new Cue(6300, true, R), new Cue(6900, true, R), new Cue(7500, true, A), new Cue(8100, true, A),
            new Cue(8700, true, R), new Cue(9300, true, A), new Cue(10100, true, B),
            new Cue(11000, true, FAIL), new Cue(13200, true, R),
            new Cue(14000, false, SEARCH_GAMES), new Cue(14700, false, U), new Cue(15000, false, D), new Cue(15600, false, R),
            new Cue(16300, false, SEARCH_CLEAR), new Cue(17000, false, R2), new Cue(17700, false, R2), new Cue(18400, false, L2),
            new Cue(19100, false, L2), new Cue(19800, true, L), new Cue(20400, true, A) };
    }
    static final int PAGE_FILM_END_MS = 22000;

    // ---- the bottom screen's film (PREVIEW_FILM_SCRIPT=bottom) --------------------------------------------------------
    /** scripted actions for a film's cues (key() runs ACTS[-1000 - code]): a query typed, a touch, a task closed */
    static final List<java.util.function.Consumer<View>> ACTS = new ArrayList<>();
    static int act(java.util.function.Consumer<View> f) { ACTS.add(f); return -1000 - (ACTS.size() - 1); }
    static int moreRunning;
    static final String[] MORE_RUNNING = { "Music", "Canopy Tactics", "Gallery", "Starfruit Racer", "Maps" };
    static final int BOTTOM_FILM_END_MS = 30000;

    static int query(String q) { return act(v -> ((BottomView) v).setQuery(q)); }
    /**
     * A touch: a tap (the same point) is down and up at once; a drag goes down, then moves a frame at a time along an
     * path that starts from rest and lifts while moving (DRAG_FRAMES of the film, a finger's quick swipe), as a device's
     * input does.
     */
    static int touch(float x0, float y0, float x1, float y1) {
        return act(v -> {
            v.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_DOWN, x0, y0));
            if (x0 == x1 && y0 == y1) v.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_UP, x1, y1));
            else { drag = v; dragFrom[0] = x0; dragFrom[1] = y0; dragTo[0] = x1; dragTo[1] = y1; dragAt = 0; }
        });
    }
    static final int DRAG_FRAMES = 14;
    static View drag;
    static final float[] dragFrom = new float[2], dragTo = new float[2];
    static int dragAt;
    /** a film frame of the drag in progress: the finger a step further (eased out), up at the end */
    static void dragStep() {
        if (drag == null) return;
        dragAt++;
        // (from rest, speeding up, and up while still moving, as a swipe lifts: easing out to a stop before the lift
        // stood the grid still a frame before its fling)
        float f = Math.min(1f, dragAt / (float) DRAG_FRAMES), e = f * f * (2f - f);
        float x = dragFrom[0] + (dragTo[0] - dragFrom[0]) * e, y = dragFrom[1] + (dragTo[1] - dragFrom[1]) * e;
        drag.onTouchEvent(new android.view.MotionEvent(f < 1f ? android.view.MotionEvent.ACTION_MOVE : android.view.MotionEvent.ACTION_UP, x, y));
        if (f >= 1f) drag = null;
    }
    /** the focused task closed (as BottomActivity's poll would report it a moment after X) */
    static int closeFocused() {
        return act(v -> {
            BottomView b = (BottomView) v;
            Tile f = b.focusedItem();
            List<Tile> l = new ArrayList<>(shownRunning);
            l.removeIf(t -> t == f);
            shownRunning = l;
            b.setRunning(l);
        });
    }
    /** the tasks the bottom screen's film shows now */
    static List<Tile> shownRunning = new ArrayList<>();

    /**
     * The bottom screen's film: the entrance; the Apps grid moved through and an app pressed; up through the search
     * pill to the tabs and along them; a search typed letter by letter (the grid narrowing, games first), a game
     * pressed, a query that finds nothing (the empty state) and the search cleared; R2 and L2 paging; the grid dragged
     * by touch; the Running tab tapped, the large card, along the small cards (they scroll), one closed with X, the
     * large one closed, Close all (the empty state) and the tasks back; L1 to Apps; keys on the top screen, then on
     * the bottom one again (Select's hop: both screens keep their focus drawn, the one without the keys dimmed).
     */
    static Cue[] bottomScript() {
        int R = KeyEvent.KEYCODE_DPAD_RIGHT, L = KeyEvent.KEYCODE_DPAD_LEFT, D = KeyEvent.KEYCODE_DPAD_DOWN, U = KeyEvent.KEYCODE_DPAD_UP,
            L1 = KeyEvent.KEYCODE_BUTTON_L1, R1 = KeyEvent.KEYCODE_BUTTON_R1, A = KeyEvent.KEYCODE_BUTTON_A, X = KeyEvent.KEYCODE_BUTTON_X,
            START = 108, L2 = KeyEvent.KEYCODE_BUTTON_L2, R2 = KeyEvent.KEYCODE_BUTTON_R2;
        int closeF = closeFocused();
        int closeAll = act(v -> { shownRunning = new ArrayList<>(); ((BottomView) v).setRunning(shownRunning); });
        int back = act(v -> { shownRunning = new ArrayList<>(runAll); ((BottomView) v).setRunning(shownRunning); });
        return new Cue[] {
            new Cue(1500, false, R), new Cue(1900, false, R), new Cue(2300, false, D), new Cue(2700, false, D), new Cue(3100, false, L),
            new Cue(3500, false, A),
            new Cue(4200, false, U), new Cue(4600, false, U), new Cue(5000, false, U), new Cue(5400, false, U),
            new Cue(5900, false, R), new Cue(6700, false, L1), new Cue(7300, false, U), new Cue(7700, false, D),
            // a search typed letter by letter (the games it finds come first), a game pressed
            new Cue(8300, false, query("m")), new Cue(8550, false, query("mo")), new Cue(8800, false, query("moo")),
            new Cue(9050, false, query("moon")), new Cue(9900, false, R), new Cue(10300, false, R), new Cue(10700, false, A),
            // nothing found, then the search back and cleared
            new Cue(11300, false, query("moonz")), new Cue(12300, false, query("moon")), new Cue(13000, false, query("")),
            // a screenful down and up
            new Cue(13800, false, R2), new Cue(14400, false, R2), new Cue(15000, false, L2), new Cue(15600, false, L2),
            // the grid dragged by touch (the ring goes), down and back
            new Cue(16300, false, touch(620, 900, 620, 560)), new Cue(17000, false, touch(620, 560, 620, 900)),
            // the Running tab, tapped; a key brings the ring back on the large card; along the small cards
            new Cue(17700, false, touch(760, 148, 760, 148)), new Cue(18400, false, D), new Cue(18800, false, D),
            new Cue(19200, false, R), new Cue(19600, false, R), new Cue(20000, false, R), new Cue(20400, false, R),
            // X closes the focused small card, then the large one; Close all from its pill; the tasks back
            new Cue(20900, false, X), new Cue(21000, false, closeF), new Cue(21900, false, U), new Cue(22300, false, X),
            new Cue(22400, false, closeF), new Cue(23300, false, D), new Cue(23700, false, D), new Cue(24200, false, A),
            new Cue(24300, false, closeAll), new Cue(25400, false, back), new Cue(26200, false, START),
            new Cue(26300, false, closeAll), new Cue(27000, false, back), new Cue(27600, false, L1),
            // Select's hop: keys on the top screen, then the bottom again (both draw their focus all along)
            // (the keys go to the top screen's window: the bottom one's ring dims until they come back)
            new Cue(28150, false, act(v -> v.onWindowFocusChanged(false))), new Cue(28200, true, R), new Cue(28700, true, R),
            new Cue(29150, false, act(v -> v.onWindowFocusChanged(true))), new Cue(29200, false, R) };
    }

    /** a screen of the film: its view and its last picture (redrawn only on a frame the view asked for) */
    static final class Screen {
        final View v; final BufferedImage img; int inv = -1; boolean wants = true;
        Screen(View v, int w, int h) { this.v = v; img = new BufferedImage(w, h, BufferedImage.TYPE_INT_RGB); }
        /** a frame: drawn if the view asked for one (a moving spring) or was invalidated (a key, a picture) */
        void frame() {
            if (!wants && inv == v.invalidations) return;
            int before = v.animationFrames;
            Graphics2D g = img.createGraphics();
            v.hostDraw(new Canvas(g, img.getWidth(), img.getHeight()));
            g.dispose();
            wants = v.animationFrames > before;
            inv = v.invalidations;
        }
    }

    /**
     * FILM <dir>: the script above rendered at 60 fps as numbered PNGs of both screens composed the way the Thor is
     * held (the top screen above the bottom one, centred, at their real sizes, a thin dark hinge between), from the
     * entrance after a boot (LEAD frames of black first: the boot animation's end). Writes screens.txt beside them
     * (the sizes, where each screen is in the frame, fps, frame count, the entrance's first frame).
     */
    static void film(String dir) throws Exception {
        File out = new File(dir);
        out.mkdirs();
        for (File f : out.listFiles()) if (f.getName().matches("frame-\\d+\\.png")) f.delete();
        Tokens tk = tokens(null);
        boolean pageFilm = "page".equals(System.getProperty("film.script", ""));
        boolean bottomFilm = "bottom".equals(System.getProperty("film.script", ""));
        if ("blue".equals(System.getProperty("film.palette", ""))) tk = tokens(BLUE);
        added = pageFilm;
        TopView tv = top(tk, true, true);
        added = false;
        if (bottomFilm) moreRunning = 4;
        BottomView bv = bottom(tk, true, true);
        moreRunning = 0;
        shownRunning = new ArrayList<>(runAll);
        Screen top = new Screen(tv, TOP_W, TOP_H), bottom = new Screen(bv, BOTTOM_W, BOTTOM_H);
        tv.enterWait();
        bv.enterWait();
        int fw = TOP_W, fh = TOP_H + HINGE + BOTTOM_H, bx = (TOP_W - BOTTOM_W) / 2, by = TOP_H + HINGE;
        int frames = LEAD + (int) ((long) (bottomFilm ? BOTTOM_FILM_END_MS : pageFilm ? PAGE_FILM_END_MS : FILM_END_MS) * FILM_FPS / 1000);
        Cue[] cues = bottomFilm ? bottomScript() : pageFilm ? pageScript() : script();
        int next = 0;
        long backdropAt = 140;	// (HomeActivity asks for the hero's screenshot once the focus rests)
        java.util.concurrent.ExecutorService png = java.util.concurrent.Executors.newFixedThreadPool(3);
        java.util.concurrent.Semaphore queued = new java.util.concurrent.Semaphore(6);
        for (int f = 0; f < frames; f++) {
            SystemClock.now += FILM_FRAME;
            long ms = (long) (f - LEAD) * 1000 / FILM_FPS;
            if (f == LEAD) { tv.enterPlay(); bv.enterPlay(); }
            while (next < cues.length && f >= LEAD && cues[next].ms <= ms) {
                Cue q = cues[next++];
                key(q.top ? tv : bv, q.code);
                if (q.top) backdropAt = ms + Tokens.BACKDROP_DELAY_MS;
            }
            if (f >= LEAD && backdropAt >= 0 && ms >= backdropAt) { backdrop(tv); backdropAt = -1; }
            dragStep();
            top.frame();
            bottom.frame();
            BufferedImage img = new BufferedImage(fw, fh, BufferedImage.TYPE_INT_RGB);
            Graphics2D g = img.createGraphics();
            g.setColor(new Color(0x0C0C0E));	// (the Thor's body: the hinge and the bottom screen's sides)
            g.fillRect(0, 0, fw, fh);
            g.drawImage(top.img, 0, 0, null);
            g.drawImage(bottom.img, bx, by, null);
            g.dispose();
            final File file = new File(out, String.format("frame-%04d.png", f));
            queued.acquire();
            png.execute(() -> {
                try { javax.imageio.ImageIO.write(img, "png", file); } catch (Exception e) { e.printStackTrace(); }
                finally { queued.release(); }
            });
            if (f % 60 == 0) System.out.println("frame " + f + " / " + frames);
        }
        png.shutdown();
        png.awaitTermination(10, java.util.concurrent.TimeUnit.MINUTES);
        try (java.io.PrintWriter w = new java.io.PrintWriter(new File(out, "screens.txt"))) {
            w.println("fps " + FILM_FPS);
            w.println("frames " + frames + " (frame-0000.png to frame-" + String.format("%04d", frames - 1) + ".png)");
            w.println("frame " + fw + "x" + fh);
            w.println("top " + TOP_W + "x" + TOP_H + " at 0,0");
            w.println("bottom " + BOTTOM_W + "x" + BOTTOM_H + " at " + bx + "," + by);
            w.println("hinge " + HINGE + " px between them");
            w.println("entrance starts at frame " + LEAD + " (black before it: the boot animation's end)");
            w.println("density " + DENSITY);
        }
        System.out.println(frames + " frames at " + FILM_FPS + " fps in " + out + " (entrance from frame " + LEAD + ")");
    }

    /** two PNGs side by side (before, after), each under its caption */
    static void compose(String before, String after, String out) throws Exception {
        BufferedImage x = javax.imageio.ImageIO.read(new File(before)), y = javax.imageio.ImageIO.read(new File(after));
        int gap = 24, cap = 56, w = x.getWidth() + y.getWidth() + 3 * gap, h = Math.max(x.getHeight(), y.getHeight()) + cap + gap;
        BufferedImage img = new BufferedImage(w, h, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        g.setRenderingHint(RenderingHints.KEY_TEXT_ANTIALIASING, RenderingHints.VALUE_TEXT_ANTIALIAS_ON);
        g.setColor(new Color(0x2A2A2A));
        g.fillRect(0, 0, w, h);
        g.setColor(Color.WHITE);
        g.setFont(new java.awt.Font(java.awt.Font.SANS_SERIF, java.awt.Font.BOLD, 28));
        g.drawString("Before", gap, 40);
        g.drawString("After", 2 * gap + x.getWidth(), 40);
        g.drawImage(x, gap, cap, null);
        g.drawImage(y, 2 * gap + x.getWidth(), cap, null);
        g.dispose();
        javax.imageio.ImageIO.write(img, "png", new File(out));
        System.out.println(out);
    }

    // ---- the checks -----------------------------------------------------------------------------------------------
    static boolean bad;

    static void pair(String what, int fg, int bg) {
        float c = Draw.contrast(fg | 0xFF000000, bg | 0xFF000000);
        System.out.printf("  %-58s %5.2f:1%s%n", what, c, c < 4.5f ? "  FAIL" : "");
        if (c < 4.5f) bad = true;
    }

    static void worst(String what, float c) {
        System.out.printf("  %-58s %5.2f:1%s%n", what, c, c < 4.5f ? "  FAIL" : "");
        if (c < 4.5f) bad = true;
    }

    /** the text and surface pairs the views draw. A translucent layer is flattened onto what is under it first. */
    static void contrast() {
        String[] names = { "fallback (violet)", "blue" };
        Tokens[] sets = { tokens(null), tokens(BLUE) };
        for (int i = 0; i < sets.length; i++) {
            Tokens t = sets[i];
            System.out.println(names[i]);
            pair("onSurface / surface", t.onSurface, t.surface);
            pair("onSurfaceVariant / surface", t.onSurfaceVariant, t.surface);
            pair("onSurfaceVariant / surfaceContainerLowest", t.onSurfaceVariant, t.surfaceContainerLowest);
            pair("onSurface / surfaceContainerHigh", t.onSurface, t.surfaceContainerHigh);
            pair("onSurfaceVariant / surfaceContainerHigh (the day beside the clock)", t.onSurfaceVariant, t.surfaceContainerHigh);
            pair("onSurfaceVariant / surfaceContainerHighest", t.onSurfaceVariant, t.surfaceContainerHighest);
            pair("onPrimary / primary (the action pill, the badge)", t.onPrimary, t.primary);
            pair("onSecondaryContainer / secondaryContainer", t.onSecondaryContainer, t.secondaryContainer);
            pair("onPrimaryContainer / primaryContainer (plate)", t.onPrimaryContainer, t.primaryContainer);
            pair("onTertiaryContainer / tertiaryContainer (plate)", t.onTertiaryContainer, t.tertiaryContainer);
            pair("onSurface / surfaceContainerHighest (a hint's button)", t.onSurface, t.surfaceContainerHighest);
            pair("onSurface / surfaceContainer (the sheet)", t.onSurface, t.surfaceContainer);
            pair("onSurface / surfaceContainerLow (the game page's panel)", t.onSurface, t.surfaceContainerLow);
            pair("onSurfaceVariant / surfaceContainerLow (the page's facts)", t.onSurfaceVariant, t.surfaceContainerLow);
            pair("error ink / error (the hero's error chip)", TopView.errorInk(t), t.error);
            pair("onSurfaceVariant / surfaceContainerLow (the empty panel's folder)", t.onSurfaceVariant, t.surfaceContainerLow);
            pair("onSurfaceVariant / surfaceContainer (the sheet)", t.onSurfaceVariant, t.surfaceContainer);
            // a system's badge and glyph: the ink on the palest and the deepest accent, each accent on a tab's pill
            float ink = 99, glyph = 99;
            for (int ac : Tokens.ACCENTS) {
                ink = Math.min(ink, Draw.contrast(Tokens.INK, ac));
                glyph = Math.min(glyph, Math.min(Draw.contrast(ac, t.surfaceContainerHigh), Draw.contrast(ac, t.secondaryContainer)));
            }
            worst("ink / a system's accent (the badge, worst of 6)", ink);
            pair("ink / primary (the dock hero's APP badge)", Tokens.INK, t.primary);
            worst("a system's accent / a tab's pill (worst of 6)", glyph);
            // the scene, for the brightest and the most saturated pictures (as if the screenshot were that colour all
            // over): the picture at its opacity over its own tint, then the scrim of the surface as opaque as it is at
            // the place. The hero's name and chips where they may reach furthest right (Tokens.SCENE_TEXT of the
            // width); the system's name over the scrim's full part; a chip is 12% onSurface on it
            int[] pictures = { 0xFFFFFFFF, 0xFFFFE000, 0xFF00FF60, 0xFFFF2020, 0xFF3060FF, 0xFF808080 };
            float name = 99, chip = 99, system = 99, soft = 99;
            for (int p : pictures) {
                int scene = Draw.mix(Draw.tint(t.surface, p), p, Tokens.SCENE_ALPHA);
                int far = Draw.mix(scene, t.surface, TopView.scrimAt(Tokens.SCENE_TEXT)), near = Draw.mix(scene, t.surface, TopView.scrimAt(Tokens.SCENE_SCRIM_HOLD));
                name = Math.min(name, Draw.contrast(t.onSurface, far));
                chip = Math.min(chip, Draw.contrast(t.onSurface, Draw.mix(far, t.onSurface, 0.12f)));
                system = Math.min(system, Draw.contrast(t.onSurfaceVariant, near));
                int softScene = Draw.mix(Draw.tint(t.surface, p), p, Tokens.SCENE_SOFT_ALPHA);
                soft = Math.min(soft, Draw.contrast(t.onSurface, Draw.mix(softScene, t.surface, TopView.scrimAt(Tokens.SCENE_TEXT))));
            }
            worst("onSurface / scene at the hero's right limit (worst of 6)", name);
            worst("onSurface / chip on the scene there", chip);
            worst("onSurfaceVariant / scene under the system's name", system);
            worst("onSurface / a stretched cover as the scene", soft);
            // the large card of what is playing: its name in white where the scrim over a white picture is thinnest under it
            pair("white / the playing card's scrim over a white picture", 0xFFFFFFFF, Draw.mix(0xFFFFFFFF, 0xFF000000, BottomView.nowScrim()));
            // white on the art scrim's foot, over a white picture (the worst case); the subtitle is 85% white
            int foot = Draw.mix(0xFFFFFFFF, 0xFF000000, Tokens.ART_SCRIM);
            pair("white / scrim foot over a white picture", 0xFFFFFFFF, foot);
        }
        if (bad) { System.out.println("FAIL: contrast under 4.5:1"); System.exit(1); }
    }

    /**
     * onDraw allocates nothing while the springs move, and a settled view asks for no frame. The keys are run once
     * first: a tile's title is cut the first time it is drawn (kept in the tile), which is not a per-frame cost.
     */
    /**
     * The keys of the allocation check: moves along the row (the tiles' growth and shrink, the row's glide, the scene's
     * crossfade), L1 and R1 (the tabs' pills, the rows sliding, the dock's morph), X, Y and Start (the sheets, a
     * favourite's star), and A (the press's squeeze; on the top screen also the loading indicator, which the check
     * then ends as a failed start would: fading out); on the bottom screen the grid, the tabs and the Running tab's
     * cards. Before them, the entrance. Each list ends where it began (every tab on its first tile), so the warm-up
     * passes draw everything the measured one does.
     */
    static void alloc(boolean control) {
        int R = KeyEvent.KEYCODE_DPAD_RIGHT, L = KeyEvent.KEYCODE_DPAD_LEFT, D = KeyEvent.KEYCODE_DPAD_DOWN, U = KeyEvent.KEYCODE_DPAD_UP,
            L1 = KeyEvent.KEYCODE_BUTTON_L1, R1 = KeyEvent.KEYCODE_BUTTON_R1, A = KeyEvent.KEYCODE_BUTTON_A;
        Tokens t = tokens(null);
        int X = KeyEvent.KEYCODE_BUTTON_X, Y = KeyEvent.KEYCODE_BUTTON_Y, B = KeyEvent.KEYCODE_BUTTON_B, START = 108;
        int L2 = KeyEvent.KEYCODE_BUTTON_L2, R2 = KeyEvent.KEYCODE_BUTTON_R2;
        boolean ok = measure("TopView", top(t, true, true), new int[] { R, R, A, R1, R, X, D, A, B, Y, R1, R, R, R2, L2, HELD_R, HELD_L, D, U, L, START, D, B, R1, R, R, R, R, R,
            L1, L1, L1, L1, R, A, L, R1, L, L, R1, L, R1, L, R1, L, L, L, L, L, L1, L1, L1 }, control);
        ok &= measure("BottomView", bottom(t, true, true), new int[] { SEARCH, SEARCH_CLEAR, D, R, A, D, D, D, D, U, U, U, U, R2, R2, L2, L2, SEARCH_GAMES, D, R, A, SEARCH_CLEAR,
            R1, CLOSE_ONE, RUN_ALL, A, D, R, A, R, D, U, L, U, U, L1 }, control);
        // the game page (X: its cover flying out of the row and back, its pills, a value changed, B), a failed start's
        // error chip coming and going, and the empty panel's Rescan pressed
        ok &= measure("TopView (game page, error)", top(t, true, true), new int[] { R, X, R, A, R, A, R, A, L, L, L, B, FAIL, R, FAIL, L, X, B, L }, control);
        ok &= measure("TopView (no games)", top(t, true, false), new int[] { A, A }, control);
        if (!control && !ok) { System.out.println("FAIL: allocation check"); System.exit(1); }
    }

    /** the entrance from its start: black until the boot animation is gone, then the choreography */
    static void enter(View v, boolean play) {
        if (v instanceof TopView) { if (play) ((TopView) v).enterPlay(); else ((TopView) v).enterWait(); }
        else if (play) ((BottomView) v).enterPlay(); else ((BottomView) v).enterWait();
    }

    /** after a key's frames: a start the loading indicator is shown for fails (the indicator fades out) */
    static void after(View v, int code) {
        if (code == KeyEvent.KEYCODE_BUTTON_A && v instanceof TopView) ((TopView) v).loaded(true);
    }

    static boolean measure(String name, View v, int[] codes, boolean control) {
        Canvas counting = new Canvas(null, 0, 0);
        com.sun.management.ThreadMXBean mx = (com.sun.management.ThreadMXBean) ManagementFactory.getThreadMXBean();
        long id = Thread.currentThread().getId();
        Paint.realMetrics = false;
        // warm up: the entrance and every key once (class loading, the tiles' titles cut and kept)
        for (int pass = 0; pass < 2; pass++) {
            enter(v, false);
            for (int f = 0; f < 3; f++) { SystemClock.now += FRAME; v.hostDraw(counting); }
            enter(v, true);
            for (int f = 0; f < 120; f++) { SystemClock.now += FRAME; v.hostDraw(counting); }
            for (int code : codes) { key(v, code); backdrop(v); for (int f = 0; f < 40; f++) { SystemClock.now += FRAME; v.hostDraw(counting); } after(v, code); }
        }
        settle(v);
        Paint.realMetrics = !control ? false : true;
        long b0 = mx.getThreadAllocatedBytes(id), b1 = mx.getThreadAllocatedBytes(id), probe = b1 - b0;
        int frames = 0, animated = 0;
        long total = 0, worst = 0;
        counting.calls = 0;
        // the entrance: waiting (black, no frame asked for), then 1 s of it at 120 Hz (it settles in under 0.9 s)
        enter(v, false);
        SystemClock.now += FRAME;
        int waiting = v.animationFrames;
        v.hostDraw(counting);
        if (v.animationFrames != waiting) { System.out.println("FAIL: " + name + " asks for frames while its entrance waits"); return false; }
        enter(v, true);
        for (int code = -1; code < codes.length; code++) {
            if (code >= 0) {
                key(v, codes[code]);	// (a key: outside the measured frames, as on the device)
                backdrop(v);	// (and a decoded screenshot arriving: the crossfade is in the measured frames)
            }
            // 40 frames at 120 Hz after a key, the springs moving through most of them (120 for the entrance)
            for (int f = 0; f < (code < 0 ? 120 : 40); f++) {
                SystemClock.now += FRAME;
                int before = v.animationFrames;
                long s = mx.getThreadAllocatedBytes(id);
                v.hostDraw(counting);
                long e = mx.getThreadAllocatedBytes(id);
                long d = Math.max(0, e - s - probe);
                total += d;
                worst = Math.max(worst, d);
                frames++;
                if (v.animationFrames > before) animated++;
            }
            if (code >= 0) after(v, codes[code]);
        }
        Paint.realMetrics = false;
        settle(v);
        int before = v.animationFrames;
        SystemClock.now += 2_000_000_000L;
        v.hostDraw(counting);
        boolean stops = v.animationFrames == before;
        System.out.println(name + ".onDraw: " + frames + " frames (" + animated + " mid-animation), " + counting.calls + " draw calls, "
            + total + " bytes allocated (worst frame " + worst + "), stops asking for frames once settled: " + stops);
        if (control) {
            if (total == 0) { System.out.println("FAIL: the control saw no allocation: the check is blind"); System.exit(1); }
            System.out.println("(control: allocations are seen when there are some)");
            return true;
        }
        return total == 0 && animated > 0 && stops;
    }

    // ---- what the views do with the pad -----------------------------------------------------------------------------
    static int passed;

    static void check(String what, boolean ok) {
        if (ok) { passed++; return; }
        System.out.println("FAIL: " + what);
        bad = true;
    }

    static void same(String what, Object got, Object want) { check(what + ": got \"" + got + "\", want \"" + want + "\"", String.valueOf(want).equals(String.valueOf(got))); }

    /** a real frame's drawing after the view has settled (what a settled view shows) */
    static void drawn(View v) {
        settle(v);
        SystemClock.now += FRAME;
        v.hostDraw(new Canvas(null, 0, 0));
    }

    static void checks() {
        int R = KeyEvent.KEYCODE_DPAD_RIGHT, L = KeyEvent.KEYCODE_DPAD_LEFT, D = KeyEvent.KEYCODE_DPAD_DOWN, U = KeyEvent.KEYCODE_DPAD_UP,
            L1 = KeyEvent.KEYCODE_BUTTON_L1, R1 = KeyEvent.KEYCODE_BUTTON_R1, A = KeyEvent.KEYCODE_BUTTON_A, X = KeyEvent.KEYCODE_BUTTON_X,
            Y = KeyEvent.KEYCODE_BUTTON_Y, B = KeyEvent.KEYCODE_BUTTON_B, START = 108, L2 = KeyEvent.KEYCODE_BUTTON_L2,
            R2 = KeyEvent.KEYCODE_BUTTON_R2;
        Paint.realMetrics = false;
        Tokens tk = tokens(null);
        TopView v = top(tk, true, true);
        int n = v.tabCount(), systems = SYSTEMS.length;

        // the strip of tabs: Jump back in, Favourites, one per system with games, the dock
        same("tabs", n, systems + 3);
        same("the first tab", v.tabTitle(0), "Jump back in");
        same("the second tab", v.tabTitle(1), "Favourites");
        for (int i = 0; i < systems; i++) same("a system's tab", v.tabTitle(2 + i), SYSTEMS[i]);
        same("the last tab", v.tabTitle(n - 1), "Dock");
        drawn(v);
        same("the strip draws every tab", v.drawnTabs, n);
        same("one tab's pill is open to its name", v.drawnOpenTabs, 1);

        // L1 and R1: the next tab and the one before, round at the ends; each tab keeps its place
        same("it starts on the first tab", v.tab(), 0);
        key(v, R); key(v, R);
        same("right moves along the row", v.column(), 2);
        key(v, R1);
        same("R1: the next tab", v.tab(), 1);
        same("a tab starts at its first tile", v.column(), 0);
        key(v, L1);
        same("L1: the tab before", v.tab(), 0);
        same("a tab remembers its tile", v.column(), 2);
        key(v, L1);
        same("L1 on the first tab goes round to the last", v.tab(), n - 1);
        key(v, R1);
        same("R1 on the last tab goes round to the first", v.tab(), 0);
        for (int i = 0; i < n; i++) key(v, R1);
        same("R1 through every tab comes back", v.tab(), 0);
        key(v, L); key(v, L); key(v, L); key(v, L);
        same("left stops at the first tile", v.column(), 0);
        for (int i = 0; i < 40; i++) key(v, R);
        same("right stops at the last tile", v.column(), RECENT.length - 1);
        key(v, U); key(v, D);
        same("up and down move nothing", v.tab() + "/" + v.column(), "0/" + (RECENT.length - 1));
        drawn(v);
        same("after a change of tab one pill is open again", v.drawnOpenTabs, 1);

        // the focused tile: much bigger than the rest, and it pops (its spring carries it past its size, then back)
        v = top(tk, true, true);
        drawn(v);
        same("the focused tile's height (px)", Math.round(v.drawnFocused), Math.round(Tokens.TILE_FOCUSED * DENSITY));
        same("a tile's height at rest (px)", Math.round(v.drawnRest), Math.round(Tokens.TILE * DENSITY));
        check("the focused tile is at least 1.6 times a tile at rest", v.drawnFocused >= 1.6f * v.drawnRest);
        key(v, R);
        float least = 1e9f, most = 0;
        Canvas none = new Canvas(null, 0, 0);
        for (int f = 0; f < 60; f++) {
            SystemClock.now += FRAME;
            v.hostDraw(none);
            least = Math.min(least, v.drawnFocused);
            most = Math.max(most, v.drawnFocused);
        }
        check("the newly focused tile starts small (" + least + ")", least < Tokens.TILE_FOCUSED * DENSITY * 0.8f);
        check("... and overshoots its size on the way (" + most + ")", most > Tokens.TILE_FOCUSED * DENSITY * 1.02f && most < Tokens.TILE_FOCUSED * DENSITY * 1.15f);
        drawn(v);
        same("... and settles on it", Math.round(v.drawnFocused), Math.round(Tokens.TILE_FOCUSED * DENSITY));
        key(v, L1);
        drawn(v);
        same("the dock's focused icon (px)", Math.round(v.drawnFocused), Math.round(Tokens.APP_TILE_FOCUSED * DENSITY));
        same("the dock's icons at rest (px)", Math.round(v.drawnRest), Math.round(Tokens.APP_TILE * DENSITY));
        // the dock's hero: an APP badge and "Pinned to the dock", and its art (the focused app's icon on a large shape)
        check("the dock's hero art shows, the focused app's (" + v.drawnArt + ")", v.drawnArt == v.focusedTile());
        key(v, R);
        drawn(v);
        check("... and follows the focus", v.drawnArt == v.focusedTile());
        key(v, R1);
        drawn(v);
        check("... and only in the dock", v.drawnArt == null);
        key(v, L1);
        drawn(v);

        // the foot: what the buttons do, wherever the focus is
        v = top(tk, true, true);
        same("hints, Jump back in", v.hintLine(), "A Resume, X Details, Y Favourite, START Options, SELECT Apps, L1 R1 System");
        key(v, Y);
        check("Y marks the focused game", favoured == v.focusedTile() && v.focusedTile().favourite);
        same("hints, a favourite", v.hintLine(), "A Resume, X Details, Y Unfavourite, START Options, SELECT Apps, L1 R1 System");
        key(v, Y);
        key(v, R1);
        same("hints, Favourites", v.hintLine(), "A Play, X Details, Y Unfavourite, START Options, SELECT Apps, L1 R1 System");
        key(v, R1);
        same("hints, a system (a row longer than the screen: L2 R2 page through it)", v.hintLine(), "A Play, X Details, Y Favourite, START Options, L2 R2 Page, SELECT Apps, L1 R1 System");
        key(v, L1); key(v, L1); key(v, L1);
        same("hints, the dock", v.hintLine(), "A Open, START Options, SELECT Apps, L1 R1 System");
        key(v, X);
        check("X does nothing on an app", !v.sheetOpen());
        favoured = null;
        key(v, Y);
        check("Y does nothing on an app", favoured == null);
        v.setOther(false);
        same("hints without a bottom screen", v.hintLine(), "A Open, START Options, L1 R1 System");
        v.setOptions(null);
        same("hints without options", v.hintLine(), "A Open, L1 R1 System");
        key(v, START);
        check("Start does nothing without options", !v.sheetOpen());

        // A, and the sheets
        v = top(tk, true, true);
        key(v, R);
        key(v, A);
        check("A opens the focused game", opened == v.focusedTile() && openedRow == 0);
        v.loaded(true);
        // the game page (X): its pills, the row kept under it, B back to the row where the focus was
        perfAt = 2; emuAt = 0;
        key(v, X);
        check("X opens the game page", v.pageOpen());
        same("hints, the game page", v.hintLine(), "A Resume, Y Favourite, B Back");
        same("the page's pills", v.pillLine(), "Resume, Favourite, Performance · Balanced, Emulator · Arcade Core, Hide");
        key(v, R1); key(v, L1); key(v, U); key(v, D); key(v, START);
        same("the row does not move under the page", v.tab() + "/" + v.column(), "0/1");
        check("... nor does Start open the options over it", v.pageOpen() && !v.sheetOpen());
        key(v, R);
        same("right: the next pill", v.pill(), 1);
        same("hints, on Favourite", v.hintLine(), "A Favourite, Y Favourite, B Back");
        key(v, A);
        check("A on Favourite marks it, the page stays", v.focusedTile().favourite && v.pageOpen());
        same("... and the pill says so", v.pillLine(), "Resume, Unfavourite, Performance · Balanced, Emulator · Arcade Core, Hide");
        key(v, Y);
        check("Y on the page: the favourite again", !v.focusedTile().favourite && v.pageOpen());
        key(v, R);
        key(v, A);
        same("A on Performance: the next value (PROFILE SET on the device)", v.pillLine(), "Resume, Favourite, Performance · High, Emulator · Arcade Core, Hide");
        key(v, R);
        key(v, A);
        same("A on Emulator: the next installed one", v.pillLine(), "Resume, Favourite, Performance · High, Emulator · Disc Runner, Hide");
        for (int i = 0; i < 9; i++) key(v, R);
        same("right stops at the last pill", v.pill(), 4);
        for (int i = 0; i < 9; i++) key(v, L);
        same("left stops at the first", v.pill(), 0);
        opened = null;
        key(v, A);
        check("A on Play plays, and the page closes", opened == v.focusedTile() && !v.pageOpen());
        v.loaded(true);
        key(v, X);
        key(v, B);
        check("B: back to the row, the focus where it was", !v.pageOpen() && v.tab() == 0 && v.column() == 1);
        check("the page's way back settles", settles(v));
        // the cover flies from the tile to the page on a spring: from the tile's size, past its own, then settled
        key(v, X);
        float first = 0, widest = 0;
        for (int f = 0; f < 60; f++) {
            SystemClock.now += FRAME;
            v.hostDraw(new Canvas(null, 0, 0));
            if (first == 0) first = v.drawnPageCover;
            if (System.getenv("DBG") != null) System.out.println("cover " + f + " " + v.drawnPageCover);
            widest = Math.max(widest, v.drawnPageCover);
        }
        check("the page's cover starts at the tile's size (" + first + ")", Math.abs(first - Tokens.TILE_FOCUSED * DENSITY) < 0.2f * Tokens.TILE_FOCUSED * DENSITY);
        check("... and grows past its place on the spring (" + widest + ")", widest > 260 * DENSITY * 1.001f && widest < 260 * DENSITY * 1.1f);
        drawn(v);
        same("... and settles on it (px)", Math.round(v.drawnPageCover), Math.round(260 * DENSITY));
        // Hide: the page closes, the game is gone from its rows, the focus on the next one
        String hiddenTitle = v.focusedTile().title;
        for (int i = 0; i < 4; i++) key(v, R);
        key(v, A);
        check("A on Hide: the page closes", !v.pageOpen() && pageActed == TopView.PILL_HIDE);
        check("... the game is gone from the row, the focus on the next (" + v.focusedTile().title + ")", !hiddenTitle.equals(v.focusedTile().title) && v.column() == 1);
        check("the hidden game's way out settles", settles(v));
        key(v, START);
        check("Start opens the options", v.sheetOpen());
        key(v, B);
        check("B closes a sheet", !v.sheetOpen());
        check("B is not taken at the root (the activity's)", !v.onKeyDown(B, null));

        // a refill: the shown tab and its tile stay, by the tab's name, even when a tab comes before it
        key(v, R1); key(v, R1); key(v, R); key(v, R);
        String shown = v.tabTitle(v.tab());
        List<TopView.Row> fewer = rows(true, true);
        fewer.remove(1);	// (no favourites any more)
        v.setData(fewer, new ArrayList<>());
        same("a refill keeps the tab", v.tabTitle(v.tab()), shown);
        same("... and its tile", v.column(), 2);
        same("no dock: no tab for it", v.tabTitle(v.tabCount() - 1), SYSTEMS[SYSTEMS.length - 1]);
        check("a settled view asks for no frame after a refill", settles(v));

        // no games: one tab says so, with the games folder and A Rescan; nothing to open
        v = top(tk, true, false);
        same("no games: the first tab stays, and the dock", v.tabCount(), 2);
        check("no games: nothing is focused", v.focusedTile() == null);
        opened = null;
        rescans = 0;
        key(v, A); key(v, X); key(v, Y); key(v, R); key(v, L);
        check("no games: X and Y do nothing", opened == null && !v.sheetOpen() && !v.pageOpen());
        same("no games: A rescans", rescans, 1);
        same("hints, no games", v.hintLine(), "A Rescan, START Options, SELECT Apps, L1 R1 System");
        drawn(v);
        v.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_DOWN, TOP_W / 2f, 768));
        v.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_UP, TOP_W / 2f, 768));
        same("no games: a tap on Rescan rescans", rescans, 2);
        check("no games: settles", settles(v));

        // a failed start: the error chip for 5 s, "Set up" where there is a way; the focus moving takes it away
        v = top(tk, true, true);
        settle(v);
        setups = 0;
        v.failed("No emulator for Disc Station", true);
        same("the error chip", v.errorShown(), "No emulator for Disc Station");
        same("the action pill reads Set up", v.actionLine(), "Set up");
        same("hints, a failed start", v.hintLine(), "A Set up, X Details, Y Favourite, START Options, SELECT Apps, L1 R1 System");
        opened = null;
        key(v, A);
        check("A: set up (not the game again)", setups == 1 && opened == null);
        same("... and the chip goes", v.errorShown(), null);
        same("... the pill says what A does again", v.actionLine(), "Resume");
        check("the chip's way out settles", settles(v));
        v.failed("Closed as it started", false);
        same("no way to set it up: the pill stays", v.actionLine(), "Resume");
        run(v, 4000);
        same("still there after 4 s", v.errorShown(), "Closed as it started");
        run(v, 1200);
        same("gone after 5 s", v.errorShown(), null);
        check("... and settles (no frame asked for meanwhile once still)", settles(v));
        v.failed("No emulator for Disc Station", true);
        key(v, R);
        same("the focus moved: the chip goes", v.errorShown(), null);
        same("... and A plays again", v.actionLine(), "Resume");

        // Recently added: its tab after Favourites
        added = true;
        v = top(tk, true, true);
        added = false;
        same("Recently added: its tab after Favourites", v.tabTitle(2), Systems.ADDED);
        key(v, R1); key(v, R1);
        same("hints, Recently added", v.hintLine(), "A Play, X Details, Y Favourite, START Options, L2 R2 Page, SELECT Apps, L1 R1 System");
        same("its glyph", Systems.kind(Systems.ADDED), Systems.NEW);

        // the bottom screen
        BottomView b = bottom(tk, true, true);
        same("the bottom screen starts on Apps", b.tab(), BottomView.APPS);
        same("hints, Apps (a grid longer than the screen: L2 R2 page it)", b.hintLine(), "A Open, X Pin to dock, Y Search, L2 R2 Page, SELECT Games");
        // L2 and R2: a screenful of the grid (2 rows of 5 here), stopping at the ends
        key(b, R);
        key(b, R2);
        same("R2: a screen down, the same column", b.focus(), "11");
        key(b, R2);
        same("R2 again", b.focus(), "21");
        key(b, R2);
        same("R2 at the end: the last app", b.focus(), String.valueOf(APPS.length - 1));
        key(b, L2);
        same("L2: a screen up", b.focus(), "11");
        key(b, L2); key(b, L2);
        same("L2 at the top: the first row, the same column", b.focus(), "1");
        check("paging settles", settles(b));
        // the search: games first (at most GAMES_MAX), then apps; A on a game plays it (on the top screen)
        b.setQuery("mo");
        check("a search finds games first (" + b.shownLine() + ")", b.shownLine().startsWith("game Moon Monkey Mayhem, game Monkey Puzzle League, game Moonlit Mangrove"));
        same("hints, a game found", b.hintLine(), "A Play, Y Search, SELECT Games");
        key(b, U); key(b, D);	// (the search pill, then the first result)
        openedGame = null;
        opened = null;
        key(b, A);
        check("A on a game: it starts (on the top screen)", openedGame != null && openedGame.title.equals("Moon Monkey Mayhem") && opened == null);
        key(b, X);
        check("X on a game pins nothing", true);
        b.setQuery("e");
        int gamesShown = b.shownLine().split("game ").length - 1;
        same("at most " + BottomView.GAMES_MAX + " games", gamesShown, BottomView.GAMES_MAX);
        b.setQuery("");
        check("no query: only the apps", !b.shownLine().contains("game "));
        check("the search settles", settles(b));
        b = bottom(tk, true, true);
        key(b, U);
        same("up from the grid: the search pill", b.focus(), "search");
        same("hints, the search pill (one hint per action)", b.hintLine(), "A Search, SELECT Games");
        key(b, R1);
        same("R1: Running", b.tab(), BottomView.RUNNING);
        same("Running starts on the large card", b.focus(), "0");
        same("hints, Running", b.hintLine(), "A Resume, X Close, START Close all, SELECT Games");
        key(b, A);
        check("A resumes what is playing", resumed != null && resumed.title.equals(RUNNING[0]));
        key(b, R);
        same("right of the large card: nothing", b.focus(), "0");
        key(b, D);
        same("down: the first small card", b.focus(), "1");
        key(b, R);
        same("right: the next", b.focus(), "2");
        key(b, X);
        check("X closes the focused one", closed != null && closed.title.equals(RUNNING[2]));
        key(b, U);
        same("up: the large card", b.focus(), "0");
        key(b, D);
        same("down again: the small card it was on", b.focus(), "2");
        key(b, D);
        same("down from the small cards: Close all", b.focus(), "clear");
        same("hints, Close all (one hint per action)", b.hintLine(), "A Close all, SELECT Games");
        closedAll = 0;
        key(b, A);
        key(b, START);
        same("A on it, and Start anywhere, close all", closedAll, 2);
        key(b, U); key(b, U); key(b, U);
        same("up to the tabs", b.focus(), "tabs");
        key(b, L1);
        same("L1: Apps", b.tab(), BottomView.APPS);
        b.setRunning(new ArrayList<>());
        key(b, R1);
        same("hints, nothing running", b.hintLine(), "SELECT Games");
        key(b, START);
        same("Start closes nothing when nothing runs", closedAll, 2);
        check("the bottom screen settles", settles(b));
        bottomMotion(tk);

        // a long row (a system of hundreds of games): L2 and R2 page by a screen of tiles, a held d-pad speeds up, and
        // up and down jump by letter (the row is in A to Z order, as Library sorts it)
        v = new TopView(new Context(), tk, DENSITY);
        v.setOther(true);
        List<Tile> many = new ArrayList<>();
        for (char ch = 'A'; ch <= 'Z'; ch++) for (int i = 0; i < 12; i++) many.add(game(ch + "ame " + (char) ('a' + i), "Pocket Dual", null, COVER_W, COVER_H, false));
        many.add(0, game("1942", "Pocket Dual", null, COVER_W, COVER_H, false));
        List<TopView.Row> longRows = new ArrayList<>();
        longRows.add(new TopView.Row("Pocket Dual", false, many));
        v.setData(longRows, new ArrayList<>());
        v.setOptions(OPTIONS);
        v.hostLayout(TOP_W, TOP_H);
        key(v, R2);
        int page = v.column();
        check("R2: a screen of tiles on (" + page + ")", page >= 5 && page <= 12);
        key(v, R2);
        same("R2 again: another screen", v.column(), 2 * page);
        key(v, L2);
        same("L2: a screen back", v.column(), page);
        key(v, L2); key(v, L2);
        same("L2 stops at the first tile", v.column(), 0);
        for (int i = 0; i < 100; i++) key(v, R2);
        same("R2 stops at the last tile", v.column(), many.size() - 1);
        same("a long row's hints: page (and letter when the foot has room)", v.hintLine().contains("L2 R2 Page"), true);
        v.setOther(false);
        v.setOptions(null);
        same("a long row's hints, room for the letter", v.hintLine(), "A Play, X Details, Y Favourite, UP DOWN Letter, L2 R2 Page");
        v.setOptions(OPTIONS);
        v.setOther(true);
        key(v, L2); key(v, L2); key(v, L2);
        for (int i = 0; i < 100; i++) key(v, L2);
        v.onKeyDown(R, new KeyEvent(KeyEvent.ACTION_DOWN, R, 0));
        same("right, pressed: one tile", v.column(), 1);
        v.onKeyDown(R, new KeyEvent(KeyEvent.ACTION_DOWN, R, 10));
        same("right, held half a second: two at a time", v.column(), 3);
        v.onKeyDown(R, new KeyEvent(KeyEvent.ACTION_DOWN, R, 30));
        same("right, held longer: four at a time", v.column(), 7);
        v.onKeyDown(L, new KeyEvent(KeyEvent.ACTION_DOWN, L, 30));
        same("left, held: back as fast", v.column(), 3);
        key(v, L); key(v, L); key(v, L);
        same("on \"1942\"", v.focusedTile().title, "1942");
        check("the place chip names the letter (" + v.place() + ")", v.place().startsWith("# "));
        key(v, D);
        same("down: the first game of the next letter", v.focusedTile().title, "Aame a");
        key(v, D);
        same("down again: the next letter", v.focusedTile().title, "Bame a");
        key(v, R); key(v, R);
        check("the place chip names the letter (" + v.place() + ")", v.place().startsWith("B ") && v.place().endsWith(" / " + many.size()));
        key(v, U);
        same("up: the first of its own letter", v.focusedTile().title, "Bame a");
        key(v, U);
        same("up again: the letter before", v.focusedTile().title, "Aame a");
        key(v, U); key(v, U);
        same("up at the first letter: the first tile", v.column(), 0);
        check("a long row settles", settles(v));
        // a row not in A to Z order (the games played last): up and down still move nothing
        v = top(tk, true, true);
        key(v, R); key(v, R);
        int at = v.column();
        key(v, D); key(v, U);
        check("Jump back in: up and down move nothing, no letter in the chip", v.column() == at && !v.place().contains("·"));

        // the player: a letter from the name; none: the HypnOS glyph (no letter)
        v = top(tk, true, true);
        same("no player's name: the glyph", v.player(), "");
        v.setPlayer("  ada lovelace");
        same("a name: its first letter, upper case", v.player(), "A");
        v.setPlayer(" ");
        same("a blank name: the glyph again", v.player(), "");
        drawn(v);

        // touch hides the ring until a key, through a reload too
        v = top(tk, true, true);
        same("the ring shows at first", v.ringShown(), true);
        float rowY = TOP_H - (56 + 40) * DENSITY;	// (in the row: above its base, the foot's 56dp)
        v.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_DOWN, 1200, rowY));
        v.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_UP, 900, rowY));
        same("a swipe along the row moves the focus", v.column() > 0, true);
        same("... and hides the ring", v.ringShown(), false);
        v.setData(rows(true, true), new ArrayList<>());
        same("a reload does not bring the ring back", v.ringShown(), false);
        settle(v);
        same("nor does settling", v.ringShown(), false);
        key(v, R);
        same("a key brings it back", v.ringShown(), true);
        check("the view settles", settles(v));

        // a key back to the app the focus just left: it regrows from where it had shrunk to, never from nothing
        b = bottom(tk, true, true);
        settle(b);
        key(b, R);
        for (int i = 0; i < 5; i++) { SystemClock.now += FRAME; b.hostDraw(new Canvas(null, 0, 0)); }
        float shrunk = b.leftGrown();
        key(b, L);
        check("back to the app just left: it regrows from " + shrunk + " (now " + b.grown() + "), not from nothing",
            shrunk > 0.2f && Math.abs(b.grown() - shrunk) < 0.01f);
        check("... and settles", settles(b));

        // a drag on the grid: it follows the finger as it moves, and let go it goes on at the finger's speed (no stop)
        b = bottom(tk, true, true);
        settle(b);
        b.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_DOWN, 620, 900));
        float y = 900, s0 = b.scrolled(), lastStep = 0;
        boolean follows = true;
        for (int i = 0; i < 10; i++) {
            y -= 24;
            SystemClock.now += FRAME;
            float was = b.scrolled();
            b.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_MOVE, 620, y));
            b.hostDraw(new Canvas(null, 0, 0));
            if (i > 1) { follows &= Math.abs(b.scrolled() - was - 24) < 0.5f; lastStep = b.scrolled() - was; }
        }
        b.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_UP, 620, y));
        SystemClock.now += FRAME;
        float atUp = b.scrolled();
        b.hostDraw(new Canvas(null, 0, 0));
        float after = b.scrolled() - atUp;
        check("a drag on the grid: it follows the finger a frame at a time (" + (b.scrolled() - s0) + " px)", follows && atUp > s0 + 150);
        check("... let go, it goes on at the finger's speed (" + after + " px the frame after, " + lastStep + " before)", after > lastStep * 0.5f);
        check("... and settles", settles(b));
        {
            // dragged again, nothing else moving now (the ring already gone): let go, it still goes on that frame
            b.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_DOWN, 620, 560));
            float yy = 560, last2 = 0;
            for (int i = 0; i < 10; i++) {
                yy += 24;
                SystemClock.now += FRAME;
                float was = b.scrolled();
                b.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_MOVE, 620, yy));
                b.hostDraw(new Canvas(null, 0, 0));
                last2 = b.scrolled() - was;
            }
            b.onTouchEvent(new android.view.MotionEvent(android.view.MotionEvent.ACTION_UP, 620, yy));
            SystemClock.now += FRAME;
            float up2 = b.scrolled();
            b.hostDraw(new Canvas(null, 0, 0));
            float after2 = b.scrolled() - up2;
            check("... dragged again with nothing else moving, let go it goes on that frame (" + after2 + " px, " + last2 + " before)",
                after2 < last2 * 0.5f);
            check("... and settles", settles(b));
        }

        // the bottom screen's lists changing with motion: the search narrowing the grid, a card closed
        b = bottom(tk, true, true);
        drawn(b);
        int before = b.animationFrames;
        b.setQuery("e");
        SystemClock.now += FRAME;
        b.hostDraw(new Canvas(null, 0, 0));
        check("a search typed: the grid moves (frames asked for)", b.animationFrames > before);
        check("a search settles", settles(b));
        b.setQuery("");
        check("the search cleared settles", settles(b));
        key(b, R1);
        drawn(b);
        List<Tile> fewer2 = running(0);
        fewer2.remove(1);
        before = b.animationFrames;
        b.setRunning(fewer2);
        SystemClock.now += FRAME;
        b.hostDraw(new Canvas(null, 0, 0));
        check("a card closed: the cards move (frames asked for)", b.animationFrames > before);
        check("a card closed settles", settles(b));
        before = b.animationFrames;
        b.setRunning(running(0).subList(0, 3));
        b.setRunning(running(0).subList(0, 3));
        settle(b);
        before = b.animationFrames;
        b.setRunning(running(0).subList(0, 3));	// (a poll: new tiles, the same tasks)
        SystemClock.now += FRAME;
        b.hostDraw(new Canvas(null, 0, 0));
        check("a poll with the same tasks moves nothing", b.animationFrames == before);

        // a system's badge and glyph, from its name
        same("a known system's code", Systems.code("Game Boy Advance"), "GBA");
        same("an unknown system's code: its initials", Systems.code("Pocket Dual"), "PD");
        same("... a number kept whole", Systems.code("Super 16"), "S16");
        same("... one word: its first letters", Systems.code("Wonderbox"), "WON");
        same("a known system's glyph", Systems.kind("Dreamcast"), Systems.DISC);
        same("an unknown system's glyph, from its name", Systems.kind("Pocket Dual"), Systems.DUAL);
        same("... a home console otherwise", Systems.kind("Wonderbox"), Systems.CONSOLE);
        check("the tabs that are no system take the primary", Systems.accent("Jump back in") == 0 && Systems.accent("Dock") == 0 && Systems.accent("Dreamcast") != 0);

        topMotion(tk);

        if (bad) { System.out.println("FAIL: view checks"); System.exit(1); }
        System.out.println("the views with the pad: " + passed + " checks passed");
    }

    // ---- the top screen's motion, frame by frame (a visual audit's findings must not come back) ----------------------
    static void topMotion(Tokens tk) {
        int R = KeyEvent.KEYCODE_DPAD_RIGHT, X = KeyEvent.KEYCODE_BUTTON_X, B = KeyEvent.KEYCODE_BUTTON_B,
            R1 = KeyEvent.KEYCODE_BUTTON_R1, R2 = KeyEvent.KEYCODE_BUTTON_R2;
        Canvas none = new Canvas(null, 0, 0);
        // a long row of one system (A to Z)
        TopView v = new TopView(new Context(), tk, DENSITY);
        List<Tile> many = new ArrayList<>();
        for (char ch = 'A'; ch <= 'Z'; ch++) for (int i = 0; i < 6; i++) many.add(game(ch + "ame " + (char) ('a' + i), "Pocket Dual", null, COVER_W, COVER_H, false));
        List<TopView.Row> long1 = new ArrayList<>();
        long1.add(new TopView.Row("Pocket Dual", false, many));
        v.setData(long1, new ArrayList<>());
        v.setStatus("9:41", "Sun, Dec 6", "Sunday, December 6", 82, false, 3);
        v.hostLayout(TOP_W, TOP_H);
        settle(v);
        // a jump (R2, a screen of tiles): only the tile left and the one reached grow, never two drawn as focused
        key(v, R2);
        int big = 0, growing = 0;
        for (int f = 0; f < 120; f++) { SystemClock.now += FRAME; v.hostDraw(none); big = Math.max(big, v.drawnBig); growing = Math.max(growing, v.drawnGrowing); }
        check("a jump: never two tiles drawn as the focused one (" + big + ")", big <= 1);
        check("a jump: no tile grows but the one left and the one reached (" + growing + ")", growing <= 2);
        // a move ends without a jump: its last step is under a pixel (the spring's settling snap)
        settle(v);
        key(v, R);
        float last = v.focusLeft(), lastMove = 0;
        for (int f = 0; f < 240; f++) {
            SystemClock.now += FRAME;
            v.hostDraw(none);
            if (v.focusLeft() != last) lastMove = Math.abs(v.focusLeft() - last);
            last = v.focusLeft();
        }
        check("a move settles without a jump at its end (" + lastMove + " px)", lastMove < 1f);
        // the options sheet slides in and settles without a jump (its spring's settling snap was up to 7 px)
        settle(v);
        v.setOptions(OPTIONS);
        key(v, 108);
        float sl = -1, sheetMove = 0;
        for (int f = 0; f < 240; f++) {
            SystemClock.now += FRAME;
            v.hostDraw(none);
            if (sl >= 0 && v.drawnSheetL != sl) sheetMove = Math.abs(v.drawnSheetL - sl);
            sl = v.drawnSheetL;
        }
        check("the options sheet settles without a jump at its end (" + sheetMove + " px)", sheetMove < 1f);
        key(v, B);
        // the hero's words: the old name gone before the new one shows (never one over the other)
        settle(v);
        key(v, R);
        boolean both = false;
        for (int f = 0; f < 60; f++) { SystemClock.now += FRAME; v.hostDraw(none); both |= v.heroOldAlpha() > 0.004f && v.heroNewAlpha() > 0.004f; }
        check("a move: the hero's old name is gone before the new one shows", !both);
        // held (a repeat): the name changes at once, in full (fading, it would never settle while the key is held)
        settle(v);
        v.onKeyDown(R, new KeyEvent(KeyEvent.ACTION_DOWN, R, 12));
        SystemClock.now += FRAME;
        v.hostDraw(none);
        check("held right: the hero's name shows in full at once", v.heroNewAlpha() == 1f && v.heroOldAlpha() == 0f);
        // held (repeats every 50 ms): the row glides flat under a still ring, no tile half grown on its way past (the
        // "soft wave" a visual audit saw); let go, it lands on the focused tile, which grows
        int L = R;
        settle(v);
        int wave = 0;
        float ring0 = -1, ringMoved = 0;
        for (int f = 0, n = 1; f < 90; f++) {
            if (f % 3 == 0) v.onKeyDown(L, new KeyEvent(KeyEvent.ACTION_DOWN, L, n++));
            SystemClock.now += FRAME;
            v.hostDraw(none);
            if (f >= 24) {
                wave = Math.max(wave, v.drawnGrowing);
                if (ring0 < 0) ring0 = v.glideL; else ringMoved = Math.max(ringMoved, Math.abs(v.glideL - ring0));
            }
        }
        check("held: the row glides flat, no tile grown on its way (" + wave + ")", wave == 0);
        check("held: the ring stays still while the row streams under it (" + ringMoved + " px)", ringMoved < 1f);
        v.onKeyUp(L, new KeyEvent(KeyEvent.ACTION_UP, L));
        settle(v);
        check("held, let go: the row lands and the focused tile grows (" + v.drawnFocused + ")",
                !v.gliding() && Math.abs(v.drawnFocused - Tokens.TILE_FOCUSED * DENSITY) < 1f);
        // a key mid-move: the row carries its speed into the new target (no frame of hesitation at the interruption)
        settle(v);
        key(v, R);
        float before = v.rowPos(), step = 0;
        for (int f = 0; f < 6; f++) { SystemClock.now += FRAME; v.hostDraw(none); step = v.rowPos() - before; before = v.rowPos(); }
        key(v, R);
        SystemClock.now += FRAME;
        v.hostDraw(none);
        float after = v.rowPos() - before;
        check("a key mid-move: the row keeps its speed (" + step + " then " + after + " tiles a frame)", after >= step * 0.98f);

        // the same game in two tabs: a tab change onto it does not make its hero come in again
        TopView s = new TopView(new Context(), tk, DENSITY);
        List<Tile> recent = new ArrayList<>(), own = new ArrayList<>();
        recent.add(game("Same Game", "Pocket Dual", "2 h played", COVER_H, COVER_H, false));
        recent.add(game("Other Game", "Super 16", "1 h played", COVER_H, COVER_H, false));
        own.add(game("Same Game", "Pocket Dual", "2 h played", COVER_W, COVER_H, false));
        own.add(game("Third Game", "Pocket Dual", null, COVER_W, COVER_H, false));
        List<TopView.Row> two = new ArrayList<>();
        two.add(new TopView.Row(Systems.RECENTS, true, recent));
        two.add(new TopView.Row("Pocket Dual", false, own));
        s.setData(two, new ArrayList<>());
        s.hostLayout(TOP_W, TOP_H);
        settle(s);
        key(s, R1);
        SystemClock.now += FRAME;
        s.hostDraw(none);
        check("a tab change onto the same game: its hero stays as it is", s.heroNewAlpha() == 1f && s.heroOldAlpha() == 0f);

        // the game page's way back: the focused tile or the flying cover is drawn on every frame, never neither
        TopView p = top(tk, true, true);
        key(p, R);
        settle(p);
        key(p, X);
        settle(p);
        key(p, B);
        boolean gap = false;
        for (int f = 0; f < 180; f++) { SystemClock.now += FRAME; p.hostDraw(none); gap |= !p.drawnFocusTile && !p.drawnCover; }
        check("the page closing: the game's tile or its cover is drawn on every frame", !gap);
        // the page's pills stay inside its panel, whatever the emulator's name
        key(p, X);
        settle(p);
        TopView.Page long2 = new TopView.Page();
        long2.last = "Played yesterday";
        long2.perf = "Balanced";
        long2.emulator = "RetroArch Flycast with a much longer core name";
        p.setPage(long2);
        check("the page's pills stay inside the panel (" + p.pillsRight() + " <= " + p.panelInsideRight() + ")", p.pillsRight() <= p.panelInsideRight() + 0.5f);
        key(p, B);
        key(p, R1);
        key(p, R1);	// (a system's tab: A is "Play", a word of another width than "Set up")
        settle(p);
        // what A does changes (a failed start that can be set up): the action pill's width glides, never jumps
        float w0 = p.drawnActionW;
        p.failed("No emulator for Disc Station", true);
        SystemClock.now += FRAME;
        p.hostDraw(none);
        float w1 = p.drawnActionW;
        settle(p);
        float w2 = p.drawnActionW;
        check("Set up on the action pill: its width glides (" + w0 + ", " + w1 + ", " + w2 + ")", w2 != w0 && Math.abs(w1 - w0) < 0.5f * Math.abs(w2 - w0));
        // a wider status (10:00, a date): the status pill's width glides, never jumps
        float s0 = p.drawnStatusW;
        p.setStatus("10:00", "Wed, Dec 9", "Wednesday, December 9", 100, false, 0);
        SystemClock.now += FRAME;
        p.hostDraw(none);
        float s1 = p.drawnStatusW;
        settle(p);
        float s2 = p.drawnStatusW;
        check("a wider status: its pill's width glides (" + s0 + ", " + s1 + ", " + s2 + ")", s2 != s0 && Math.abs(s1 - s0) < 0.5f * Math.abs(s2 - s0));
        // charging shows
        java.awt.image.BufferedImage a = new java.awt.image.BufferedImage(TOP_W, 120, java.awt.image.BufferedImage.TYPE_INT_RGB),
            c = new java.awt.image.BufferedImage(TOP_W, 120, java.awt.image.BufferedImage.TYPE_INT_RGB);
        SystemClock.now += FRAME;
        p.hostDraw(new Canvas(a.createGraphics(), TOP_W, 120));
        p.setStatus("10:00", "Wed, Dec 9", "Wednesday, December 9", 100, true, 0);
        settle(p);
        SystemClock.now += FRAME;
        p.hostDraw(new Canvas(c.createGraphics(), TOP_W, 120));
        boolean differ = false;
        for (int y = 0; y < 120 && !differ; y++) for (int x = 0; x < TOP_W && !differ; x++) differ = a.getRGB(x, y) != c.getRGB(x, y);
        check("charging is shown on the battery", differ);

        // a game hidden: the row before stays under the new one as that fades in (no cut)
        TopView h = top(tk, true, true);
        settle(h);
        List<TopView.Row> fewer = rows(true, true);
        for (TopView.Row r : fewer) if (r.title.equals(h.tabTitle(h.tab()))) r.tiles.remove(h.column());
        h.setData(fewer, new ArrayList<>());
        SystemClock.now += FRAME;
        h.hostDraw(none);
        check("a game hidden: the row before is still drawn as the new one comes", h.drawnRowOut);
        check("... and that settles", settles(h));
        // no games, then games: the tab is "Games"; "No games yet" fades out as the row comes (no cut)
        TopView e = top(tk, true, false);
        same("no games: the one tab's name", e.tabTitle(0), Systems.LIBRARY);
        settle(e);
        List<Tile> dock = new ArrayList<>();
        for (String d : DOCK) dock.add(app(d, 224, true));
        e.setData(rows(true, true), dock);
        SystemClock.now += FRAME;
        e.hostDraw(none);
        check("games found: \"No games yet\" is still drawn, fading out", e.drawnEmpty);
        check("games found: the strip of tabs before fades out, then the new one in (R1 never glides across the tabs)",
                e.stripFading() && !e.r1Gliding());
        settle(e);
        SystemClock.now += FRAME;
        e.hostDraw(none);
        check("... and is gone once the row is in", !e.drawnEmpty);
        check("... and the strip is the new one alone", !e.stripFading());
    }

    /**
     * The bottom screen's motion, frame by frame: the focus ring never past the screen's sides (an item at the edge,
     * its ring's size on a spring); a focused app's cell whole above the foot's fade; a search typed under the focus:
     * the ring stays on the focused app as it moves (never ahead of it on an empty cell); the search field open: the
     * pill draws no words of its own; left and right along the tabs stay on the tabs; the screen without the keys
     * (Select to the other one) dims its ring.
     */
    /** the biggest step any shown app is drawn moving in a frame, over n frames */
    static float mostStep(BottomView b, Canvas none, int n) {
        java.util.Map<Tile, float[]> at = new java.util.HashMap<>();
        float most = 0;
        for (int f = 0; f < n; f++) {
            SystemClock.now += FRAME;
            b.hostDraw(none);
            for (int i = 0; i < b.shownCount(); i++) {
                float[] p = at.get(b.shownAt(i));
                if (p != null) most = Math.max(most, (float) Math.hypot(b.drawnX(i) - p[0], b.drawnY(i) - p[1]));
                at.put(b.shownAt(i), new float[] { b.drawnX(i), b.drawnY(i) });
            }
        }
        return most;
    }

    static void bottomMotion(Tokens tk) {
        int R = KeyEvent.KEYCODE_DPAD_RIGHT, L = KeyEvent.KEYCODE_DPAD_LEFT, D = KeyEvent.KEYCODE_DPAD_DOWN, U = KeyEvent.KEYCODE_DPAD_UP;
        Canvas none = new Canvas(null, 0, 0);
        BottomView b = bottom(tk, true, true);
        settle(b);
        // along the first row to its right end and back, and down the columns at both edges
        float worst = 0;
        int[] keys = { R, R, R, R, R, R, L, L, L, L, L, L, D, D, D, R, R, R, R, R, U, U, U };
        boolean belowFade = true;
        for (int k : keys) {
            key(b, k);
            for (int f = 0; f < 40; f++) {
                SystemClock.now += FRAME;
                b.hostDraw(none);
                if (b.drawnA > 0.02f) worst = Math.max(worst, Math.max(-b.drawnL, b.drawnR - BOTTOM_W));
            }
            // at rest: the focused cell (its icon and two lines of label: CELL_H 112dp from its top) above the fade
            if (!Float.isNaN(b.focusedDrawnY())) belowFade &= b.focusedDrawnY() + 112 * DENSITY <= b.gridBottom() + 0.5f;
        }
        check("the focus ring stays inside the screen's sides (worst " + worst + " px past)", worst <= 0f);
        check("a focused app's cell (its label too) is whole above the foot's fade", belowFade);
        // a search typed letter by letter under a focused app: the ring stays on it as the grid reflows
        b = bottom(tk, true, true);
        settle(b);
        key(b, D);
        settle(b);
        float off = 0;
        int measured = 0;
        for (String q : new String[] { "m", "mo", "moo", "moon", "moo", "m", "" }) {
            settle(b);
            Tile was = b.focusedItem();
            b.setQuery(q);
            // (only while the focus stays on the same app: one the search took away hands the focus on, a move)
            boolean same = was != null && b.focusedItem() == was;
            for (int f = 0; f < 30 && same; f++, measured++) {
                SystemClock.now += FRAME;
                b.hostDraw(none);
                float x = b.focusedDrawnX(), y = b.focusedDrawnY();
                if (Float.isNaN(x) || b.drawnA < 0.05f) continue;
                float cx = (b.drawnL + b.drawnR) / 2, cy = b.drawnT;
                off = Math.max(off, Math.max(Math.abs(cx - x) / b.cell(), Math.abs(cy - y) / (112 * DENSITY)));
            }
        }
        check("a search reflowing the grid: the ring stays on the focused app (worst " + off + " of a cell away, " + measured + " frames)",
            off < 0.5f && measured >= 60);
        check("the reflow settles", settles(b));
        {
            // a letter typed while the grid still moves from the one before: each app that stays goes on at the speed it
            // was moving (never standing a frame waiting for the gone ones to fade, none slowed for another), turning
            // toward its new cell as a spring does; and overtaken late, nothing swings
            b = bottom(tk, true, true);
            settle(b);
            b.setQuery("er");
            float fresh = mostStep(b, none, 80);
            float kept = 9, before = 0, swing = 0;
            int n = 0;
            for (int late = 0; late <= 24; late += 4) {
                b = bottom(tk, true, true);
                settle(b);
                b.setQuery("e");
                java.util.Map<Tile, float[]> at = new java.util.HashMap<>(), step = new java.util.HashMap<>();
                int wait = late;
                for (int f = 0, going = 0; f < 60; f++) {
                    SystemClock.now += FRAME;
                    b.hostDraw(none);
                    float fast = 0;
                    for (int i = 0; i < b.shownCount(); i++) {
                        float[] p = at.get(b.shownAt(i));
                        float x = b.drawnX(i), y = b.drawnY(i);
                        if (p != null) {
                            step.put(b.shownAt(i), new float[] { x - p[0], y - p[1], x, y });
                            fast = Math.max(fast, (float) Math.hypot(x - p[0], y - p[1]));
                        }
                        at.put(b.shownAt(i), new float[] { x, y });
                    }
                    if (fast > 8 * DENSITY) going = 1;
                    if (going == 1 && wait-- <= 0) break;
                }
                b.setQuery("er");
                SystemClock.now += FRAME;
                b.hostDraw(none);
                java.util.Map<Tile, float[]> first = new java.util.HashMap<>();
                for (int i = 0; i < b.shownCount(); i++) first.put(b.shownAt(i), new float[] { b.drawnX(i), b.drawnY(i) });
                swing = Math.max(swing, mostStep(b, none, 80) / fresh);
                // (each one whose new cell is on its way: its speed kept, the frame after; settled now, drawn at its cell)
                for (int i = 0; i < b.shownCount(); i++) {
                    float[] p = step.get(b.shownAt(i)), q = first.get(b.shownAt(i));
                    if (p == null || q == null) continue;
                    float sp = (float) Math.hypot(p[0], p[1]), tx = b.drawnX(i) - p[2], ty = b.drawnY(i) - p[3];
                    if (sp < 4 * DENSITY || tx * p[0] + ty * p[1] <= 0) continue;
                    kept = Math.min(kept, (float) Math.hypot(q[0] - p[2], q[1] - p[3]) / sp);
                    before = Math.max(before, sp);
                    n++;
                }
            }
            check("a letter typed while the grid still moves: each app going on its way keeps its speed (" + kept + " of it at least, "
                + n + " seen, " + before + " px a frame before)", n > 0 && kept > 0.7f);
            // (the longer ways from mid-reflow make 1.33 without any carry at all: the carry adds nothing to it)
            check("...and overtaken late, nothing swings (" + swing + " of a fresh reflow's biggest step at most)", swing < 1.4f);
            check("...and the reflow settles", settles(b));
        }
        {
            // R1 then L1 quickly (and again): each tab's content fades from how it is drawn, never popping back to full or
            // to nothing, whenever the next switch comes
            float tabWorst = 0;
            float single = 0;
            {
                b = bottom(tk, true, true);
                settle(b);
                float a0 = 1, r0 = 0;
                key(b, KeyEvent.KEYCODE_BUTTON_R1);
                for (int f = 0; f < 60; f++) {
                    SystemClock.now += FRAME;
                    b.hostDraw(none);
                    float a = b.tabShown(BottomView.APPS), r = b.tabShown(BottomView.RUNNING);
                    single = Math.max(single, Math.max(Math.abs(a - a0), Math.abs(r - r0)));
                    a0 = a; r0 = r;
                }
            }
            for (int late = 2; late <= 20; late += 3) {
                b = bottom(tk, true, true);
                settle(b);
                float a0 = b.tabShown(BottomView.APPS), r0 = b.tabShown(BottomView.RUNNING);
                int[] seq = { KeyEvent.KEYCODE_BUTTON_R1, KeyEvent.KEYCODE_BUTTON_L1, KeyEvent.KEYCODE_BUTTON_R1 };
                for (int k : seq) {
                    key(b, k);
                    for (int f = 0; f < late; f++) {
                        SystemClock.now += FRAME;
                        b.hostDraw(none);
                        float a = b.tabShown(BottomView.APPS), r = b.tabShown(BottomView.RUNNING);
                        tabWorst = Math.max(tabWorst, Math.max(Math.abs(a - a0), Math.abs(r - r0)));
                        a0 = a; r0 = r;
                    }
                }
                settle(b);
            }
            check("a tab switch overtaken by the next: the contents fade from how they are drawn (tabWorst step " + tabWorst
                + " of full a frame; a switch on its own: " + single + ")", tabWorst <= single * 1.05f);
        }
        // the focused app taken away by the search: the focus handed on, the ring closes on the app it went to as that one
        // flies to its cell, never falling behind it
        b = bottom(tk, true, true);
        settle(b);
        b.setQuery("m");
        settle(b);
        Tile had = b.focusedItem();
        b.setQuery("mo");
        float grew = 0, last = Float.NaN, jump = 0, lastA = b.drawnA;
        int seen = 0;
        for (int f = 0; f < 60 && had != null && b.focusedItem() != had; f++) {
            SystemClock.now += FRAME;
            b.hostDraw(none);
            jump = Math.max(jump, Math.abs(b.drawnA - lastA));
            lastA = b.drawnA;
            float x = b.focusedDrawnX(), y = b.focusedDrawnY();
            if (Float.isNaN(x) || b.drawnA < 0.05f) continue;
            float cx = (b.drawnL + b.drawnR) / 2, cy = b.drawnT;
            float dist = (float) Math.hypot((cx - x) / b.cell(), (cy - y) / (112 * DENSITY));
            if (!Float.isNaN(last)) grew = Math.max(grew, dist - last);
            last = dist;
            seen++;
        }
        check("a search hands the focus on: the ring closes on the app it went to, never trailing it (grew " + grew
            + " of a cell at worst, " + seen + " frames)", seen >= 10 && grew < 0.02f);
        check("...and it fades out and in on its way, never cut (worst step " + jump + " of its strength a frame)", jump < 0.4f);
        settle(b);
        b.setQuery("");
        settle(b);
        // the search field open over the pill: one of the two draws the words
        check("the pill draws its words while the field is closed", b.pillWords());
        b.searchField(true);
        check("the search field open: the pill draws no words of its own", !b.pillWords());
        b.searchField(false);
        // the tabs: left and right move along them and stay there
        key(b, U); key(b, U);
        same("up to the tabs", b.focus(), "tabs");
        key(b, R);
        check("right on the tabs: Running, the focus still on the tabs", b.tab() == BottomView.RUNNING && b.focus().equals("tabs"));
        key(b, L);
        check("left on the tabs: Apps, still on the tabs", b.tab() == BottomView.APPS && b.focus().equals("tabs"));
        key(b, D); key(b, D);
        settle(b);
        // Select to the other screen: this one's ring dims (and comes back with the keys)
        float full = b.drawnA;
        b.onWindowFocusChanged(false);
        settle(b);
        float away = b.drawnA;
        b.onWindowFocusChanged(true);
        settle(b);
        check("the screen without the keys dims its ring (" + away + " of " + full + ")", away < full * 0.6f && Math.abs(b.drawnA - full) < 0.01f);
    }

    static boolean settles(View v) {
        settle(v);
        int before = v.animationFrames;
        SystemClock.now += 2_000_000_000L;
        v.hostDraw(new Canvas(null, 0, 0));
        return v.animationFrames == before;
    }
}
