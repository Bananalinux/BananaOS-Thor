package org.hypnos.launcher;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;

/**
 * The drawing both screens share: pictures and tonal plates, pills and chips, the focus state, scrims and fades
 * (gradients: never a blur), text cut to a width or onto two lines, the status and gamepad glyphs, and the console
 * kit (the focus glow, button hints, the systems' badges and glyphs, the HypnOS mark). Every object it
 * draws with is made once here; nothing is allocated while drawing a frame (a title's cut is made the first time the
 * tile is drawn and kept in the tile).
 */
final class Draw {
    final Tokens t;
    final float dp, sp;
    final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), line = new Paint(Paint.ANTI_ALIAS_FLAG),
            text = new Paint(Paint.ANTI_ALIAS_FLAG), image = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    /** black from clear to Tokens.ART_SCRIM, top to bottom of a unit square: the scrim under text on a picture */
    final Paint scrim;
    final Typeface regular, medium;
    private final Path path = new Path();
    /** the outline of a morphing shape (Shapes.morph refills it: one Path for every shape drawn) */
    private final Path shape = new Path();
    private final RectF r = new RectF();
    private final Rect src = new Rect();
    private final float[] radii = new float[8];

    /**
     * The opacity everything drawn is multiplied by, 1 by default: a view sets it around a group of things that fade
     * together (the entrance's staggered items, a tab's content crossfading) and puts it back to 1. A multiplier and
     * not a layer: no offscreen buffer, nothing allocated.
     */
    float fade = 1f;

    /** a color with the current fade applied */
    int f(int color) { return fade >= 1f ? color : withAlpha(color, fade); }

    /** the image paint's opacity for the current fade times a */
    private int imageAlpha(float a) { return Math.round(255 * Math.max(0f, Math.min(1f, a * fade))); }

    Draw(Tokens t, float density, float fontScale) {
        this.t = t;
        dp = density;
        sp = density * fontScale;
        line.setStyle(Paint.Style.STROKE);
        regular = Typeface.DEFAULT;
        Typeface m;
        try { m = Typeface.create("sans-serif-medium", Typeface.NORMAL); } catch (RuntimeException e) { m = null; }
        medium = m != null ? m : Typeface.DEFAULT_BOLD;
        scrim = gradient(0, 1, new int[] { 0x00000000, withAlpha(0xFF000000, Tokens.ART_SCRIM * 0.55f), withAlpha(0xFF000000, Tokens.ART_SCRIM) },
                new float[] { 0f, 0.45f, 1f });
    }

    /** a paint that fills a unit square with a gradient from (0, 0) to (x, y); drawn stretched with unit() */
    static Paint gradient(float x, float y, int[] colors, float[] stops) {
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        p.setShader(new LinearGradient(0, 0, x, y, colors, stops, Shader.TileMode.CLAMP));
        return p;
    }

    /** a gradient paint (gradient()) stretched over a rectangle; tp below b flips it */
    void unit(Canvas c, Paint p, float l, float tp, float rt, float b) {
        int save = c.save();
        c.translate(l, tp);
        c.scale(rt - l, b - tp);
        c.drawRect(0, 0, 1, 1, p);
        c.restoreToCount(save);
    }

    /** a rounded rectangle; radius < 0: a pill */
    void round(Canvas c, float l, float tp, float rt, float b, float radius, int color) {
        r.set(l, tp, rt, b);
        float rad = radius < 0 ? (b - tp) / 2f : radius;
        fill.setColor(f(color));
        c.drawRoundRect(r, rad, rad, fill);
    }

    /** a rounded rectangle's outline, drawn inside its edge */
    void outline(Canvas c, float l, float tp, float rt, float b, float radius, float width, int color) {
        r.set(l + width / 2, tp + width / 2, rt - width / 2, b - width / 2);
        float rad = radius < 0 ? (b - tp) / 2f : radius;
        line.setStrokeWidth(width);
        line.setColor(f(color));
        c.drawRoundRect(r, rad, rad, line);
    }

    /** a rectangle with its left and its right corners rounded apart (a connected button group's buttons) */
    void round(Canvas c, float l, float tp, float rt, float b, float left, float right, int color) {
        r.set(l, tp, rt, b);
        radii[0] = radii[1] = radii[6] = radii[7] = left;
        radii[2] = radii[3] = radii[4] = radii[5] = right;
        path.reset();
        path.addRoundRect(r, radii, Path.Direction.CW);
        fill.setColor(f(color));
        c.drawPath(path, fill);
    }

    /** the Material 3 focus ring: an outline in primary, a gap outside the item */
    void focusRing(Canvas c, float l, float tp, float rt, float b, float radius, float alpha) {
        if (alpha <= 0.01f) return;
        float g = Tokens.FOCUS_GAP * dp, w = Tokens.FOCUS_OUTLINE * dp;
        r.set(l - g - w / 2, tp - g - w / 2, rt + g + w / 2, b + g + w / 2);
        float rad = radius < 0 ? (r.bottom - r.top) / 2f : radius + g + w / 2;
        line.setStrokeWidth(w);
        line.setColor(f(withAlpha(t.primary, alpha)));
        c.drawRoundRect(r, rad, rad, line);
    }

    /** a focused item's lift off the surface: three soft steps of the scrim color under it (no blur) */
    void shadow(Canvas c, float l, float tp, float rt, float b, float radius, float amount) {
        if (amount <= 0.01f) return;
        int color = withAlpha(t.scrim, 0.14f * Math.min(1f, amount));
        for (int i = 3; i >= 1; i--) {
            float e = i * 3 * dp;
            round(c, l - e, tp - e + 6 * dp, rt + e, b + e + 6 * dp, radius + e, color);
        }
    }

    /** the tile's picture center-cropped into a rounded rectangle, with the text scrim over its foot if scrimH > 0 */
    void art(Canvas c, Tile tile, float l, float tp, float rt, float b, float radius, float scrimH) {
        Bitmap bm = tile.image;
        r.set(l, tp, rt, b);
        path.reset();
        path.addRoundRect(r, radius, radius, Path.Direction.CW);
        int save = c.save();
        c.clipPath(path);
        image.setAlpha(imageAlpha(1f));
        drawCovering(c, bm, l, tp, rt, b);
        image.setAlpha(255);
        if (scrimH > 0) {
            scrim.setAlpha(imageAlpha(1f));
            unit(c, scrim, l, b - scrimH, rt, b);
            scrim.setAlpha(255);
        }
        c.restoreToCount(save);
    }

    /**
     * A picture center-cropped into a rectangle at an opacity that rises from nothing at its left edge over the
     * first `ramp` of its width (the hero's backdrop: it comes out of whatever is under it, with no edge). The rise
     * is 24 whole-pixel strips of the same picture through a clip, each a step more opaque: no shader per picture,
     * nothing allocated.
     */
    void picture(Canvas c, Bitmap bm, float l, float tp, float rt, float b, float alpha, float ramp) {
        alpha *= fade;
        if (alpha <= 0.004f) return;
        float w = rt - l;
        if (ramp <= 0f) {
            // (no rise: the whole picture at once, as the top screen's scene is drawn)
            image.setAlpha(Math.round(255 * Math.min(1f, alpha)));
            int save = c.save();
            c.clipRect(l, tp, rt, b);
            drawCovering(c, bm, l, tp, rt, b);
            c.restoreToCount(save);
            image.setAlpha(255);
            return;
        }
        final int steps = 24;
        float edge = Math.round(l);
        for (int i = 0; i <= steps; i++) {
            float next = i == steps ? rt : Math.round(l + w * ramp * (i + 1) / steps);
            image.setAlpha(Math.round(255 * Math.min(1f, alpha) * (i == steps ? 1f : (i + 0.5f) / steps)));
            int save = c.save();
            c.clipRect(edge, tp, next, b);
            drawCovering(c, bm, l, tp, rt, b);
            c.restoreToCount(save);
            edge = next;
        }
        image.setAlpha(255);
    }

    /**
     * The whole picture scaled to cover the rectangle, centred (the caller clips it to the rectangle). Scaling the
     * picture's whole into a larger rectangle, rather than cropping its source to whole pixels, keeps a moving or
     * resizing picture continuous: a crop rounded to the source's pixels stepped by a pixel of the picture now and
     * then (seen as a one-frame pop as a game page's cover settled).
     */
    private void drawCovering(Canvas c, Bitmap bm, float l, float tp, float rt, float b) {
        float bw = bm.getWidth(), bh = bm.getHeight(), s = Math.max((rt - l) / bw, (b - tp) / bh);
        float cx = (l + rt) / 2, cy = (tp + b) / 2;
        src.set(0, 0, bm.getWidth(), bm.getHeight());
        r.set(cx - bw * s / 2, cy - bh * s / 2, cx + bw * s / 2, cy + bh * s / 2);
        c.drawBitmap(bm, src, r, image);
    }

    /**
     * A cover in a card of another shape. Box art comes in every proportion (tall cases, square ones, wide boxes):
     * one within 15% of the card's is cropped to it; any other is shown whole, centered, on its own dark tone.
     */
    void cover(Canvas c, Tile tile, float l, float tp, float rt, float b, float radius) {
        Bitmap bm = tile.image;
        float w = rt - l, h = b - tp, ba = bm.getWidth() / (float) bm.getHeight(), ratio = ba / (w / h);
        if (ratio > 0.87f && ratio < 1.15f) { art(c, tile, l, tp, rt, b, radius, 0); return; }
        round(c, l, tp, rt, b, radius, around(tile));
        float iw = ratio > 1 ? w : h * ba, ih = ratio > 1 ? w / ba : h;
        src.set(0, 0, bm.getWidth(), bm.getHeight());
        path.reset();
        r.set(l, tp, rt, b);
        path.addRoundRect(r, radius, radius, Path.Direction.CW);
        int save = c.save();
        c.clipPath(path);
        r.set(l + (w - iw) / 2, tp + (h - ih) / 2, l + (w + iw) / 2, tp + (h + ih) / 2);
        image.setAlpha(imageAlpha(1f));
        c.drawBitmap(bm, src, r, image);
        image.setAlpha(255);
        c.restoreToCount(save);
    }

    /** the dark tone of the tile's picture (kept in the tile: worked out once, not per frame) */
    int around(Tile tile) {
        if (tile.around == 0) tile.around = tint(t.surfaceContainerHighest, tile.average != 0 ? tile.average : t.surfaceContainerHighest);
        return tile.around;
    }

    /**
     * A tile without a picture: a plate in the tile's tonal container with an emblem (a disc a tone lighter and the
     * title's first letter), so a missing cover reads as a design and not as a hole. (cx, cy): the emblem's center.
     */
    void plate(Canvas c, Tile tile, float l, float tp, float rt, float b, float radius, float cx, float cy, float emblem) {
        round(c, l, tp, rt, b, radius, container(tile));
        emblem(c, tile, cx, cy, emblem);
    }

    /** a plate's emblem: a disc a tone lighter and the title's first letter */
    private void emblem(Canvas c, Tile tile, float cx, float cy, float emblem) {
        int fg = onContainer(tile);
        fill.setColor(f(withAlpha(fg, 0.12f)));
        c.drawCircle(cx, cy, emblem / 2, fill);
        float size = emblem * 0.5f;
        text.setTypeface(medium);
        text.setTextSize(size);
        text.setColor(f(fg));
        c.drawText(tile.initial, cx - text.measureText(tile.initial) / 2, cy + size * 0.36f, text);
    }

    // ---- morphing shapes (Shapes) ------------------------------------------------------------------------------------

    /**
     * A tile's picture, center-cropped, or its plate, inside a shape morphing from a to b at p (Shapes.morph): the
     * dock's and the drawer's icons, which go from a circle to the 9-sided cookie when focused.
     */
    void shaped(Canvas c, Tile tile, float cx, float cy, float radius, float[] a, float[] b, float p, float rot) {
        Shapes.morph(shape, a, b, p, cx, cy, radius, rot);
        Bitmap bm = tile.image;
        if (bm == null) {
            fill.setColor(f(container(tile)));
            c.drawPath(shape, fill);
            emblem(c, tile, cx, cy, radius * 1.5f);
            return;
        }
        int side = Math.min(bm.getWidth(), bm.getHeight()), x = (bm.getWidth() - side) / 2, y = (bm.getHeight() - side) / 2;
        src.set(x, y, x + side, y + side);
        r.set(cx - radius, cy - radius, cx + radius, cy + radius);
        int save = c.save();
        c.clipPath(shape);
        image.setAlpha(imageAlpha(1f));
        c.drawBitmap(bm, src, r, image);
        image.setAlpha(255);
        c.restoreToCount(save);
    }

    /** the morph of a into b at p (Shapes.morph), filled in a color */
    void shapeFill(Canvas c, float[] a, float[] b, float p, float cx, float cy, float radius, float rot, int color) {
        Shapes.morph(shape, a, b, p, cx, cy, radius, rot);
        fill.setColor(f(color));
        c.drawPath(shape, fill);
    }

    /** the last shape drawn by shaped(), filled again in a color (a scrim over an icon) */
    void fillShape(Canvas c, int color) {
        fill.setColor(f(color));
        c.drawPath(shape, fill);
    }

    /** the focus ring around a morphing shape (shaped()): the same outline, the focus gap further out */
    void shapeRing(Canvas c, float cx, float cy, float radius, float[] a, float[] b, float p, float rot, float alpha) {
        if (alpha <= 0.01f) return;
        float g = Tokens.FOCUS_GAP * dp, w = Tokens.FOCUS_OUTLINE * dp;
        Shapes.morph(shape, a, b, p, cx, cy, radius + g + w / 2, rot);
        line.setStrokeWidth(w);
        line.setColor(f(withAlpha(t.primary, alpha)));
        c.drawPath(shape, line);
    }

    /** Material 3's loading indicator (Shapes.loading, t seconds in) in color, its shapes' largest radius `radius` */
    void loading(Canvas c, float t, float cx, float cy, float radius, int color) {
        if (radius <= 0.5f) return;
        Shapes.loading(shape, t, cx, cy, radius);
        fill.setColor(f(color));
        c.drawPath(shape, fill);
    }

    int container(Tile tile) { return tile.tone == 0 ? t.primaryContainer : tile.tone == 1 ? t.secondaryContainer : t.tertiaryContainer; }

    int onContainer(Tile tile) { return tile.tone == 0 ? t.onPrimaryContainer : tile.tone == 1 ? t.onSecondaryContainer : t.onTertiaryContainer; }

    /** the tile's title at (x, baseline), cut with an ellipsis to width (the cut is kept in the tile) */
    void textIn(Canvas c, Tile tile, float x, float baseline, float width) {
        if (tile.cutFor != width || tile.cut == null) {
            tile.cut = cut(tile.title, width);
            tile.cutFor = width;
        }
        c.drawText(tile.cut, x, baseline, text);
    }

    /**
     * The tile's title on up to two lines of a width, broken between words, the second cut with an ellipsis: into
     * tile.line1 and line2 (kept in the tile). Measured with the text paint as it is set.
     */
    void lines(Tile tile, float width) {
        if (tile.linesFor == width && tile.line1 != null) return;
        tile.linesFor = width;
        String s = tile.title == null ? "" : tile.title;
        tile.line2 = null;
        if (text.measureText(s) <= width) { tile.line1 = s; return; }
        int n = Math.max(1, text.breakText(s, true, width, null));
        int space = s.lastIndexOf(' ', n);
        int at = space > 0 ? space : n;
        tile.line1 = s.substring(0, at).trim();
        tile.line2 = cut(s.substring(at).trim(), width);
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
        text.setColor(f(color));
        c.drawText(s, x, baseline, text);
    }

    float width(String s, float size, Typeface tf) {
        text.setTypeface(tf);
        text.setTextSize(size * sp);
        return text.measureText(s);
    }

    /** a chip: a small tonal rectangle (corner small) with a label; returns its width */
    float chip(Canvas c, String s, float x, float tp, float h, int bg, int fg) {
        float w = width(s, Tokens.LABEL_LARGE, medium) + 24 * dp;
        round(c, x, tp, x + w, tp + h, Tokens.CORNER_SMALL * dp, bg);
        label(c, s, x + 12 * dp, tp + h / 2 + 5 * dp, Tokens.LABEL_LARGE, medium, fg);
        return w;
    }

    // ---- glyphs (drawn, not fonts or vector assets: a few lines each) ------------------------------------------------

    /** a gamepad button: a disc with its letter (A, X, Y), or a pill for a longer name (L1, R1); returns its width */
    float button(Canvas c, String name, float x, float cy, float h, int bg, int fg) {
        float tw = width(name, Tokens.LABEL_MEDIUM, medium);
        float w = name.length() > 1 ? tw + 14 * dp : h;
        round(c, x, cy - h / 2, x + w, cy + h / 2, Tokens.PILL, bg);
        label(c, name, x + (w - tw) / 2, cy + 4.3f * dp, Tokens.LABEL_MEDIUM, medium, fg);
        return w;
    }

    /** battery: a rounded body with the level filled, a tip; charging: the level quieter and a bolt over it */
    void battery(Canvas c, float x, float cy, float h, int percent, boolean charging, int color) {
        float w = h * 1.9f;
        line.setStrokeWidth(Math.max(1f, 1.4f * dp));
        line.setColor(f(color));
        r.set(x, cy - h / 2, x + w, cy + h / 2);
        c.drawRoundRect(r, h * 0.25f, h * 0.25f, line);
        round(c, x + w + dp, cy - h * 0.2f, x + w + 2.6f * dp, cy + h * 0.2f, dp, color);
        float in = 2.2f * dp, lv = Math.max(0, Math.min(100, percent)) / 100f;
        int fc = percent <= 15 && !charging ? t.error : color;
        round(c, x + in, cy - h / 2 + in, x + in + (w - 2 * in) * lv, cy + h / 2 - in, h * 0.12f, charging ? withAlpha(fc, 0.4f) : fc);
        if (charging) bolt(c, x + w / 2, cy, h * 0.9f, color);
    }

    /** a lightning bolt (charging) centred on cx, cy, h tall */
    void bolt(Canvas c, float cx, float cy, float h, int color) {
        float u = h / 14f;
        path.reset();
        path.moveTo(cx + 1.5f * u, cy - 7 * u);
        path.lineTo(cx - 4 * u, cy + 1 * u);
        path.lineTo(cx - 0.2f * u, cy + 1 * u);
        path.lineTo(cx - 1.5f * u, cy + 7 * u);
        path.lineTo(cx + 4 * u, cy - 1 * u);
        path.lineTo(cx + 0.2f * u, cy - 1 * u);
        path.close();
        fill.setColor(f(color));
        c.drawPath(path, fill);
    }

    /** Wi-Fi: a dot and three arcs, its level's solid and the rest faint (level 0..3; -1: off, all faint) */
    void wifi(Canvas c, float cx, float bottom, float size, int level, int color) {
        float sw = size * 0.14f;
        fill.setColor(f(level >= 0 ? color : withAlpha(color, 0.3f)));
        c.drawCircle(cx, bottom - sw * 0.6f, sw * 0.75f, fill);
        line.setStrokeWidth(sw);
        for (int i = 1; i <= 3; i++) {
            float rad = (size - sw) * i / 3f;
            r.set(cx - rad, bottom - sw * 0.6f - rad, cx + rad, bottom - sw * 0.6f + rad);
            line.setColor(f(i <= level ? color : withAlpha(color, 0.3f)));
            c.drawArc(r, 225, 90, false, line);
        }
    }

    /** a magnifier: ring and handle */
    void search(Canvas c, float cx, float cy, float size, int color) {
        line.setColor(f(color));
        line.setStrokeWidth(2 * dp);
        float rad = size * 0.32f;
        c.drawCircle(cx - size * 0.08f, cy - size * 0.08f, rad, line);
        c.drawLine(cx + rad * 0.55f, cy + rad * 0.55f, cx + size * 0.42f, cy + size * 0.42f, line);
    }

    /** a close cross */
    void cross(Canvas c, float cx, float cy, float size, int color) {
        line.setColor(f(color));
        line.setStrokeWidth(2 * dp);
        float h = size / 2;
        c.drawLine(cx - h, cy - h, cx + h, cy + h, line);
        c.drawLine(cx - h, cy + h, cx + h, cy - h, line);
    }

    /** two stacked cards (the empty states' glyph): outlines in color */
    void stack(Canvas c, float cx, float cy, float size, int color) {
        float w = size * 0.62f, h = size * 0.44f, o = size * 0.12f, rad = size * 0.09f, sw = 2 * dp;
        outline(c, cx - w / 2 + o, cy - h / 2 - o, cx + w / 2 + o, cy + h / 2 - o, rad, sw, withAlpha(color, 0.45f));
        outline(c, cx - w / 2 - o, cy - h / 2 + o, cx + w / 2 - o, cy + h / 2 + o, rad, sw, color);
    }

    // ---- the console kit: focus glow, lift, hints, badges, the mark, the systems' glyphs ---------------------------------

    /** a soft halo outside the focus ring: steps of primary, fainter outwards (no blur) */
    void glow(Canvas c, float l, float tp, float rt, float b, float radius, float alpha) {
        if (alpha <= 0.01f) return;
        float g = (Tokens.FOCUS_GAP + Tokens.FOCUS_OUTLINE) * dp;
        final int n = 9;
        line.setStrokeWidth(2 * dp + 1);
        for (int i = 0; i < n; i++) {
            float e = g + (i * 2 + 1) * dp, k = 1f - i / (float) n;
            r.set(l - e, tp - e, rt + e, b + e);
            line.setColor(f(withAlpha(t.primary, alpha * 0.34f * k * k)));
            float rad = radius < 0 ? (r.bottom - r.top) / 2f : radius + e;
            c.drawRoundRect(r, rad, rad, line);
        }
    }

    /** the same around a morphing shape (shaped()) */
    void shapeGlow(Canvas c, float cx, float cy, float radius, float[] a, float[] b, float p, float rot, float alpha) {
        if (alpha <= 0.01f) return;
        float g = (Tokens.FOCUS_GAP + Tokens.FOCUS_OUTLINE) * dp;
        final int n = 7;
        line.setStrokeWidth(4 * dp + 1);
        for (int i = 0; i < n; i++) {
            float k = 1f - i / (float) n;
            Shapes.morph(shape, a, b, p, cx, cy, radius + g + (2 * i + 1) * dp, rot);
            line.setColor(f(withAlpha(t.primary, alpha * 0.26f * k * k)));
            c.drawPath(shape, line);
        }
    }

    /** a deeper lift than shadow(), for the row's focused tile and the card of what is playing: five steps, further down */
    void lift(Canvas c, float l, float tp, float rt, float b, float radius, float amount) {
        if (amount <= 0.01f) return;
        int color = withAlpha(t.scrim, 0.13f * Math.min(1f, amount));
        for (int i = 5; i >= 1; i--) {
            float e = i * 3.5f * dp;
            round(c, l - e, tp - e + 10 * dp, rt + e, b + e + 10 * dp, radius + e, color);
        }
    }

    /** a button hint: the button's glyph (in primary for what A does) and what it does; returns its width */
    float hint(Canvas c, String name, String what, float x, float cy, boolean primary) {
        float w = button(c, name, x, cy, 24 * dp, primary ? t.primary : t.surfaceContainerHighest, primary ? t.onPrimary : t.onSurface);
        if (what.isEmpty()) return w;
        label(c, what, x + w + 8 * dp, cy + 5 * dp, Tokens.LABEL_LARGE, medium, t.onSurface);
        return w + 8 * dp + width(what, Tokens.LABEL_LARGE, medium);
    }

    /**
     * A hint for up and down on the D-pad (a disc with a chevron up and one down, as the buttons' discs) and its
     * word; returns its width
     */
    float updown(Canvas c, String what, float x, float cy) {
        float h = 24 * dp, mx = x + h / 2, a = 4.5f * dp, gap = 2.5f * dp;
        round(c, x, cy - h / 2, x + h, cy + h / 2, Tokens.PILL, t.surfaceContainerHighest);
        line.setColor(f(t.onSurface));
        line.setStrokeWidth(1.8f * dp);
        c.drawLine(mx - a, cy - gap, mx, cy - gap - a, line);
        c.drawLine(mx, cy - gap - a, mx + a, cy - gap, line);
        c.drawLine(mx - a, cy + gap, mx, cy + gap + a, line);
        c.drawLine(mx, cy + gap + a, mx + a, cy + gap, line);
        label(c, what, x + h + 8 * dp, cy + 5 * dp, Tokens.LABEL_LARGE, medium, t.onSurface);
        return updownWidth(what);
    }

    float updownWidth(String what) { return 24 * dp + 8 * dp + width(what, Tokens.LABEL_LARGE, medium); }

    float hintWidth(String name, String what) {
        float w = name.length() > 1 ? width(name, Tokens.LABEL_MEDIUM, medium) + 14 * dp : 24 * dp;
        return what.isEmpty() ? w : w + 8 * dp + width(what, Tokens.LABEL_LARGE, medium);
    }

    /** a system's badge: its short code in Tokens.INK on its accent; returns its width (0 for no code) */
    float badge(Canvas c, String code, float x, float tp, int accent) {
        if (code == null || code.isEmpty()) return 0;
        float h = 20 * dp, w = width(code, Tokens.LABEL_MEDIUM, medium) + 14 * dp;
        round(c, x, tp, x + w, tp + h, 6 * dp, accent);
        label(c, code, x + 7 * dp, tp + 14.3f * dp, Tokens.LABEL_MEDIUM, medium, Tokens.INK);
        return w;
    }

    /** the tile's system, worked out once from its subtitle and kept in the tile (Systems) */
    void system(Tile tile) {
        if (tile.kind >= 0) return;
        if (tile.subtitle == null || !tile.subtitle.equals(lastSystem)) {
            // (a system's games come one after another: asked once for the lot)
            lastSystem = tile.subtitle;
            lastKind = Systems.kind(lastSystem);
            lastCode = Systems.code(lastSystem);
            int a = Systems.accent(lastSystem);
            lastAccent = a != 0 ? a : t.primary;
        }
        tile.kind = lastKind;
        tile.code = lastCode;
        tile.accent = lastAccent;
    }

    private String lastSystem, lastCode;
    private int lastKind, lastAccent;

    /**
     * The HypnOS mark, as branding/hypnos/make-logo.py draws it: a 9-lobed cookie (shallow scallops, a tip straight
     * up) in primary, a 1.25-turn Archimedean spiral (round caps) and its centre dot in onPrimary. Both outlines are
     * made once in unit size; a draw only scales them, so it allocates nothing.
     */
    void mark(Canvas c, float cx, float cy, float rad) {
        int save = c.save();
        c.translate(cx, cy);
        c.scale(rad, rad);
        fill.setColor(f(t.primary));
        c.drawPath(MARK_COOKIE, fill);
        markLine.setColor(f(t.onPrimary));
        c.drawPath(MARK_SPIRAL, markLine);
        fill.setColor(f(t.onPrimary));
        c.drawCircle(0, 0, MARK_DOT, fill);
        c.restoreToCount(save);
    }

    // (make-logo.py's geometry: keep the two in step)
    private static final int MARK_LOBES = 9;
    private static final float MARK_SCALLOP = 0.11f, MARK_VALLEY = 0.06f, MARK_DOT = 0.115f, MARK_R0 = 0.30f,
            MARK_R1 = 0.63f, MARK_TURNS = 1.25f, MARK_W = 0.15f, MARK_ROT = 205f;
    static final Path MARK_COOKIE = markCookie(), MARK_SPIRAL = markSpiral();
    private final Paint markLine = markPaint();

    private static Paint markPaint() {
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeCap(Paint.Cap.ROUND);
        p.setStrokeWidth(MARK_W);
        return p;
    }

    private static Path markCookie() {
        Path p = new Path();
        int n = 360;
        for (int i = 0; i < n; i++) {
            double th = 2 * Math.PI * i / n, k = Math.cos(MARK_LOBES * (th - Math.toRadians(-90)) / 2);
            double r = 1 - MARK_SCALLOP * (1 - Math.sqrt((k * k + MARK_VALLEY) / (1 + MARK_VALLEY)));
            float x = (float) (r * Math.cos(th)), y = (float) (r * Math.sin(th));
            if (i == 0) p.moveTo(x, y); else p.lineTo(x, y);
        }
        p.close();
        return p;
    }

    private static Path markSpiral() {
        Path p = new Path();
        int n = 120;
        for (int i = 0; i <= n; i++) {
            double u = (double) i / n, th = (u - 1) * MARK_TURNS * 2 * Math.PI + Math.toRadians(MARK_ROT);
            double r = MARK_R0 + (MARK_R1 - MARK_R0) * u;
            float x = (float) (r * Math.cos(th)), y = (float) (r * Math.sin(th));
            if (i == 0) p.moveTo(x, y); else p.lineTo(x, y);
        }
        return p;
    }

    /** the player's spot: a disc with their initial, ringed in primary */
    void avatar(Canvas c, float cx, float cy, float rad, String initial) {
        fill.setColor(f(t.primaryContainer));
        c.drawCircle(cx, cy, rad, fill);
        if (initial == null || initial.isEmpty()) {
            // no name to take a letter from: the HypnOS mark's 9-sided cookie, as an outline with its dot
            Shapes.morph(shape, Shapes.COOKIE9, Shapes.COOKIE9, 0f, cx, cy, rad * 0.58f, 0f);
            line.setStrokeWidth(1.8f * dp);
            line.setColor(f(t.onPrimaryContainer));
            c.drawPath(shape, line);
            fill.setColor(f(t.onPrimaryContainer));
            c.drawCircle(cx, cy, rad * 0.14f, fill);
        } else {
            float size = rad * 0.95f;
            text.setTypeface(medium);
            text.setTextSize(size);
            text.setColor(f(t.onPrimaryContainer));
            c.drawText(initial, cx - text.measureText(initial) / 2, cy + size * 0.36f, text);
        }
        line.setStrokeWidth(2 * dp);
        line.setColor(f(t.primary));
        c.drawCircle(cx, cy, rad + 3 * dp, line);
    }

    /** a filled star of radius rad (a favourite's mark) */
    /** something went wrong: a ring with an exclamation mark in it (the hero's error chip) */
    void alert(Canvas c, float cx, float cy, float rad, int color) {
        float sw = Math.max(1.5f * dp, rad * 0.22f);
        line.setStrokeWidth(sw);
        line.setColor(f(color));
        fill.setColor(f(color));
        c.drawCircle(cx, cy, rad - sw / 2, line);
        c.drawLine(cx, cy - rad * 0.48f, cx, cy + rad * 0.1f, line);
        c.drawCircle(cx, cy + rad * 0.45f, sw * 0.62f, fill);
    }

    void star(Canvas c, float cx, float cy, float rad, int color) {
        Shapes.morph(shape, Shapes.STAR, Shapes.STAR, 0f, cx, cy, rad, 0f);
        fill.setColor(f(color));
        c.drawPath(shape, fill);
    }

    /**
     * A system's glyph (Systems' kinds), a few strokes in a square of size s. Our own generic shapes, no maker's
     * mark: a handheld, a disc, a cube, two screens, a console, a clock (played last), a grid (apps), a stack
     * (running), a cog-like ring (settings), a star (favourites), a stick (arcade), a monitor (computers).
     */
    void sys(Canvas c, int kind, float cx, float cy, float s, int color) {
        float sw = Math.max(1.5f * dp, s * 0.09f);
        line.setStrokeWidth(sw);
        line.setColor(f(color));
        fill.setColor(f(color));
        switch (kind) {
            case Systems.HANDHELD: {
                float w = s * 0.94f, h = s * 0.54f;
                r.set(cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2);
                c.drawRoundRect(r, h * 0.36f, h * 0.36f, line);
                r.set(cx - w * 0.2f, cy - h * 0.24f, cx + w * 0.2f, cy + h * 0.24f);
                c.drawRoundRect(r, sw * 0.6f, sw * 0.6f, fill);
                c.drawCircle(cx - w * 0.34f, cy, sw * 0.75f, fill);
                c.drawCircle(cx + w * 0.34f, cy, sw * 0.75f, fill);
                break;
            }
            case Systems.DISC:
                c.drawCircle(cx, cy, s * 0.42f, line);
                c.drawCircle(cx, cy, s * 0.13f, fill);
                r.set(cx - s * 0.27f, cy - s * 0.27f, cx + s * 0.27f, cy + s * 0.27f);
                c.drawArc(r, 200, 60, false, line);
                break;
            case Systems.CUBE: {
                float h = s * 0.38f;
                r.set(cx - h, cy - h, cx + h, cy + h);
                c.drawRoundRect(r, s * 0.14f, s * 0.14f, line);
                c.drawCircle(cx, cy - s * 0.04f, s * 0.15f, line);
                c.drawLine(cx - h * 0.5f, cy + h * 0.62f, cx + h * 0.5f, cy + h * 0.62f, line);
                break;
            }
            case Systems.DUAL: {
                float w = s * 0.62f, h = s * 0.36f, g = s * 0.05f;
                r.set(cx - w / 2, cy - g - h, cx + w / 2, cy - g);
                c.drawRoundRect(r, s * 0.08f, s * 0.08f, line);
                r.set(cx - w / 2, cy + g, cx + w / 2, cy + g + h);
                c.drawRoundRect(r, s * 0.08f, s * 0.08f, line);
                c.drawCircle(cx, cy + g + h / 2, sw * 0.7f, fill);
                break;
            }
            case Systems.CONSOLE: {
                float w = s * 0.86f, h = s * 0.4f;
                r.set(cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2);
                c.drawRoundRect(r, s * 0.1f, s * 0.1f, line);
                c.drawLine(cx - w * 0.3f, cy, cx + w * 0.05f, cy, line);
                c.drawCircle(cx + w * 0.28f, cy, sw * 0.8f, fill);
                break;
            }
            case Systems.RECENT:
                c.drawCircle(cx, cy, s * 0.42f, line);
                c.drawLine(cx, cy - s * 0.24f, cx, cy, line);
                c.drawLine(cx, cy, cx + s * 0.17f, cy + s * 0.1f, line);
                break;
            case Systems.APPS: {
                float q = s * 0.2f, o = s * 0.24f;
                for (int i = 0; i < 4; i++) {
                    float x = cx + (i % 2 == 0 ? -o : o), y = cy + (i < 2 ? -o : o);
                    r.set(x - q, y - q, x + q, y + q);
                    c.drawRoundRect(r, q * 0.5f, q * 0.5f, fill);
                }
                break;
            }
            case Systems.RUNNING:
                stack(c, cx, cy, s * 1.25f, color);
                break;
            case Systems.FAVOURITE:
                star(c, cx, cy + s * 0.03f, s * 0.5f, color);
                break;
            case Systems.NEW:
                // something new: a sparkle (a long cross and a short one between its arms) and a small one beside it
                c.drawLine(cx - s * 0.1f, cy - s * 0.42f, cx - s * 0.1f, cy + s * 0.34f, line);
                c.drawLine(cx - s * 0.48f, cy - s * 0.04f, cx + s * 0.28f, cy - s * 0.04f, line);
                c.drawLine(cx - s * 0.3f, cy - s * 0.24f, cx + s * 0.1f, cy + s * 0.16f, line);
                c.drawLine(cx + s * 0.1f, cy - s * 0.24f, cx - s * 0.3f, cy + s * 0.16f, line);
                c.drawCircle(cx + s * 0.34f, cy + s * 0.3f, s * 0.09f, fill);
                break;
            case Systems.ARCADE: {
                // a stick: its ball, its stem, its base
                c.drawCircle(cx, cy - s * 0.26f, s * 0.15f, fill);
                c.drawLine(cx, cy - s * 0.14f, cx, cy + s * 0.2f, line);
                r.set(cx - s * 0.4f, cy + s * 0.18f, cx + s * 0.4f, cy + s * 0.42f);
                c.drawRoundRect(r, s * 0.1f, s * 0.1f, line);
                break;
            }
            case Systems.COMPUTER: {
                // a monitor on its foot
                float w = s * 0.84f, h = s * 0.54f;
                r.set(cx - w / 2, cy - s * 0.4f, cx + w / 2, cy - s * 0.4f + h);
                c.drawRoundRect(r, s * 0.09f, s * 0.09f, line);
                c.drawLine(cx, cy - s * 0.4f + h, cx, cy + s * 0.36f, line);
                c.drawLine(cx - s * 0.2f, cy + s * 0.38f, cx + s * 0.2f, cy + s * 0.38f, line);
                break;
            }
            default:
                c.drawCircle(cx, cy, s * 0.36f, line);
                c.drawCircle(cx, cy, s * 0.11f, fill);
                for (int i = 0; i < 4; i++) {
                    float dx = i == 0 ? 1 : i == 1 ? -1 : 0, dy = i == 2 ? 1 : i == 3 ? -1 : 0;
                    c.drawLine(cx + dx * s * 0.36f, cy + dy * s * 0.36f, cx + dx * s * 0.5f, cy + dy * s * 0.5f, line);
                }
        }
    }

    /**
     * A tile without a picture, in the row of tiles: a plate in the tile's tonal container, its system's glyph on a
     * disc a tone lighter and its name under it on up to two lines (broken for `textW`, the tile's width at rest, so
     * the lines do not change while it grows). A missing cover reads as a design, and still says which game it is.
     */
    void namePlate(Canvas c, Tile tile, float l, float tp, float rt, float b, float radius, float textW) {
        round(c, l, tp, rt, b, radius, container(tile));
        system(tile);
        int fg = onContainer(tile);
        float cx = (l + rt) / 2, h = b - tp, e = Math.min(56 * dp, h * 0.36f), cy = tp + h * 0.36f;
        fill.setColor(f(withAlpha(fg, 0.12f)));
        c.drawCircle(cx, cy, e / 2, fill);
        if (tile.subtitle != null) sys(c, tile.kind, cx, cy, e * 0.52f, fg);
        else {
            text.setTypeface(medium);
            text.setTextSize(e * 0.5f);
            text.setColor(f(fg));
            c.drawText(tile.initial, cx - text.measureText(tile.initial) / 2, cy + e * 0.18f, text);
        }
        text.setTypeface(medium);
        text.setTextSize(Tokens.LABEL_MEDIUM * sp);
        text.setColor(f(fg));
        lines(tile, textW);
        float ty = cy + e / 2 + 22 * dp;
        c.drawText(tile.line1, cx - text.measureText(tile.line1) / 2, ty, text);
        if (tile.line2 != null) c.drawText(tile.line2, cx - text.measureText(tile.line2) / 2, ty + 16 * dp, text);
    }

    /** s on up to two lines of a width, broken between words, the second cut: into out[0] and out[1] (null: one line) */
    void split(String s, float width, String[] out) {
        out[1] = null;
        if (s == null) s = "";
        if (text.measureText(s) <= width) { out[0] = s; return; }
        int n = Math.max(1, text.breakText(s, true, width, null));
        int space = s.lastIndexOf(' ', n);
        int at = space > 0 ? space : n;
        out[0] = s.substring(0, at).trim();
        out[1] = cut(s.substring(at).trim(), width);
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

    /** relative luminance (WCAG 2), 0 to 1 */
    static float luminance(int color) {
        return 0.2126f * linear((color >> 16) & 0xff) + 0.7152f * linear((color >> 8) & 0xff) + 0.0722f * linear(color & 0xff);
    }

    private static float linear(int v) {
        float s = v / 255f;
        return s <= 0.04045f ? s / 12.92f : (float) Math.pow((s + 0.055f) / 1.055f, 2.4f);
    }

    /** the contrast of two opaque colors (WCAG 2), 1 to 21 */
    static float contrast(int a, int b) {
        float la = luminance(a), lb = luminance(b);
        return (Math.max(la, lb) + 0.05f) / (Math.min(la, lb) + 0.05f);
    }

    /**
     * The hero's backdrop color for a picture's color: Tokens.HERO_TINT of it over the surface, less for a bright
     * picture so the result stays under HERO_TINT_MAX_LUMINANCE (text on it keeps its contrast). Not for a frame:
     * called when the focus moves.
     */
    static int tint(int surface, int color) {
        float f = Tokens.HERO_TINT;
        int out = mix(surface, color | 0xFF000000, f);
        for (int i = 0; i < 6 && luminance(out) > Tokens.HERO_TINT_MAX_LUMINANCE; i++) {
            f *= 0.8f;
            out = mix(surface, color | 0xFF000000, f);
        }
        return out;
    }
}
