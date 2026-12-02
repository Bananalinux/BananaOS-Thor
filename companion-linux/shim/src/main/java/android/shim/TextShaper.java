package android.shim;

import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Rect;
import android.graphics.Typeface;
import org.jetbrains.skia.Font;
import org.jetbrains.skia.FontHinting;
import org.jetbrains.skia.FontMetrics;
import org.jetbrains.skia.TextLine;

import java.lang.reflect.Method;
import java.util.LinkedHashMap;
import java.util.Map;

/**
 * Minikin's part of Android text, on Skia's HarfBuzz shaper (Skiko's TextLine): a paint's font, metrics, shaped advances and
 * letter spacing as Minikin applies it (letterSpacing * textSize added to every cluster, half before and half after it).
 *
 * HINTED TEXT (a paint's default: hinting on, not linear) is placed as Android's FreeType gives it, measured against Android 14
 * under Robolectric (8,740 glyph advances, 4 typefaces, 22 sizes; 99.3 % equal, the rest a TrueType-hinting pixel): each glyph
 * advances by its outline advance at the size rounded DOWN to a whole pixel, rounded to a whole pixel (no kerning: a string is
 * the sum), and the glyphs are drawn at the size rounded to the NEAREST whole pixel (20.56 and 20.9 draw alike; 33.3 as 33).
 * Ascent, descent and the line height stay those of the exact size, as on Android. A string the paint's font can't cover (a
 * fallback font's glyphs) keeps the shaper's own placement.
 */
public final class TextShaper {
    private TextShaper() {}

    /**
     * the hinting the glyphs are DRAWN with (their places follow Android's hinted advances whatever this is). Unhinted outlines
     * come closest to Android's FreeType renders (the add-on screens against Android's: 1.38 % of pixels differing unhinted,
     * 1.55 slight, 1.75 normal); -Ddsf.text.hinting=none|slight|normal|full to compare.
     */
    public static final FontHinting HINTING = switch (System.getProperty("dsf.text.hinting", "none")) {
        case "slight" -> FontHinting.SLIGHT;
        case "normal" -> FontHinting.NORMAL;
        case "full" -> FontHinting.FULL;
        default -> FontHinting.NONE;
    };

    /** the size hinted glyphs are drawn at: round (default), floor or exact (-Ddsf.text.draw, to compare with Android) */
    static final String DRAW_SIZE = System.getProperty("dsf.text.draw", "round");

    private static final Method APPLY;
    static {
        try {
            APPLY = Paint.class.getDeclaredMethod("applyFontFlags", Font.class);
            APPLY.setAccessible(true);
        } catch (NoSuchMethodException e) { throw new ExceptionInInitializerError(e); }
    }

    private record FontKey(org.jetbrains.skia.Typeface face, float size, int flags, int hinting, float skew, float scaleX, boolean fakeBold, boolean fakeItalic) {}

    private static final Map<FontKey, Font> fonts = new LinkedHashMap<>(64, 0.75f, true) {
        @Override protected boolean removeEldestEntry(Map.Entry<FontKey, Font> e) { return size() > 256; }
    };

    public static synchronized Font font(Paint p) {
        Typeface t = p.getTypeface() == null ? Typeface.DEFAULT : p.getTypeface();
        FontKey k = new FontKey(t.skia(), p.getTextSize(), p.getFlags(), p.getHinting(), p.getTextSkewX(), p.getTextScaleX(), t.isBold() && t.skia().getFontStyle().getWeight() < 600, t.isItalic());
        Font f = fonts.get(k);
        if (f == null) {
            f = new Font(t.skia(), p.getTextSize());
            try { APPLY.invoke(p, f); } catch (ReflectiveOperationException e) { throw new RuntimeException(e); }
            fonts.put(k, f);
        }
        return f;
    }

    public static FontMetrics metrics(Paint p) { return font(p).getMetrics(); }

    /**
     * placed glyphs: their ids, x of each glyph's start (and y), the advance of the whole, the font they're drawn with, and the
     * shaped line they came from (its glyph starts are where the shaper put them; [hinted] runs moved them onto Android's)
     */
    public static final class Run {
        final short[] glyphs; final float[] xs, ys; final float width; final Font drawFont; final TextLine line; final float[] lineStarts;
        final boolean hinted;
        private org.jetbrains.skia.TextBlob blob;   // built at the first draw or bounds, kept with the run (Skia's cleaner frees it)

        Run(short[] glyphs, float[] xs, float[] ys, float width, Font drawFont, TextLine line, float[] lineStarts, boolean hinted) {
            this.glyphs = glyphs; this.xs = xs; this.ys = ys; this.width = width; this.drawFont = drawFont; this.line = line;
            this.lineStarts = lineStarts; this.hinted = hinted;
        }
        public float width() { return width; }

