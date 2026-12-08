package org.hypnos.thormenu;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;

/**
 * A drawing of the Thor's lower half: the body, the bottom screen, the d-pad, the two sticks, A B X Y, the shoulder
 * buttons behind the top edge, Select, Start, Home, the Thor button under the screen and the two back buttons behind
 * the bottom edge. It is a diagram, not a portrait: the places are schematic (not measured on a Thor), what matters is
 * which control is which.
 *
 * Two uses, both in HypnOS settings (MenuView draws it inside the rows' container):
 *   - beside the Controller page's rows: the controls the focused row is about are lit (primary, with a glow), fading
 *     and popping a little as the focus moves;
 *   - as the Help page: larger, with a label for each button around it (Guide), joined to its control by a line.
 *
 * Like MenuView it allocates nothing while drawing: the paints and the rectangle are fields, the texts are constants,
 * and the springs' values come from the caller.
 */
final class PadArt {
    // the controls, one bit each (Row.lit, Guide.Label.control)
    static final int DPAD = 1, LSTICK = 1 << 1, RSTICK = 1 << 2, A = 1 << 3, B = 1 << 4, X = 1 << 5, Y = 1 << 6,
        L1 = 1 << 7, R1 = 1 << 8, L2 = 1 << 9, R2 = 1 << 10, SELECT = 1 << 11, START = 1 << 12, HOME = 1 << 13,
        THOR = 1 << 14, M1 = 1 << 15, M2 = 1 << 16;
    static final int FACE = A | B | X | Y, STICKS = LSTICK | RSTICK, TRIGGERS = L2 | R2, BACK = M1 | M2;
    static final int COUNT = 17;

    /** the drawing's own units: W x H, the body from BODY_TOP to BODY_BOTTOM */
    static final float W = 320, H = 206, BODY_TOP = 24, BODY_BOTTOM = 194;
    // each control's centre, by bit number (in the drawing's units)
    private static final float[] CX = { 49, 49, 271, 271, 286, 256, 271, 54, 266, 53, 267, 36, 284, 66, 160, 62, 258 };
    private static final float[] CY = { 76, 138, 138, 91, 76, 76, 61, 23, 23, 12, 12, 176, 176, 176, 172, 196, 196 };
    private static final String[] FACE_NAME = { "A", "B", "X", "Y" };

    private final float dp;
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint glyph = new Paint(Paint.ANTI_ALIAS_FLAG), keyP = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint titleP = new Paint(Paint.ANTI_ALIAS_FLAG), subP = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF rect = new RectF();

    // per draw: where the drawing is and how big, the colors, what is lit
    private float x0, y0, s, alpha, lf, pop;
    private int lit, litFrom;
    private int[] k;

    PadArt(float dp, float sp) {
        this.dp = dp;
        Typeface medium = Typeface.create(Theme17.FAMILY_MEDIUM, Typeface.NORMAL);
        fill.setStyle(Paint.Style.FILL);
        stroke.setStyle(Paint.Style.STROKE);
        glyph.setTypeface(medium);
        keyP.setTextSize(Theme17.LABEL_MEDIUM * sp); keyP.setTypeface(medium);
        titleP.setTextSize(Theme17.LABEL_LARGE * sp); titleP.setTypeface(medium);
        subP.setTextSize(Theme17.LABEL_MEDIUM * sp); subP.setTypeface(Typeface.DEFAULT);
    }

