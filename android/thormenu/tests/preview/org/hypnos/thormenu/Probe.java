package org.hypnos.thormenu;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;

/**
 * A canvas that draws nothing and notes what a frame of MenuView drew that the motion checks look at: the focus
 * outline (its opacity and rectangle), the words drawn and how opaque, where a given label is, the sliders' stop dots.
 * (No transforms are tracked: the checks run once the entrance's rise and scale are at rest.)
 */
final class Probe extends Canvas {
    final int primary;
    final float ring, dot;
    /** the focus outline this frame: its opacity (0..255, -1 none) and its rectangle */
    int ringAlpha = -1;
    final RectF ringRect = new RectF();
    /** words drawn with an opacity of at least a sixth, between y0 and y1 */
    int words;
    float y0, y1 = Float.MAX_VALUE;
    /** the baseline of `watch` this frame (NaN: not drawn) */
    String watch = "";
    float watchY = Float.NaN, watchX = Float.NaN;
    /** the highest opacity `watch` was drawn at this frame (-1: not drawn) */
    int watchAlpha = -1;
    /** an ellipsis was drawn (a sentence cut at a word), and the right end of the widest words drawn from x0 */
    boolean ellipsis;
    float x0 = -1, wordsRight;
    /** the stop dots (2 dp circles in primary) drawn: their x, in order */
    final float[] dots = new float[16];
    int nDots;

    Probe(int primary, float dp) {
        super(null);
        this.primary = primary & 0xFFFFFF;
        ring = Theme17.FOCUS_OUTLINE * dp;
        dot = 2 * dp;
    }

    /** the first slider handle drawn this frame (a 4 dp by 36 dp bar in primary): its middle's x (NaN: none) */
    float handleX = Float.NaN;

    @Override public void drawRoundRect(RectF r, float rx, float ry, Paint p) {
        super.drawRoundRect(r, rx, ry, p);
        if (p.getStyle() == Paint.Style.FILL && (p.getColor() & 0xFFFFFF) == primary && Float.isNaN(handleX)
                && Math.abs(r.right - r.left - dot * 2) < 0.01f && Math.abs(r.bottom - r.top - dot * 18) < 0.01f)
            handleX = (r.left + r.right) / 2;
        if (p.getStyle() == Paint.Style.STROKE && p.getStrokeWidth() == ring && (p.getColor() & 0xFFFFFF) == primary) {
            ringAlpha = Math.max(ringAlpha, p.getColor() >>> 24);
            ringRect.set(r.left, r.top, r.right, r.bottom);
        }
    }

    @Override public void drawText(String s, float x, float y, Paint p) {
        super.drawText(s, x, y, p);
        if ((p.getColor() >>> 24) >= 42 && y >= y0 && y <= y1) words++;
        if (s.equals(watch)) { watchY = y; watchX = x; watchAlpha = Math.max(watchAlpha, p.getColor() >>> 24); }
        if (s.equals("\u2026")) ellipsis = true;
        if (x == x0) wordsRight = Math.max(wordsRight, x + p.measureText(s));
    }

    @Override public void drawCircle(float cx, float cy, float rad, Paint p) {
        super.drawCircle(cx, cy, rad, p);
        if (rad == dot && (p.getColor() & 0xFFFFFF) == primary && nDots < dots.length) dots[nDots++] = cx;
    }

    /** a frame of v at the clock's now, noted */
    Probe frame(MenuView v) {
        ringAlpha = -1; words = 0; watchY = Float.NaN; watchX = Float.NaN; handleX = Float.NaN; nDots = 0; ellipsis = false; wordsRight = 0; watchAlpha = -1;
        v.hostDraw(this);
        return this;
    }
}