        /** the glyphs at their places, as one blob (null for no glyphs) */
        synchronized org.jetbrains.skia.TextBlob blob() {
            if (blob == null && glyphs.length > 0) {
                org.jetbrains.skia.Point[] pts = new org.jetbrains.skia.Point[glyphs.length];
                for (int i = 0; i < pts.length; i++) pts[i] = new org.jetbrains.skia.Point(xs[i], ys[i]);
                blob = org.jetbrains.skia.TextBlob.Companion.makeFromPos(glyphs, pts, drawFont);
            }
            return blob;
        }
    }

    private static <K, V> Map<K, V> lru(int max) {
        return new LinkedHashMap<>(Math.min(max, 1024), 0.75f, true) {
            @Override protected boolean removeEldestEntry(Map.Entry<K, V> e) { return size() > max; }
        };
    }

    private record RunKey(Font font, String text) {}
    private static final Map<RunKey, Run> runs = lru(4096);

    /** a hinted paint's two fonts: [adv] for the advances (whole pixels down, unhinted outline advances), [draw] to draw with */
    private record Hinted(Font adv, Font draw) {}
    private static final Map<Font, Hinted> hintedFonts = lru(256);   // as many as [fonts]: keyed by its fonts

    private static float drawSize(float size) {
        return switch (DRAW_SIZE) { case "floor" -> (float) Math.floor(size); case "exact" -> size; default -> (float) Math.floor(size + 0.5f); };
    }

    private static Hinted hinted(Paint p, Font f) {
        Hinted h = hintedFonts.get(f);
        if (h == null) {
            Font adv = new Font(f.getTypeface(), (float) Math.floor(f.getSize()));
            adv.setHinting(FontHinting.NONE); adv.setSubpixel(true); adv.setLinearMetrics(true);
            adv.setScaleX(f.getScaleX()); adv.setSkewX(f.getSkewX());
            Font draw = new Font(f.getTypeface(), drawSize(f.getSize()));
            try { APPLY.invoke(p, draw); } catch (ReflectiveOperationException e) { throw new RuntimeException(e); }   // as font(p)
            h = new Hinted(adv, draw);
            hintedFonts.put(f, h);
        }
        return h;
    }

    /** the paint's text placed (cached) */
    public static synchronized Run run(Paint p, String text) {
        Font f = font(p);
        RunKey k = new RunKey(f, text);
        Run r = runs.get(k);
        if (r != null) return r;
        // (the shaped line is held by its run only: it goes when the run does)
        TextLine l = TextLine.Companion.make(text, f);
        short[] g = l.getGlyphs();
        float[] pos = l.getPositions();
        float[] starts = new float[g.length], ys = new float[g.length];
        boolean rising = true;
        for (int i = 0; i < g.length; i++) { starts[i] = pos[i * 2]; ys[i] = pos[i * 2 + 1]; if (i > 0 && starts[i] < starts[i - 1]) rising = false; }
        boolean wantHinted = p.getHinting() != Paint.HINTING_OFF && !p.isLinearText() && f.getSize() >= 1f;
        if (wantHinted && rising && (text.isEmpty() || hasGlyph(p, text))) {
            Font adv = hinted(p, f).adv();
            float[] w = adv.getWidths(g);
            float[] xs = new float[g.length];
            float pen = 0f;
            for (int i = 0; i < g.length; i++) { xs[i] = pen; pen += (float) Math.floor(w[i] + 0.5f); }
            r = new Run(g, xs, ys, pen, hinted(p, f).draw(), l, starts, true);
        } else {
            r = new Run(g, starts, ys, l.getWidth(), f, l, starts, false);
        }
        runs.put(k, r);
        return r;
    }

    /** x of the char offset [off] in the run (the shaper's coordinate moved onto the run's own glyph starts) */
    static float coord(Run r, int off, int length) {
        if (off <= 0) return 0f;
        if (off >= length) return r.width;
        float c = r.line.getCoordAtOffset(off);
        if (!r.hinted) return c;
        float[] st = r.lineStarts;
        int n = st.length;
        if (n == 0) return r.width;
        // the glyph the coordinate falls in: the first whose next start is past it (starts rise in a hinted run), else the last
        int lo = 0, hi = n - 1;
        while (lo < hi) { int mid = (lo + hi) >>> 1; if (c < st[mid + 1]) hi = mid; else lo = mid + 1; }
        int i = lo;
        float end = i + 1 < n ? st[i + 1] : r.line.getWidth();
        if (end <= st[i]) return r.xs[i];
        float gEnd = i + 1 < n ? r.xs[i + 1] : r.width;
        float t = Math.max(0f, Math.min(1f, (c - st[i]) / (end - st[i])));
        return r.xs[i] + t * (gEnd - r.xs[i]);
    }

    /** grapheme-ish clusters: a code point and the combining marks after it */
    static int clusters(String s) {
        int n = 0;
        for (int i = 0; i < s.length(); ) {
            int cp = s.codePointAt(i);
            i += Character.charCount(cp);
            int type = Character.getType(cp);
            if (type != Character.NON_SPACING_MARK && type != Character.ENCLOSING_MARK && type != Character.COMBINING_SPACING_MARK) n++;
        }
        return n;
    }