    /**
     * Draws into (l, t, r, b). lit: the controls lit now; litFrom: those lit before the last change; lf: the fade
     * between the two (0..1, effects); pop: the same on a spatial spring (it passes 1: the newly lit control swells
     * and settles); alpha: the whole drawing's opacity. labels: null beside rows, else the Help page's (Guide).
     */
    void draw(Canvas c, int[] k, float l, float t, float r, float b, int lit, int litFrom, float lf, float pop, float alpha,
            Guide.Label[] labels) {
        this.k = k; this.lit = lit; this.litFrom = litFrom; this.lf = lf; this.pop = pop; this.alpha = alpha;
        if (labels == null) {
            // beside the rows: a card of its own, the drawing in its middle
            rect.set(l, t, r, b);
            fill.setColor(ink(k[Theme17.SURFACE_CONTAINER_HIGH]));
            c.drawRoundRect(rect, Theme17.CARD_REST * dp, Theme17.CARD_REST * dp, fill);
            s = Math.min((r - l - 12 * dp) / W, (b - t - 12 * dp) / H);
            x0 = (l + r) / 2 - W * s / 2;
            y0 = (t + b) / 2 - H * s / 2;
            pad(c);
            return;
        }
        // the page: the drawing in the middle, a column of labels on each side
        s = Math.min((r - l) * 0.31f / W, (b - t - 16 * dp) / H);
        x0 = (l + r) / 2 - W * s / 2;
        y0 = (t + b) / 2 - H * s / 2;
        int nl = 0, nr = 0;
        for (Guide.Label g : labels) { if (g.left) nl++; else nr++; }
        int il = 0, ir = 0;
        stroke.setStrokeWidth(dp);
        for (int i = 0; i < labels.length; i++) {
            final Guide.Label g = labels[i];
            final float slot = (b - t) / Math.max(1, g.left ? nl : nr);
            final int at = g.left ? il++ : ir++;
            final float cy = t + slot * (at + 0.5f);
            // a run of labels on one side that say the same ("The game's"): the words once, beside a bracket that
            // joins their badges, not once a line
            final int first = runStart(labels, i), last = runEnd(labels, i);
            final boolean run = last - first >= 2;
            final float edge = g.left ? x0 - 14 * dp : x0 + W * s + 14 * dp;
            label(c, g, edge, cy, l + 4 * dp, r - 4 * dp, !run);
            if (run && i == last) bracket(c, g, labels, first, last, slot, t, edge, l + 4 * dp);
        }
        pad(c);
    }

    /** the first and the last label of the run of same-worded labels on one side that label i is in */
    private static int runStart(Guide.Label[] ls, int i) {
        int j = i;
        while (j > 0 && alike(ls[j - 1], ls[i])) j--;
        return j;
    }

    private static int runEnd(Guide.Label[] ls, int i) {
        int j = i;
        while (j < ls.length - 1 && alike(ls[j + 1], ls[i])) j++;
        return j;
    }

    private static boolean alike(Guide.Label x, Guide.Label y) {
        return x.left == y.left && x.title.equals(y.title) && x.sub.isEmpty() && y.sub.isEmpty();
    }

    /** a run's words once: a thin bracket beyond the badges of labels first..last, the title by its middle */
    private void bracket(Canvas c, Guide.Label g, Guide.Label[] ls, int first, int last, float slot, float t, float edge, float minX) {
        // (past the run's widest badge)
        float kw = 0;
        for (int j = first; j <= last; j++) kw = Math.max(kw, Math.max(20 * dp, keyP.measureText(ls[j].key) + 12 * dp));
        int before = 0;
        for (int j = 0; j < first; j++) if (ls[j].left == g.left) before++;
        final float y0 = t + slot * (before + 0.5f), y1 = t + slot * (before + last - first + 0.5f);
        final float bx = g.left ? edge - kw - 8 * dp : edge + kw + 8 * dp, tick = 4 * dp * (g.left ? 1 : -1);
        stroke.setColor(ink(k[Theme17.OUTLINE_VARIANT]));
        c.drawLine(bx, y0, bx, y1, stroke);
        c.drawLine(bx, y0, bx + tick, y0, stroke);
        c.drawLine(bx, y1, bx + tick, y1, stroke);
        final float cy = (y0 + y1) / 2, tx = g.left ? bx - 8 * dp : bx + 8 * dp;
        titleP.setColor(ink(k[Theme17.ON_SURFACE]));
        c.drawText(g.title, g.left ? Math.max(minX, tx - titleP.measureText(g.title)) : tx, cy + titleP.getTextSize() / 3, titleP);
    }

