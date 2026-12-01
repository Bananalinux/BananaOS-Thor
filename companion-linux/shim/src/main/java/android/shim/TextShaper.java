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
 * Minikin's part of Android text, on Skia's HarfBuzz shaper (Skiko's TextLine): a paint's font, metrics, shaped advances (with
 * kerning) and letter spacing as Minikin applies it (letterSpacing * textSize added to every cluster, half before and half
 * after it).
 */
public final class TextShaper {
    private TextShaper() {}

    /** the hinting Android's Paint uses (HINTING_ON); -Ddsf.text.hinting=none|slight|normal|full to try others */
    public static final FontHinting HINTING = switch (System.getProperty("dsf.text.hinting", "normal")) {
        case "none" -> FontHinting.NONE;
        case "slight" -> FontHinting.SLIGHT;
        case "full" -> FontHinting.FULL;
        default -> FontHinting.NORMAL;
    };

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
        @Override protected boolean removeEldestEntry(Map.Entry<LineKey, TextLine> e) {
            if (size() > 4096) { e.getValue().close(); return true; }
            return false;
        }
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
        Font f = font(p);
        float w = line(f, s).getWidth();
        if (p.getLetterSpacing() != 0f) w += clusters(s) * p.getLetterSpacing() * p.getTextSize();
        return w;
    }

    /** per-char advances (a char inside a cluster or a surrogate's second half gets 0), as Paint.getTextWidths */
    public static int widths(Paint p, String text, int start, int end, float[] out) {
        String s = text.substring(start, end);
        Font f = font(p);
        TextLine l = line(f, s);
        float ls = p.getLetterSpacing() * p.getTextSize();
        float prev = 0f;
        for (int i = 0; i < s.length(); i++) {
            float x = i + 1 < s.length() ? l.getCoordAtOffset(i + 1) : l.getWidth();
            boolean low = Character.isLowSurrogate(s.charAt(i));
            out[i] = low ? 0f : Math.max(0f, x - prev) + (ls != 0f ? ls : 0f);
            if (!low) prev = x;
        }
        return s.length();
    }

    public static void bounds(Paint p, String s, Rect out) {
        if (s.isEmpty()) { out.set(0, 0, 0, 0); return; }
        Font f = font(p);
        TextLine l = line(f, s);
        org.jetbrains.skia.Rect r = l.getTextBlob() == null ? null : l.getTextBlob().getTightBounds();
        if (r == null) { out.set(0, 0, 0, 0); return; }
        out.set((int) Math.floor(r.getLeft()), (int) Math.floor(r.getTop()), (int) Math.ceil(r.getRight()), (int) Math.ceil(r.getBottom()));
    }

    public static void path(Paint p, String s, float x, float y, Path out) {
        out.reset();
        Font f = font(p);
        TextLine l = line(f, s);
        short[] glyphs = l.getGlyphs();
        float[] pos = l.getPositions();
        org.jetbrains.skia.Path[] paths = f.getPaths(glyphs);
        for (int i = 0; i < glyphs.length; i++) {
            if (paths[i] == null) continue;
            out.toSkia().addPath(paths[i], x + pos[i * 2], y + pos[i * 2 + 1], false);
        }
    }

    public static boolean hasGlyph(Paint p, String s) {
        short[] g = font(p).getStringGlyphs(s);
        for (short x : g) if (x == 0) return false;
        return g.length > 0;
    }

    /** draws text with its baseline at y, starting at x (alignment already applied by the caller) */
    public static void draw(org.jetbrains.skia.Canvas c, String s, float x, float y, Paint p, org.jetbrains.skia.Paint sp) {
        if (s.isEmpty()) return;
        Font f = font(p);
        float ls = p.getLetterSpacing() * p.getTextSize();
        if (ls == 0f) {
            c.drawTextLine(line(f, s), x, y, sp);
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
                TextLine l = line(f, s.substring(i, j));
                c.drawTextLine(l, pen + ls / 2f, y, sp);
                pen += l.getWidth() + ls;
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