    public static float advance(Paint p, String text, int start, int end) {
        if (start >= end) return 0f;
        String s = text.substring(start, end);
        float w = run(p, s).width();
        if (p.getLetterSpacing() != 0f) w += clusters(s) * p.getLetterSpacing() * p.getTextSize();
        return w;
    }

    /** per-char advances (a char inside a cluster or a surrogate's second half gets 0), as Paint.getTextWidths */
    public static int widths(Paint p, String text, int start, int end, float[] out) {
        String s = text.substring(start, end);
        Run r = run(p, s);
        float ls = p.getLetterSpacing() * p.getTextSize();
        float prev = 0f;
        for (int i = 0; i < s.length(); i++) {
            float x = coord(r, i + 1, s.length());
            boolean low = Character.isLowSurrogate(s.charAt(i));
            out[i] = low ? 0f : Math.max(0f, x - prev) + (ls != 0f ? ls : 0f);
            if (!low) prev = x;
        }
        return s.length();
    }

    public static void bounds(Paint p, String s, Rect out) {
        if (s.isEmpty()) { out.set(0, 0, 0, 0); return; }
        org.jetbrains.skia.TextBlob b = run(p, s).blob();
        org.jetbrains.skia.Rect r = b == null ? null : b.getTightBounds();
        if (r == null) { out.set(0, 0, 0, 0); return; }
        out.set((int) Math.floor(r.getLeft()), (int) Math.floor(r.getTop()), (int) Math.ceil(r.getRight()), (int) Math.ceil(r.getBottom()));
    }

    public static void path(Paint p, String s, float x, float y, Path out) {
        out.reset();
        Run r = run(p, s);
        org.jetbrains.skia.Path[] paths = r.drawFont.getPaths(r.glyphs);
        for (int i = 0; i < r.glyphs.length; i++) {
            if (paths[i] == null) continue;
            out.toSkia().addPath(paths[i], x + r.xs[i], y + r.ys[i], false);
        }
    }

    public static boolean hasGlyph(Paint p, String s) {
        short[] g = font(p).getStringGlyphs(s);
        for (short x : g) if (x == 0) return false;
        return g.length > 0;
    }

    private static void drawRun(org.jetbrains.skia.Canvas c, Run r, float x, float y, org.jetbrains.skia.Paint sp) {
        if (!r.hinted) { c.drawTextLine(r.line, x, y, sp); return; }
        org.jetbrains.skia.TextBlob b = r.blob();
        if (b != null) c.drawTextBlob(b, x, y, sp);
    }

    /** draws text with its baseline at y, starting at x (alignment already applied by the caller) */
    public static void draw(org.jetbrains.skia.Canvas c, String s, float x, float y, Paint p, org.jetbrains.skia.Paint sp) {
        if (s.isEmpty()) return;
        Font f = font(p);
        float ls = p.getLetterSpacing() * p.getTextSize();
        if (ls == 0f) {
            drawRun(c, run(p, s), x, y, sp);
        } else {
            // Minikin: each cluster gets half the spacing before it and half after
            float pen = x;
            int i = 0;
            while (i < s.length()) {
                int j = i + Character.charCount(s.codePointAt(i));
                while (j < s.length()) {
                    int type = Character.getType(s.codePointAt(j));
                    if (type != Character.NON_SPACING_MARK && type != Character.ENCLOSING_MARK && type != Character.COMBINING_SPACING_MARK) break;
                    j += Character.charCount(s.codePointAt(j));
                }
                Run r = run(p, s.substring(i, j));
                drawRun(c, r, pen + ls / 2f, y, sp);
                pen += r.width() + ls;
                i = j;
            }
        }
        if (p.isUnderlineText() || p.isStrikeThruText()) {
            FontMetrics m = f.getMetrics();
            float w = advance(p, s, 0, s.length());
            org.jetbrains.skia.Paint fill = sp.makeClone();
            fill.setMode(org.jetbrains.skia.PaintMode.FILL);
            if (p.isUnderlineText()) {
                float th = m.getUnderlineThickness() != null ? m.getUnderlineThickness() : p.getTextSize() / 18f;
                float pos = m.getUnderlinePosition() != null ? m.getUnderlinePosition() : p.getTextSize() / 9f;
                c.drawRect(org.jetbrains.skia.Rect.Companion.makeLTRB(x, y + pos, x + w, y + pos + th), fill);
            }
            if (p.isStrikeThruText()) {
                float th = m.getStrikeoutThickness() != null ? m.getStrikeoutThickness() : p.getTextSize() / 18f;
                float pos = m.getStrikeoutPosition() != null ? m.getStrikeoutPosition() : -p.getTextSize() * 0.3f;
                c.drawRect(org.jetbrains.skia.Rect.Companion.makeLTRB(x, y + pos, x + w, y + pos + th), fill);
            }
            fill.close();
        }
    }
}