    /** one label: the button's badge nearest the drawing, its words beyond (words: else a bracket says them), a line
     *  from the badge to the control */
    private void label(Canvas c, Guide.Label g, float edge, float cy, float minX, float maxX, boolean words) {
        final int dir = g.left ? -1 : 1;
        final float kw = Math.max(20 * dp, keyP.measureText(g.key) + 12 * dp), hh = 10 * dp;
        final float bx0 = g.left ? edge - kw : edge, bx1 = bx0 + kw;
        // the line: from the badge's inner side to the control (the lettered buttons need none: the letter is on them)
        if ((g.control & FACE) == 0) {
            final int bit = Integer.numberOfTrailingZeros(g.control);
            final float tx = x0 + CX[bit] * s, ty = y0 + CY[bit] * s;
            stroke.setColor(ink(k[Theme17.OUTLINE]));
            c.drawLine(g.left ? bx1 + 3 * dp : bx0 - 3 * dp, cy, tx, ty, stroke);
            fill.setColor(ink(k[Theme17.OUTLINE]));
            c.drawCircle(tx, ty, 2.5f * dp, fill);
        }
        rect.set(bx0, cy - hh, bx1, cy + hh);
        fill.setColor(ink(k[Theme17.SURFACE_CONTAINER_HIGHEST]));
        c.drawRoundRect(rect, hh, hh, fill);
        keyP.setColor(ink(k[Theme17.ON_SURFACE]));
        c.drawText(g.key, (bx0 + bx1) / 2 - keyP.measureText(g.key) / 2, cy + keyP.getTextSize() * 0.36f, keyP);
        if (!words) return;
        final float tx = g.left ? bx0 - 8 * dp : bx1 + 8 * dp;
        final boolean two = !g.sub.isEmpty();
        final float ty = two ? cy - 2 * dp : cy + titleP.getTextSize() / 3;
        titleP.setColor(ink(k[Theme17.ON_SURFACE]));
        c.drawText(g.title, g.left ? Math.max(minX, tx - titleP.measureText(g.title)) : tx, ty, titleP);
        if (two) {
            subP.setColor(ink(k[Theme17.ON_SURFACE_VARIANT]));
            c.drawText(g.sub, g.left ? Math.max(minX, tx - subP.measureText(g.sub)) : tx, cy + 13 * dp, subP);
        }
    }

    private int ink(int color) { return Theme17.alpha(color, alpha); }

    /** how lit a control is: 1 lit, 0 not, between while the light moves */
    private float on(int bit) {
        final boolean now = (lit & bit) != 0, was = (litFrom & bit) != 0;
        return now ? (was ? 1 : lf) : was ? 1 - lf : 0;
    }

    /** a lit control's size: a newly lit one swells past its size and settles (the spatial spring) */
    private float size(int bit) {
        final boolean now = (lit & bit) != 0, was = (litFrom & bit) != 0;
        return 1 + 0.12f * (now ? (was ? 1 : pop) : was ? 1 - Math.min(1f, pop) : 0);
    }

    private float px(float x) { return x0 + x * s; }
    private float py(float y) { return y0 + y * s; }

    private void box(float l, float t, float r, float b) { rect.set(px(l), py(t), px(r), py(b)); }

    /** a control's fill: a dark well at rest, primary lit; its glow first */
    private int tone(Canvas c, int bit, float cx, float cy, float radius) {
        final float f = on(bit);
        if (f > 0.004f) {
            fill.setColor(Theme17.alpha(k[Theme17.PRIMARY], alpha * 0.22f * f));
            c.drawCircle(px(cx), py(cy), radius * 1.55f * s * size(bit), fill);
        }
        return ink(Theme17.blend(k[Theme17.SURFACE_CONTAINER_LOW], k[Theme17.PRIMARY], f));
    }

    private void pad(Canvas c) {
        final float line = Math.max(dp, 1.6f * s);
        stroke.setStrokeWidth(line);
        // behind the body: the triggers, then the shoulder buttons, and the back buttons under the bottom edge
        slab(c, L2, 30, 2, 76, 30, 9);
        slab(c, R2, 244, 2, 290, 30, 9);
        slab(c, L1, 14, 12, 94, 40, 11);
        slab(c, R1, 226, 12, 306, 40, 11);
        slab(c, M1, 40, 176, 84, 204, 8);
        slab(c, M2, 236, 176, 280, 204, 8);
        // the body and the bottom screen
        box(0, BODY_TOP, W, BODY_BOTTOM);
        fill.setColor(ink(k[Theme17.SURFACE_CONTAINER_HIGHEST]));
        c.drawRoundRect(rect, 28 * s, 28 * s, fill);
        stroke.setColor(ink(k[Theme17.OUTLINE]));
        c.drawRoundRect(rect, 28 * s, 28 * s, stroke);
        box(98, 42, 222, 150);
        fill.setColor(ink(k[Theme17.SURFACE_DIM]));
        c.drawRoundRect(rect, 7 * s, 7 * s, fill);
        stroke.setColor(ink(k[Theme17.OUTLINE_VARIANT]));
        c.drawRoundRect(rect, 7 * s, 7 * s, stroke);

        // the d-pad: a cross
        final float dz = size(DPAD);
        int col = tone(c, DPAD, CX[0], CY[0], 22);
        fill.setColor(col);
        stroke.setColor(ink(Theme17.blend(k[Theme17.OUTLINE], k[Theme17.PRIMARY], on(DPAD))));
        rect.set(px(CX[0]) - 7 * s * dz, py(CY[0]) - 21 * s * dz, px(CX[0]) + 7 * s * dz, py(CY[0]) + 21 * s * dz);
        c.drawRoundRect(rect, 3 * s, 3 * s, fill);
        c.drawRoundRect(rect, 3 * s, 3 * s, stroke);
        rect.set(px(CX[0]) - 21 * s * dz, py(CY[0]) - 7 * s * dz, px(CX[0]) + 21 * s * dz, py(CY[0]) + 7 * s * dz);
        c.drawRoundRect(rect, 3 * s, 3 * s, fill);
        c.drawRoundRect(rect, 3 * s, 3 * s, stroke);
        rect.set(px(CX[0]) - 7 * s * dz + line / 2, py(CY[0]) - 21 * s * dz + line / 2, px(CX[0]) + 7 * s * dz - line / 2, py(CY[0]) + 21 * s * dz - line / 2);
        c.drawRoundRect(rect, 3 * s, 3 * s, fill); // (the cross's middle: one shape, not two outlines crossing)

        stick(c, LSTICK, 1);
        stick(c, RSTICK, 2);
        for (int i = 0; i < 4; i++) round(c, A << i, 3 + i, 9.5f, FACE_NAME[i]);
        pill(c, SELECT, 11, 9, 4.5f);
        pill(c, START, 12, 9, 4.5f);
        round(c, HOME, 13, 6, null);
        pill(c, THOR, 14, 13, 5);
    }

