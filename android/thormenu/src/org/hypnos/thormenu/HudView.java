package org.hypnos.thormenu;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.view.View;

/**
 * The in-game strip (docs/gaming-lineage/hud.md): one thin pill at the right of its small window, with HudModel's
 * fields side by side: the frame rate in primary, the temperature, a small battery filled to its charge (primary
 * while charging, the error color when low) and its percent, the time. A dark scrim behind, so it reads over any game.
 *
 * It never animates and never asks for a frame: Hud invalidates it when HudModel.format() says the text changed, at
 * most once a second. onDraw allocates nothing: the text is the model's char array, drawn and measured in place.
 */
public final class HudView extends View {
    /** the window's size and the pill's (dp): wide enough for the four fields at their longest */
    public static final float WINDOW_W = 288, WINDOW_H = 28, MARGIN = 8, PILL_H = 24, PAD = 10, GAP = 12;

    private final HudModel m;
    private final float dp;
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), stroke = new Paint(Paint.ANTI_ALIAS_FLAG),
        text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF r = new RectF();
    private int scrim, ink, accent, error;

    public HudView(Context c, HudModel model, Theme17 theme, float density) {
        super(c);
        m = model;
        dp = density;
        // (dp, not sp: the strip is one size whatever the font scale, so it never grows over the game)
        text.setTextSize(Theme17.LABEL_MEDIUM * dp);
        text.setTypeface(Typeface.create(Theme17.FAMILY_MEDIUM, Typeface.NORMAL));
        stroke.setStyle(Paint.Style.STROKE);
        stroke.setStrokeWidth(Math.max(1f, 1.2f * dp));
        setTheme(theme);
    }

    public void setTheme(Theme17 t) {
        scrim = Theme17.alpha(t.c[Theme17.SURFACE_CONTAINER_LOWEST], 0.78f);
        ink = t.c[Theme17.ON_SURFACE];
        accent = t.c[Theme17.PRIMARY];
        error = t.c[Theme17.ERROR];
    }

    /** the battery glyph's width with its gap to the percent */
    private float batteryW() { return 17 * dp; }

    @Override
    protected void onDraw(Canvas c) {
        int shown = m.fields();
        if (shown == 0) return;
        // the pill's width: the fields, the gaps between them, the battery's glyph
        float w = 2 * PAD * dp + (shown - 1) * GAP * dp;
        for (int i = 0; i < HudModel.FIELDS; i++) if (m.len[i] > 0) w += text.measureText(m.text, m.start[i], m.len[i]);
        if (m.len[HudModel.BATTERY] > 0) w += batteryW();
        float right = getWidth(), top = (getHeight() - PILL_H * dp) / 2, bottom = top + PILL_H * dp, left = Math.max(0, right - w);
        r.set(left, top, right, bottom);
        fill.setColor(scrim);
        c.drawRoundRect(r, PILL_H * dp / 2, PILL_H * dp / 2, fill);
        float x = left + PAD * dp, base = top + PILL_H * dp / 2 + 4.2f * dp, cy = top + PILL_H * dp / 2;
        for (int i = 0; i < HudModel.FIELDS; i++) {
            if (m.len[i] == 0) continue;
            int color = i == HudModel.FPS ? accent : i == HudModel.BATTERY && m.low ? error : ink;
            if (i == HudModel.BATTERY) {
                // the battery: a body, its tip, the charge inside (in primary while charging)
                if (m.charging && !m.low) color = accent;
                float bw = 12 * dp, bh = 7 * dp;
                stroke.setColor(color);
                r.set(x, cy - bh / 2, x + bw, cy + bh / 2);
                c.drawRoundRect(r, 1.5f * dp, 1.5f * dp, stroke);
                fill.setColor(color);
                c.drawRect(x + bw + 0.6f * dp, cy - 1.5f * dp, x + bw + 1.8f * dp, cy + 1.5f * dp, fill);
                float in = 1.8f * dp;
                c.drawRect(x + in, cy - bh / 2 + in, x + in + (bw - 2 * in) * m.batteryPercent() / 100f, cy + bh / 2 - in, fill);
                color = m.low ? error : ink;
                x += batteryW();
            }
            text.setColor(color);
            c.drawText(m.text, m.start[i], m.len[i], x, base, text);
            x += text.measureText(m.text, m.start[i], m.len[i]) + GAP * dp;
        }
    }
}
