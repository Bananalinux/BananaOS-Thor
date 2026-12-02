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

    private record LineKey(Font font, String text) {}

    private static final Map<LineKey, TextLine> lines = new LinkedHashMap<>(1024, 0.75f, true) {
        // (dropped, not closed: a cached Run may still hold the line; Skia's cleaner frees it once nothing does)
        @Override protected boolean removeEldestEntry(Map.Entry<LineKey, TextLine> e) { return size() > 4096; }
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

    /** placed glyphs: their ids, x of each glyph's start (and y), the advance of the whole, the font they're drawn with */
    public record Run(short[] glyphs, float[] xs, float[] ys, float width, Font drawFont, TextLine line, float[] lineStarts, boolean hinted) {}

    private record RunKey(Font font, String text) {}
    private static final Map<RunKey, Run> runs = new LinkedHashMap<>(1024, 0.75f, true) {
        @Override protected boolean removeEldestEntry(Map.Entry<RunKey, Run> e) { return size() > 4096; }
    };
    private static final Map<Font, Font[]> hintedFonts = new java.util.IdentityHashMap<>();

    /** [0] the advances' font (whole pixels down, unhinted outline advances), [1] the drawing font (whole pixels, nearest) */
    private static Font[] hinted(Font f) {
        Font[] h = hintedFonts.get(f);
        if (h == null) {
            float size = f.getSize();
            Font adv = new Font(f.getTypeface(), (float) Math.floor(size));
            adv.setHinting(FontHinting.NONE); adv.setSubpixel(true); adv.setLinearMetrics(true);
            adv.setScaleX(f.getScaleX()); adv.setSkewX(f.getSkewX());
            float drawSize = switch (DRAW_SIZE) { case "floor" -> (float) Math.floor(size); case "exact" -> size; default -> (float) Math.floor(size + 0.5f); };
            Font draw = new Font(f.getTypeface(), drawSize);
            draw.setEdging(f.getEdging()); draw.setSubpixel(f.isSubpixel()); draw.setLinearMetrics(f.isLinearMetrics());
            draw.setHinting(f.getHinting()); draw.setEmboldened(f.isEmboldened()); draw.setSkewX(f.getSkewX()); draw.setScaleX(f.getScaleX());
            h = new Font[]{adv, draw};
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
        TextLine l = line(f, text);
        short[] g = l.getGlyphs();
        float[] pos = l.getPositions();
        float[] starts = new float[g.length], ys = new float[g.length];
        boolean rising = true;
        for (int i = 0; i < g.length; i++) { starts[i] = pos[i * 2]; ys[i] = pos[i * 2 + 1]; if (i > 0 && starts[i] < starts[i - 1]) rising = false; }
        boolean wantHinted = p.getHinting() != Paint.HINTING_OFF && !p.isLinearText() && f.getSize() >= 1f;
        boolean covered = true;
        for (short x : f.getStringGlyphs(text)) if (x == 0) { covered = false; break; }
        if (wantHinted && covered && rising) {
            Font[] h = hinted(f);
            float[] adv = h[0].getWidths(g);
            float[] xs = new float[g.length];
            float pen = 0f;
            for (int i = 0; i < g.length; i++) { xs[i] = pen; pen += (float) Math.floor(adv[i] + 0.5f); }
            r = new Run(g, xs, ys, pen, h[1], l, starts, true);
        } else {
            r = new Run(g, starts, ys, l.getWidth(), f, l, starts, false);
        }
        runs.put(k, r);
        return r;
    }

    /** x of the char offset [off] in the run (the shaper's coordinate moved onto the run's own glyph starts) */
    static float coord(Run r, int off, int length) {
        if (off <= 0) return 0f;
        if (off >= length) return r.width();
        float c = r.line().getCoordAtOffset(off);
        if (!r.hinted()) return c;
        float[] st = r.lineStarts();
        float lineW = r.line().getWidth();
        for (int i = 0; i < st.length; i++) {
            float end = i + 1 < st.length ? st[i + 1] : lineW;
            if (c < end || i == st.length - 1) {
                float gEnd = i + 1 < st.length ? r.xs()[i + 1] : r.width();
                if (end <= st[i]) return r.xs()[i];
                float t = Math.max(0f, Math.min(1f, (c - st[i]) / (end - st[i])));
                return r.xs()[i] + t * (gEnd - r.xs()[i]);
            }
        }
        return r.width();
    }

    private static org.jetbrains.skia.TextBlob blob(Run r) {
        if (r.glyphs().length == 0) return null;
        org.jetbrains.skia.Point[] pts = new org.jetbrains.skia.Point[r.glyphs().length];
        for (int i = 0; i < pts.length; i++) pts[i] = new org.jetbrains.skia.Point(r.xs()[i], r.ys()[i]);
        return org.jetbrains.skia.TextBlob.Companion.makeFromPos(r.glyphs(), pts, r.drawFont());
    }

    /** one shaped run (cached) */
    public static synchronized TextLine line(Font f, String text) {
        LineKey k = new LineKey(f, text);
        TextLine l = lines.get(k);
        if (l == null) { l = TextLine.Companion.make(text, f); lines.put(k, l); }
        return l;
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
        org.jetbrains.skia.TextBlob b = blob(run(p, s));
        org.jetbrains.skia.Rect r = b == null ? null : b.getTightBounds();
        if (b != null) b.close();
        if (r == null) { out.set(0, 0, 0, 0); return; }
        out.set((int) Math.floor(r.getLeft()), (int) Math.floor(r.getTop()), (int) Math.ceil(r.getRight()), (int) Math.ceil(r.getBottom()));
    }

    public static void path(Paint p, String s, float x, float y, Path out) {
        out.reset();
        Run r = run(p, s);
        short[] glyphs = r.glyphs();
        org.jetbrains.skia.Path[] paths = r.drawFont().getPaths(glyphs);
        for (int i = 0; i < glyphs.length; i++) {
            if (paths[i] == null) continue;
            out.toSkia().addPath(paths[i], x + r.xs()[i], y + r.ys()[i], false);
        }
    }

    public static boolean hasGlyph(Paint p, String s) {
        short[] g = font(p).getStringGlyphs(s);
        for (short x : g) if (x == 0) return false;
        return g.length > 0;
    }

    private static void drawRun(org.jetbrains.skia.Canvas c, Run r, float x, float y, org.jetbrains.skia.Paint sp) {
        if (!r.hinted()) { c.drawTextLine(r.line(), x, y, sp); return; }
        org.jetbrains.skia.TextBlob b = blob(r);
        if (b == null) return;
        c.drawTextBlob(b, x, y, sp);
        b.close();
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