    /** a button behind the body's edge: only its outer part shows */
    private void slab(Canvas c, int bit, float l, float t, float r, float b, float radius) {
        final int col = tone(c, bit, (l + r) / 2, t < 100 ? t + 8 : b - 8, 20);
        box(l, t, r, b);
        fill.setColor(col);
        c.drawRoundRect(rect, radius * s, radius * s, fill);
        stroke.setColor(ink(Theme17.blend(k[Theme17.OUTLINE], k[Theme17.PRIMARY], on(bit))));
        c.drawRoundRect(rect, radius * s, radius * s, stroke);
    }

    private void stick(Canvas c, int bit, int i) {
        final float cx = px(CX[i]), cy = py(CY[i]), z = size(bit), f = on(bit);
        fill.setColor(ink(k[Theme17.SURFACE_CONTAINER_LOW]));
        c.drawCircle(cx, cy, 19 * s, fill);
        stroke.setColor(ink(k[Theme17.OUTLINE]));
        c.drawCircle(cx, cy, 19 * s, stroke);
        if (f > 0.004f) {
            fill.setColor(Theme17.alpha(k[Theme17.PRIMARY], alpha * 0.22f * f));
            c.drawCircle(cx, cy, 27 * s * z, fill);
        }
        fill.setColor(ink(Theme17.blend(k[Theme17.SURFACE_CONTAINER], k[Theme17.PRIMARY], f)));
        c.drawCircle(cx, cy, 13 * s * z, fill);
        stroke.setColor(ink(Theme17.blend(k[Theme17.OUTLINE], k[Theme17.PRIMARY], f)));
        c.drawCircle(cx, cy, 13 * s * z, stroke);
    }

    private void round(Canvas c, int bit, int i, float radius, String name) {
        final float cx = px(CX[i]), cy = py(CY[i]), z = size(bit), f = on(bit);
        fill.setColor(tone(c, bit, CX[i], CY[i], radius));
        c.drawCircle(cx, cy, radius * s * z, fill);
        stroke.setColor(ink(Theme17.blend(k[Theme17.OUTLINE], k[Theme17.PRIMARY], f)));
        c.drawCircle(cx, cy, radius * s * z, stroke);
        if (name == null || radius * s < 7 * dp) return; // (too small to read: the shape alone)
        glyph.setTextSize(radius * s * 1.15f);
        glyph.setColor(ink(Theme17.blend(k[Theme17.ON_SURFACE_VARIANT], k[Theme17.ON_PRIMARY], f)));
        c.drawText(name, cx - glyph.measureText(name) / 2, cy + glyph.getTextSize() * 0.36f, glyph);
    }

    private void pill(Canvas c, int bit, int i, float hw, float hh) {
        final float z = size(bit), f = on(bit);
        final int col = tone(c, bit, CX[i], CY[i], hw);
        rect.set(px(CX[i]) - hw * s * z, py(CY[i]) - hh * s * z, px(CX[i]) + hw * s * z, py(CY[i]) + hh * s * z);
        fill.setColor(col);
        c.drawRoundRect(rect, hh * s * z, hh * s * z, fill);
        stroke.setColor(ink(Theme17.blend(k[Theme17.OUTLINE], k[Theme17.PRIMARY], f)));
        c.drawRoundRect(rect, hh * s * z, hh * s * z, stroke);
    }
}
