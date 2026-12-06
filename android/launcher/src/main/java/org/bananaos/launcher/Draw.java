package org.bananaos.launcher;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Typeface;

/**
 * The drawing both screens share: cards, pills, the focus state, text cut to a width, the status glyphs. Every object
 * it draws with is made once here; nothing is allocated while drawing a frame.
 */
final class Draw {
    final Tokens t;
    final float dp, sp;
    final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), line = new Paint(Paint.ANTI_ALIAS_FLAG),
            text = new Paint(Paint.ANTI_ALIAS_FLAG), image = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    final Typeface regular, medium;
    private final Path path = new Path();
    private final RectF r = new RectF();
    private final Rect src = new Rect();

    Draw(Tokens t, float density, float fontScale) {
        this.t = t;
        dp = density;
        sp = density * fontScale;
        line.setStyle(Paint.Style.STROKE);
        regular = Typeface.DEFAULT;
        Typeface m;
        try { m = Typeface.create("sans-serif-medium", Typeface.NORMAL); } catch (RuntimeException e) { m = null; }
        medium = m != null ? m : Typeface.DEFAULT_BOLD;
    }

    /** a rounded rectangle; radius < 0: a pill */
    void round(Canvas c, float l, float tp, float rt, float b, float radius, int color) {
        r.set(l, tp, rt, b);
        float rad = radius < 0 ? (b - tp) / 2f : radius;
        fill.setColor(color);
        c.drawRoundRect(r, rad, rad, fill);
    }

    /** the Material 3 focus ring: an outline in primary, a gap outside the item */
    void focusRing(Canvas c, float l, float tp, float rt, float b, float radius, float alpha) {
        if (alpha <= 0.01f) return;
        float g = Tokens.FOCUS_GAP * dp, w = Tokens.FOCUS_OUTLINE * dp;
        r.set(l - g - w / 2, tp - g - w / 2, rt + g + w / 2, b + g + w / 2);
        float rad = radius < 0 ? (r.bottom - r.top) / 2f : radius + g + w / 2;
        line.setStrokeWidth(w);
        line.setColor(withAlpha(t.primary, alpha));
        c.drawRoundRect(r, rad, rad, line);
    }

    /** a card: the image center-cropped into a rounded rectangle, or a tonal plate with the title */
    void card(Canvas c, Tile tile, float l, float tp, float rt, float b, float radius, boolean titleOnPlate) {
        r.set(l, tp, rt, b);
        if (tile.image != null) {
            Bitmap bm = tile.image;
            float bw = bm.getWidth(), bh = bm.getHeight(), w = rt - l, h = b - tp;
            float s = Math.max(w / bw, h / bh);
            int cw = (int) (w / s), ch = (int) (h / s);
            int x = (int) ((bw - cw) / 2), y = (int) ((bh - ch) / 2);
            src.set(x, y, x + cw, y + ch);
            path.reset();
            path.addRoundRect(r, radius, radius, Path.Direction.CW);
            int save = c.save();
            c.clipPath(path);
            c.drawBitmap(bm, src, r, image);
            c.restoreToCount(save);
            return;
        }
        int bg = tile.tone == 0 ? t.primaryContainer : tile.tone == 1 ? t.secondaryContainer : t.tertiaryContainer;
        int fg = tile.tone == 0 ? t.onPrimaryContainer : tile.tone == 1 ? t.onSecondaryContainer : t.onTertiaryContainer;
        round(c, l, tp, rt, b, radius, bg);
        if (titleOnPlate && tile.title != null) {
            text.setTypeface(medium);
            text.setTextSize(Tokens.TITLE_MEDIUM * sp);
            text.setColor(fg);
            float pad = 12 * dp;
            textIn(c, tile, l + pad, b - pad, rt - l - 2 * pad);
        }
    }

    /** a strip of color across the foot of a rounded card (a title's scrim), inside the card's corners */
    void foot(Canvas c, float l, float tp, float rt, float b, float radius, float h, int color) {
        r.set(l, tp, rt, b);
        path.reset();
        path.addRoundRect(r, radius, radius, Path.Direction.CW);
        int save = c.save();
        c.clipPath(path);
        fill.setColor(color);
        c.drawRect(l, b - h, rt, b, fill);
        c.restoreToCount(save);
    }

    /** the tile's title at (x, baseline), cut with an ellipsis to width (the cut is kept in the tile) */
    void textIn(Canvas c, Tile tile, float x, float baseline, float width) {
        if (tile.cutFor != width || tile.cut == null) {
            tile.cut = cut(tile.title, width);
            tile.cutFor = width;
        }
        c.drawText(tile.cut, x, baseline, text);
    }

    String cut(String s, float width) {
        if (s == null) return "";
        if (text.measureText(s) <= width) return s;
        int n = text.breakText(s, true, width - text.measureText("…"), null);
        return s.substring(0, Math.max(0, n)).trim() + "…";
    }

    void label(Canvas c, String s, float x, float baseline, float size, Typeface tf, int color) {
        text.setTypeface(tf);
        text.setTextSize(size * sp);
        text.setColor(color);
        c.drawText(s, x, baseline, text);
    }

    float width(String s, float size, Typeface tf) {
        text.setTypeface(tf);
        text.setTextSize(size * sp);
        return text.measureText(s);
    }

    // ---- glyphs (drawn, not fonts or vector assets: a few lines each) ------------------------------------------------

    /** battery: a rounded body with the level filled, a tip; charging adds a bolt-like notch */
    void battery(Canvas c, float x, float cy, float h, int percent, boolean charging, int color) {
        float w = h * 1.9f;
        line.setStrokeWidth(Math.max(1f, 1.4f * dp));
        line.setColor(color);
        r.set(x, cy - h / 2, x + w, cy + h / 2);
        c.drawRoundRect(r, h * 0.25f, h * 0.25f, line);
        round(c, x + w + dp, cy - h * 0.2f, x + w + 2.6f * dp, cy + h * 0.2f, dp, color);
        float in = 2.2f * dp, lv = Math.max(0, Math.min(100, percent)) / 100f;
        int fc = percent <= 15 && !charging ? t.error : color;
        round(c, x + in, cy - h / 2 + in, x + in + (w - 2 * in) * lv, cy + h / 2 - in, h * 0.12f, fc);
    }

    /** Wi-Fi: a dot and three arcs, its level's solid and the rest faint (level 0..3; -1: off, all faint) */
    void wifi(Canvas c, float cx, float bottom, float size, int level, int color) {
        float sw = size * 0.14f;
        fill.setColor(level >= 0 ? color : withAlpha(color, 0.3f));
        c.drawCircle(cx, bottom - sw * 0.6f, sw * 0.75f, fill);
        line.setStrokeWidth(sw);
        for (int i = 1; i <= 3; i++) {
            float rad = (size - sw) * i / 3f;
            r.set(cx - rad, bottom - sw * 0.6f - rad, cx + rad, bottom - sw * 0.6f + rad);
            line.setColor(i <= level ? color : withAlpha(color, 0.3f));
            c.drawArc(r, 225, 90, false, line);
        }
    }

    /** a magnifier: ring and handle */
    void search(Canvas c, float cx, float cy, float size, int color) {
        line.setColor(color);
        line.setStrokeWidth(2 * dp);
        float rad = size * 0.32f;
        c.drawCircle(cx - size * 0.08f, cy - size * 0.08f, rad, line);
        c.drawLine(cx + rad * 0.55f, cy + rad * 0.55f, cx + size * 0.42f, cy + size * 0.42f, line);
    }

    /** a close cross */
    void cross(Canvas c, float cx, float cy, float size, int color) {
        line.setColor(color);
        line.setStrokeWidth(2 * dp);
        float h = size / 2;
        c.drawLine(cx - h, cy - h, cx + h, cy + h, line);
        c.drawLine(cx - h, cy + h, cx + h, cy - h, line);
    }

    static int withAlpha(int color, float a) {
        int al = Math.round(((color >>> 24) & 0xff) * Math.max(0f, Math.min(1f, a)));
        return (al << 24) | (color & 0xffffff);
    }

    /** color a to b, f from 0 to 1 */
    static int mix(int a, int b, float f) {
        f = Math.max(0f, Math.min(1f, f));
        int ar = (a >> 16) & 0xff, ag = (a >> 8) & 0xff, ab = a & 0xff, aa = (a >>> 24);
        int br = (b >> 16) & 0xff, bg = (b >> 8) & 0xff, bb = b & 0xff, ba = (b >>> 24);
        return ((int) (aa + (ba - aa) * f) << 24) | ((int) (ar + (br - ar) * f) << 16)
                | ((int) (ag + (bg - ag) * f) << 8) | (int) (ab + (bb - ab) * f);
    }
}
