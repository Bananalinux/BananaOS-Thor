package org.hypnos.thormenu;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.os.SystemClock;
import android.view.View;

/**
 * The in-game strip (docs/gaming-lineage/hud.md): one thin pill at the right of its small window, with HudModel's
 * fields side by side: the frame rate in primary, the temperature, a small battery filled to its charge (primary
 * while charging, the error color when low) and its percent, the time. A dark scrim behind, so it reads over any game.
 * A field on its way (HudModel.reserved) keeps its place, empty, so the strip doesn't grow once per field.
 *
 * Motion (Theme17's springs, only around a change; at rest it asks for no frame): shown (fadeIn), the strip fades in;
 * going (fadeOut), it fades out and then its window is taken away; its width changes on a spring (standard spatial)
 * with the fields laid out from the right edge, so only the left edge moves, and a field that comes fades in (effects).
 * Otherwise Hud invalidates it when HudModel.format() says the text changed, at most once a second. onDraw allocates
 * nothing: the text is the model's char array, drawn and measured in place.
 */
public final class HudView extends View {
    /** the window's size and the pill's (dp): wide enough for the four fields at their longest */
    public static final float WINDOW_W = 288, WINDOW_H = 28, MARGIN = 8, PILL_H = 24, PAD = 10, GAP = 12;
    /** what a kept place is as wide as (a field's usual text: two digits) */
    private static final char[] PLACE_FPS = "60 FPS".toCharArray(), PLACE_TEMP = "40°C".toCharArray();

    private final HudModel m;
    private final float dp;
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), stroke = new Paint(Paint.ANTI_ALIAS_FLAG),
        text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF r = new RectF();
    private int scrim, ink, accent, error;
    // motion (uptime ms; -1: none): the strip's fade in and out, its width's spring, each field's fade in
    private long inAt = -1, outAt = -1, widthAt = -1;
    private float width = -1, widthFrom, widthTo, widthV;
    private final long[] fieldAt = new long[HudModel.FIELDS];
    private final boolean[] had = new boolean[HudModel.FIELDS];
    private Runnable gone;
    private boolean moving;

    public HudView(Context c, HudModel model, Theme17 theme, float density) {
        super(c);
        m = model;
        dp = density;
        // (dp, not sp: the strip is one size whatever the font scale, so it never grows over the game)
        text.setTextSize(Theme17.LABEL_MEDIUM * dp);
        text.setTypeface(Typeface.create(Theme17.FAMILY_MEDIUM, Typeface.NORMAL));
        stroke.setStyle(Paint.Style.STROKE);
        stroke.setStrokeWidth(Math.max(1f, 1.2f * dp));
        for (int i = 0; i < HudModel.FIELDS; i++) fieldAt[i] = -1;
        setTheme(theme);
    }

    public void setTheme(Theme17 t) {
        scrim = Theme17.alpha(t.c[Theme17.SURFACE_CONTAINER_LOWEST], 0.78f);
        ink = t.c[Theme17.ON_SURFACE];
        accent = t.c[Theme17.PRIMARY];
        error = t.c[Theme17.ERROR];
    }

    /** the window was just added: the strip fades in from its first frame */
    public void fadeIn() { inAt = -2; invalidate(); }

    /** the strip goes: it fades out, then done runs (the window is taken away); at once with animations off */
    public void fadeOut(Runnable done) {
        if (outAt != -1) return;
        gone = done;
        outAt = SystemClock.uptimeMillis();
        invalidate();
    }

    /** the battery glyph's width with its gap to the percent */
    private float batteryW() { return 17 * dp; }

    private float fieldW(int i) {
        if (m.len[i] > 0) return text.measureText(m.text, m.start[i], m.len[i]) + (i == HudModel.BATTERY ? batteryW() : 0);
        if (!m.reserved[i]) return 0;
        return i == HudModel.FPS ? text.measureText(PLACE_FPS, 0, PLACE_FPS.length) : text.measureText(PLACE_TEMP, 0, PLACE_TEMP.length);
    }

    private static float since(long start, long now) {
        final float s = ValueAnimator.getDurationScale();
        if (start < 0 || s <= 0) return Float.MAX_VALUE;
        return (now - start) / s;
    }

    private float spring(Theme17.Spring s, float t) {
        if (!s.settled(t)) moving = true;
        return s.value(t);
    }

    @Override
    protected void onDraw(Canvas c) {
        final long now = SystemClock.uptimeMillis();
        moving = false;
        if (inAt == -2) inAt = now;
        float alpha = inAt >= 0 ? spring(Theme17.EFFECTS_DEFAULT, since(inAt, now)) : 1;
        if (outAt >= 0) {
            final float t = since(outAt, now);
            alpha *= 1 - spring(Theme17.EFFECTS_DEFAULT, t);
            if (Theme17.EFFECTS_DEFAULT.settled(t)) {
                if (gone != null) { Runnable g = gone; gone = null; post(g); }
                return;
            }
        }
        int shown = m.fields();
        if (shown == 0) { if (moving) postInvalidateOnAnimation(); return; }
        // the pill's width: the fields, the gaps between them; springing to a new width from where it is drawn
        float w = 2 * PAD * dp + (shown - 1) * GAP * dp;
        for (int i = 0; i < HudModel.FIELDS; i++) {
            w += fieldW(i);
            final boolean has = m.len[i] > 0;
            if (has && !had[i]) fieldAt[i] = width < 0 ? -1 : now; // (a field that comes later fades in)
            had[i] = has;
        }
        if (width < 0) { width = widthTo = w; }
        else if (w != widthTo) {
            // (from its width now, at the speed it grows or shrinks: a change mid-spring doesn't pause it)
            widthV = widthAt < 0 ? 0 : Theme17.STANDARD_SPATIAL_DEFAULT.speed(since(widthAt, now), widthFrom, widthTo, widthV);
            widthFrom = width; widthTo = w; widthAt = now;
        }
        final float wt = since(widthAt, now);
        width = widthAt < 0 ? widthTo
            : widthFrom + (widthTo - widthFrom) * spring(Theme17.STANDARD_SPATIAL_DEFAULT, wt) + widthV * Theme17.STANDARD_SPATIAL_DEFAULT.kick(wt);
        final float right = getWidth(), top = (getHeight() - PILL_H * dp) / 2, bottom = top + PILL_H * dp;
        final float left = Math.max(0, right - width);
        r.set(left, top, right, bottom);
        fill.setColor(Theme17.alpha(scrim, ((scrim >>> 24) / 255f) * alpha));
        c.drawRoundRect(r, PILL_H * dp / 2, PILL_H * dp / 2, fill);
        // the fields from the right edge leftwards (the time stays put; a field coming at the left fades in)
        float x = right - PAD * dp;
        final float base = top + PILL_H * dp / 2 + 4.2f * dp, cy = top + PILL_H * dp / 2;
        for (int i = HudModel.FIELDS - 1; i >= 0; i--) {
            final float fw = fieldW(i);
            if (fw == 0) continue;
            x -= fw;
            if (m.len[i] > 0 && x >= left) {
                final float a = alpha * (fieldAt[i] < 0 ? 1 : spring(Theme17.EFFECTS_DEFAULT, since(fieldAt[i], now)));
                drawField(c, i, x, base, cy, a);
            }
            x -= GAP * dp;
        }
        if (moving) postInvalidateOnAnimation();
    }

    private void drawField(Canvas c, int i, float x, float base, float cy, float a) {
        int color = i == HudModel.FPS ? accent : i == HudModel.BATTERY && m.low ? error : ink;
        if (i == HudModel.BATTERY) {
            // the battery: a body, its tip, the charge inside (in primary while charging)
            if (m.charging && !m.low) color = accent;
            float bw = 12 * dp, bh = 7 * dp;
            stroke.setColor(Theme17.alpha(color, a));
            r.set(x, cy - bh / 2, x + bw, cy + bh / 2);
            c.drawRoundRect(r, 1.5f * dp, 1.5f * dp, stroke);
            fill.setColor(Theme17.alpha(color, a));
            c.drawRect(x + bw + 0.6f * dp, cy - 1.5f * dp, x + bw + 1.8f * dp, cy + 1.5f * dp, fill);
            float in = 1.8f * dp;
            c.drawRect(x + in, cy - bh / 2 + in, x + in + (bw - 2 * in) * m.batteryPercent() / 100f, cy + bh / 2 - in, fill);
            color = m.low ? error : ink;
            x += batteryW();
        }
        text.setColor(Theme17.alpha(color, a));
        c.drawText(m.text, m.start[i], m.len[i], x, base, text);
    }
}
