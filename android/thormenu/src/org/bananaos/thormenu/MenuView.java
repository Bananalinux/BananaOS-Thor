package org.bananaos.thormenu;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.os.SystemClock;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;

import java.util.List;

/**
 * The menu, drawn by one view in the launcher's Material 3 (Android 17) style, with Theme17's tokens:
 *   - the header: the tabs (Mode, Task, Settings) as a segmented button whose selection slides; the game's name; the
 *     statistics in a chip;
 *   - the current tab's rows in a 28 dp surface container, each row a tonal card (16 dp) with a Material 3 slider,
 *     switch, choice or action;
 *   - the bar: four full-pill buttons (Return to game, Home, Screenshot, Close game).
 * Gamepad focus is one highlight that moves between rows and buttons on a spring: the focused item grows to 1.06,
 * its card morphs from 16 to 28 dp, it fills with secondaryContainer (a color fade) and gets a 3 dp primary outline
 * 3 dp outside it. Open, close and tab changes are springs too.
 *
 * Frame pacing: one view and a canvas (nothing to inflate or lay out); onDraw allocates nothing (strings are made
 * when values change; Paint, RectF, Path and the radii are fields; springs are closed-form, Theme17.Spring). It
 * invalidates per frame only while a spring is moving. Input never waits on an animation: keys act on the model at
 * once, and the first frame already shows the menu (opening starts half-way, not from nothing).
 *
 * The pad: up and down move through the rows and on to the bar; left and right change a row (or move along the
 * bar); A changes a choice or a switch, or runs an action; B closes (back to the game); L1 and R1 change the tab.
 * The sticks and the d-pad's hat arrive as d-pad keys (ViewRootImpl turns joystick motion into them). Touch: tap a
 * tab, a row (a choice moves on) or a button; drag a slider.
 */
final class MenuView extends View {
    interface Callbacks {
        void changed(Row r);     // a row's value changed: apply it
        void action(Row r);      // an action row was pressed
        void footer(int i);      // a bar button
        void tab(int i);         // the tab changed (the switcher reloads)
        void close();            // B, back to the game
    }

    static final String[] FOOTER = { "Return to game", "Home", "Screenshot", "Close game" };

    private final Callbacks cb;
    private final float dp, sp;
    private Theme17 theme;
    private String[] tabs = new String[0];
    private List<Row>[] rows;
    private int tab, sel;           // sel: a row index, or rows.size() + i for bar button i
    private float scroll;
    private String stats = "", title = "";
    private Drawable[] icons;       // per row of the current tab, or null

    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint label = new Paint(Paint.ANTI_ALIAS_FLAG), value = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint tabP = new Paint(Paint.ANTI_ALIAS_FLAG), titleP = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF rect = new RectF();
    private final Path path = new Path(), box = new Path();
    private final float[] radii = new float[8];

    // layout (px)
    private final float pad, tabTop, tabH, segW, chipTop, chipH, headerH, footerH, btnH, rowH, gap, inset, trackH;

    // motion (uptime ms): open/close, tab change, focus (where the highlight came from, and when)
    private long openAt, closeAt = -1, tabAt = -1, focusAt = -1;
    private Runnable onClosed;
    private int tabFrom;
    private final RectF hl = new RectF(), hlFrom = new RectF();
    private float hlRadius, hlFromRadius;
    private boolean hlValid;

    MenuView(Context c, Callbacks cb, Theme17 theme) {
        super(c);
        this.cb = cb;
        this.theme = theme;
        dp = c.getResources().getDisplayMetrics().density;
        sp = dp * c.getResources().getConfiguration().fontScale;
        pad = 16 * dp;
        tabTop = 12 * dp; tabH = 44 * dp; segW = 104 * dp;
        chipTop = 64 * dp; chipH = 28 * dp; headerH = 100 * dp;
        btnH = 44 * dp; footerH = btnH + 22 * dp;
        rowH = 52 * dp; gap = 4 * dp; inset = 8 * dp; trackH = 16 * dp;
        Typeface medium = Typeface.create(Theme17.FAMILY_MEDIUM, Typeface.NORMAL);
        fill.setStyle(Paint.Style.FILL);
        stroke.setStyle(Paint.Style.STROKE);
        label.setTextSize(Theme17.BODY_LARGE * sp); label.setTypeface(Typeface.DEFAULT);
        value.setTextSize(Theme17.LABEL_LARGE * sp); value.setTypeface(medium);
        tabP.setTextSize(Theme17.LABEL_LARGE * sp); tabP.setTypeface(medium);
        titleP.setTextSize(Theme17.TITLE_MEDIUM * sp); titleP.setTypeface(medium);
        openAt = SystemClock.uptimeMillis();
        setFocusable(true);
        setFocusableInTouchMode(true);
    }

    void setTheme(Theme17 t) { theme = t; invalidate(); }

    void setModel(String[] tabs, List<Row>[] rows) {
        this.tabs = tabs;
        this.rows = rows;
        if (tab >= tabs.length) tab = 0;
        clampSel();
        invalidate();
    }

    void setTab(int t) {
        if (t != tab && hlValid) { tabFrom = tab; tabAt = SystemClock.uptimeMillis(); } else tabFrom = t;
        tab = t; sel = 0; scroll = 0; icons = null; focusMoved();
        invalidate();
    }
    int tab() { return tab; }
    void setStats(String s) { stats = s; invalidate(); }
    void setTitle(String s) { title = s == null ? "" : s; invalidate(); }
    void setIcons(Drawable[] d) { icons = d; invalidate(); }
    void reset() { sel = 0; scroll = 0; }

    /** close on a spring, then run done (the host takes the window away); keys are no longer ours meanwhile */
    void animateOut(Runnable done) {
        if (closeAt >= 0) return;
        onClosed = done;
        closeAt = SystemClock.uptimeMillis();
        invalidate();
    }

    boolean closing() { return closeAt >= 0; }

    private List<Row> cur() { return rows[tab]; }
    private int nRows() { return rows == null ? 0 : cur().size(); }
    private void clampSel() { sel = Math.max(0, Math.min(sel, nRows() + FOOTER.length - 1)); }

    /** the focus moved: the highlight springs from where it is drawn now */
    private void focusMoved() {
        if (hlValid) { hlFrom.set(hl.left, hl.top, hl.right, hl.bottom); hlFromRadius = hlRadius; }
        focusAt = SystemClock.uptimeMillis();
    }

    /** ms since start, in animator time (the developer option's duration scale; 0: animations off, at the end) */
    private static float since(long start, long now) {
        float s = ValueAnimator.getDurationScale();
        if (start < 0 || s <= 0) return Float.MAX_VALUE;
        return (now - start) / s;
    }

    // ---- geometry ---------------------------------------------------------------------------------------------------
    private float boxTop() { return headerH; }
    private float boxBottom() { return getHeight() - footerH; }
    private float rowTop(int i) { return boxTop() + inset + i * (rowH + gap) - scroll; }
    private float rowLeft() { return pad + inset; }
    private float rowRight() { return getWidth() - pad - inset; }
    private float btnW() { return (getWidth() - pad * (FOOTER.length + 1)) / FOOTER.length; }
    private float btnLeft(int i) { return pad + i * (btnW() + pad); }
    private float btnTop() { return getHeight() - footerH + 10 * dp; }
    private float tabLeft(float i) { return pad + i * segW; }
    /** where a slider's track starts: past the longest label ("Bottom screen brightness") on a 620 dp panel */
    private static float trackLeft(int w) { return w * 0.5f; }

    /** the focused item's rest rectangle and corner, into rect; returns the corner */
    private float focusRect() {
        final int n = nRows();
        if (sel < n) {
            float y = rowTop(sel);
            rect.set(rowLeft(), y, rowRight(), y + rowH);
            return Theme17.CARD_REST * dp;
        }
        float x = btnLeft(sel - n), y = btnTop();
        rect.set(x, y, x + btnW(), y + btnH);
        return btnH / 2;
    }

    // ---- drawing ------------------------------------------------------------------------------------------------------
    @Override
    protected void onDraw(Canvas c) {
        final int[] k = theme.c;
        final int w = getWidth(), h = getHeight();
        final long now = SystemClock.uptimeMillis();
        boolean moving = false;

        // open / close: the panel slides up on spatial default and fades in on effects fast (both from half-way, so
        // the first frame shows the menu); closing: down and out on spatial fast
        float slide, fade;
        if (closeAt >= 0) {
            float t = since(closeAt, now);
            slide = Theme17.SPATIAL_FAST.value(t);
            fade = 1 - Theme17.EFFECTS_FAST.value(t);
            if (Theme17.SPATIAL_FAST.settled(t) && Theme17.EFFECTS_FAST.settled(t)) {
                if (onClosed != null) { Runnable r = onClosed; onClosed = null; post(r); }
            } else moving = true;
        } else {
            float t = since(openAt, now);
            slide = 1 - Theme17.SPATIAL_DEFAULT.value(t);
            fade = 0.5f + 0.5f * Theme17.EFFECTS_FAST.value(t);
            moving |= !Theme17.SPATIAL_DEFAULT.settled(t) || !Theme17.EFFECTS_FAST.settled(t);
        }
        fill.setColor(Theme17.alpha(k[Theme17.SURFACE_DIM], 0.96f * fade));
        c.drawRect(0, 0, w, h, fill);
        if (rows == null) return;
        c.save();
        c.translate(0, slide * 24 * dp);

        // header: the segmented tabs (the selection slides on spatial default), the game, the statistics chip
        final float tt = since(tabAt, now);
        final float tp = Theme17.SPATIAL_DEFAULT.value(tt);
        moving |= !Theme17.SPATIAL_DEFAULT.settled(tt);
        final float segX = tabLeft(tabFrom + (tab - tabFrom) * tp);
        rect.set(segX + 4 * dp, tabTop + 4 * dp, segX + segW - 4 * dp, tabTop + tabH - 4 * dp);
        fill.setColor(k[Theme17.SECONDARY_CONTAINER]);
        c.drawRoundRect(rect, rect.height() / 2, rect.height() / 2, fill);
        rect.set(tabLeft(0), tabTop, tabLeft(tabs.length), tabTop + tabH);
        stroke.setColor(k[Theme17.OUTLINE]);
        stroke.setStrokeWidth(dp);
        c.drawRoundRect(rect, tabH / 2, tabH / 2, stroke);
        for (int i = 0; i < tabs.length; i++) {
            if (i > 0) { stroke.setColor(k[Theme17.OUTLINE_VARIANT]); c.drawLine(tabLeft(i), tabTop + 10 * dp, tabLeft(i), tabTop + tabH - 10 * dp, stroke); }
            float near = 1 - Math.min(1f, Math.abs(tabFrom + (tab - tabFrom) * tp - i));
            tabP.setColor(Theme17.blend(k[Theme17.ON_SURFACE], k[Theme17.ON_SECONDARY_CONTAINER], near));
            c.drawText(tabs[i], tabLeft(i) + (segW - tabP.measureText(tabs[i])) / 2, tabTop + tabH / 2 + tabP.getTextSize() / 3, tabP);
        }
        titleP.setColor(k[Theme17.ON_SURFACE]);
        final float titleX = Math.max(tabLeft(tabs.length) + pad, w - pad - titleP.measureText(title));
        c.save();
        c.clipRect(tabLeft(tabs.length) + pad, 0, w - pad, headerH);
        c.drawText(title, titleX, tabTop + tabH / 2 + titleP.getTextSize() / 3, titleP);
        c.restore();
        if (!stats.isEmpty()) {
            float cw = Math.min(w - 2 * pad, value.measureText(stats) + 24 * dp);
            rect.set(pad, chipTop, pad + cw, chipTop + chipH);
            fill.setColor(k[Theme17.SURFACE_CONTAINER_HIGH]);
            c.drawRoundRect(rect, chipH / 2, chipH / 2, fill);
            value.setColor(k[Theme17.ON_SURFACE_VARIANT]);
            c.save();
            c.clipRect(rect.left, rect.top, rect.right - 12 * dp, rect.bottom);
            c.drawText(stats, pad + 12 * dp, chipTop + chipH / 2 + value.getTextSize() / 3, value);
            c.restore();
        }

        // the rows' container (28 dp), and the page slid in sideways on a tab change
        final float top = boxTop(), bottom = boxBottom();
        rect.set(pad, top, w - pad, bottom);
        fill.setColor(k[Theme17.SURFACE_CONTAINER]);
        c.drawRoundRect(rect, Theme17.CONTAINER * dp, Theme17.CONTAINER * dp, fill);
        // (rows scrolled part-way out are cut by the container's own rounded shape)
        corners(Theme17.CONTAINER * dp, Theme17.CONTAINER * dp, Theme17.CONTAINER * dp, Theme17.CONTAINER * dp);
        box.reset();
        box.addRoundRect(rect, radii, Path.Direction.CW);

        // the focus highlight: from where it was to the focused item, on spatial fast; its fill a color fade
        final float rest = focusRect();
        final float ft = since(focusAt, now);
        final float fp = hlValid ? Theme17.SPATIAL_FAST.value(ft) : 1;
        final float fe = Theme17.EFFECTS_DEFAULT.value(ft);
        moving |= !Theme17.SPATIAL_FAST.settled(ft) || !Theme17.EFFECTS_DEFAULT.settled(ft);
        final boolean onRow = sel < nRows();
        final float morph = onRow ? Theme17.CARD_FOCUSED * dp - rest : 0; // (a pill stays a pill)
        final float cx = (rect.left + rect.right) / 2, cy = (rect.top + rect.bottom) / 2;
        final float hw = (rect.right - rect.left) / 2 * Theme17.FOCUS_SCALE, hh = (rect.bottom - rect.top) / 2 * Theme17.FOCUS_SCALE;
        final float toRadius = (rest + morph) * (onRow ? 1 : Theme17.FOCUS_SCALE);
        if (hlValid && fp < 1) {
            hl.set(lerp(hlFrom.left, cx - hw, fp), lerp(hlFrom.top, cy - hh, fp), lerp(hlFrom.right, cx + hw, fp), lerp(hlFrom.bottom, cy + hh, fp));
            hlRadius = lerp(hlFromRadius, toRadius, fp);
        } else {
            hl.set(cx - hw, cy - hh, cx + hw, cy + hh);
            hlRadius = toRadius;
        }
        hlValid = true;

        final float pageX = tt < Float.MAX_VALUE ? (1 - tp) * (tab > tabFrom ? 40 : -40) * dp : 0;
        c.save();
        c.clipPath(box);
        c.translate(pageX, 0);
        final List<Row> rs = cur();
        for (int i = 0; i < rs.size(); i++) {
            float y = rowTop(i);
            if (y + rowH < top || y > bottom) continue;
            rect.set(rowLeft(), y, rowRight(), y + rowH);
            fill.setColor(k[Theme17.SURFACE_CONTAINER_HIGH]);
            c.drawRoundRect(rect, Theme17.CARD_REST * dp, Theme17.CARD_REST * dp, fill);
        }
        c.restore();
        if (onRow) drawHighlight(c, k, fe);
        c.save();
        c.clipPath(box);
        c.translate(pageX, 0);
        for (int i = 0; i < rs.size(); i++) {
            float y = rowTop(i);
            if (y + rowH < top || y > bottom) continue;
            drawRow(c, k, rs.get(i), i, y, w, i == sel ? fe : 0);
        }
        c.restore();

        // the bar: full pills; Return to game filled (primary), the rest tonal
        for (int i = 0; i < FOOTER.length; i++) {
            rect.set(btnLeft(i), btnTop(), btnLeft(i) + btnW(), btnTop() + btnH);
            fill.setColor(k[i == 0 ? Theme17.PRIMARY : Theme17.SURFACE_CONTAINER_HIGH]);
            c.drawRoundRect(rect, btnH / 2, btnH / 2, fill);
        }
        if (!onRow) drawHighlight(c, k, fe);
        for (int i = 0; i < FOOTER.length; i++) {
            float f = sel == rs.size() + i ? fe : 0;
            tabP.setColor(Theme17.blend(k[i == 0 ? Theme17.ON_PRIMARY : Theme17.ON_SURFACE], k[Theme17.ON_SECONDARY_CONTAINER], f));
            c.drawText(FOOTER[i], btnLeft(i) + (btnW() - tabP.measureText(FOOTER[i])) / 2, btnTop() + btnH / 2 + tabP.getTextSize() / 3, tabP);
        }
        c.restore();
        if (moving) postInvalidateOnAnimation();
    }

    private void drawHighlight(Canvas c, int[] k, float fe) {
        fill.setColor(Theme17.alpha(k[Theme17.SECONDARY_CONTAINER], fe));
        c.drawRoundRect(hl, hlRadius, hlRadius, fill);
        final float off = (Theme17.FOCUS_GAP + Theme17.FOCUS_OUTLINE / 2) * dp;
        rect.set(hl.left - off, hl.top - off, hl.right + off, hl.bottom + off);
        stroke.setColor(Theme17.alpha(k[Theme17.PRIMARY], fe));
        stroke.setStrokeWidth(Theme17.FOCUS_OUTLINE * dp);
        c.drawRoundRect(rect, hlRadius + off, hlRadius + off, stroke);
    }

    /** a row's content (its card is drawn already); f: how focused (the text's color fade) */
    private void drawRow(Canvas c, int[] k, Row r, int i, float y, int w, float f) {
        final float cy = y + rowH / 2;
        final float alpha = r.enabled ? 1f : 0.38f;
        final int on = Theme17.blend(k[Theme17.ON_SURFACE], k[Theme17.ON_SECONDARY_CONTAINER], f);
        final int onVar = Theme17.blend(k[Theme17.ON_SURFACE_VARIANT], k[Theme17.ON_SECONDARY_CONTAINER], f);
        float lx = rowLeft() + 16 * dp;
        Drawable icon = icons != null && i < icons.length ? icons[i] : null;
        if (icon != null) {
            int s = (int) (36 * dp);
            icon.setBounds((int) lx, (int) (cy - s / 2f), (int) lx + s, (int) (cy - s / 2f) + s);
            icon.draw(c);
            lx += s + 16 * dp;
        }
        final float by = cy + label.getTextSize() / 3;
        label.setColor(Theme17.alpha(on, alpha));
        c.drawText(r.label, lx, by, label);
        if (!r.hint.isEmpty()) { // (the profiled game)
            value.setColor(Theme17.alpha(onVar, alpha));
            c.drawText(r.hint, lx + label.measureText(r.label) + 12 * dp, by, value);
        }
        final float right = rowRight() - 16 * dp;
        if (r.kind == Row.TOGGLE && r.enabled) {
            // the Material 3 switch: 52x32 track; on: primary with a 24 dp onPrimary thumb; off: an outlined
            // surfaceContainerHighest track with a 16 dp outline thumb
            rect.set(right - 52 * dp, cy - 16 * dp, right, cy + 16 * dp);
            fill.setColor(k[r.on ? Theme17.PRIMARY : Theme17.SURFACE_CONTAINER_HIGHEST]);
            c.drawRoundRect(rect, 16 * dp, 16 * dp, fill);
            if (!r.on) {
                stroke.setColor(k[Theme17.OUTLINE]);
                stroke.setStrokeWidth(2 * dp);
                rect.set(rect.left + dp, rect.top + dp, rect.right - dp, rect.bottom - dp);
                c.drawRoundRect(rect, 15 * dp, 15 * dp, stroke);
            }
            fill.setColor(k[r.on ? Theme17.ON_PRIMARY : Theme17.OUTLINE]);
            c.drawCircle(r.on ? right - 16 * dp : right - 36 * dp, cy, (r.on ? 12 : 8) * dp, fill);
            return;
        }
        final float vw = value.measureText(r.valueText);
        value.setColor(Theme17.alpha(onVar, alpha));
        c.drawText(r.valueText, right - vw, cy + value.getTextSize() / 3, value);
        if (r.kind == Row.SLIDER) drawSlider(c, k, r.value, trackLeft(w), right - vw - 16 * dp, cy, alpha, f);
    }

    /**
     * The Material 3 (Expressive) slider: a 16 dp track; the active part primary, the rest secondaryContainer, each
     * rounded on its outer end (8 dp) and nearly square by the handle (2 dp), 6 dp gaps around a 4 dp handle; a stop
     * dot at the end. f: how focused the row is.
     */
    private void drawSlider(Canvas c, int[] k, float v, float x0, float x1, float cy, float alpha, float f) {
        final float half = trackH / 2, g = 6 * dp, hw = 2 * dp;
        final float hx = v < 0 ? x0 : x0 + (x1 - x0) * Math.max(0f, Math.min(1f, v));
        if (v >= 0 && hx - g > x0) {
            rect.set(x0, cy - half, hx - g, cy + half);
            corners(half, 2 * dp, 2 * dp, half);
            fill.setColor(Theme17.alpha(k[Theme17.PRIMARY], alpha));
            drawCorners(c);
        }
        float ix0 = v < 0 ? x0 : hx + g;
        if (ix0 < x1) {
            rect.set(ix0, cy - half, x1, cy + half);
            corners(v < 0 ? half : 2 * dp, half, half, v < 0 ? half : 2 * dp);
            // (on a focused row, itself secondaryContainer, the inactive part darkens to stay visible)
            fill.setColor(Theme17.alpha(Theme17.blend(k[Theme17.SECONDARY_CONTAINER], k[Theme17.SURFACE_CONTAINER_HIGHEST], f), alpha));
            drawCorners(c);
            fill.setColor(Theme17.alpha(k[Theme17.PRIMARY], alpha));
            c.drawCircle(x1 - half, cy, 2 * dp, fill);
        }
        if (v >= 0) {
            rect.set(hx - hw, cy - 18 * dp, hx + hw, cy + 18 * dp);
            fill.setColor(Theme17.alpha(k[Theme17.PRIMARY], alpha));
            c.drawRoundRect(rect, hw, hw, fill);
        }
    }

    /** the radii of rect's corners: top-left, top-right, bottom-right, bottom-left */
    private void corners(float tl, float tr, float br, float bl) {
        radii[0] = radii[1] = tl; radii[2] = radii[3] = tr; radii[4] = radii[5] = br; radii[6] = radii[7] = bl;
    }

    private void drawCorners(Canvas c) {
        path.reset();
        path.addRoundRect(rect, radii, Path.Direction.CW);
        c.drawPath(path, fill);
    }

    private static float lerp(float a, float b, float f) { return a + (b - a) * f; }

    private void keepVisible() {
        if (sel >= nRows()) return;
        float area = boxBottom() - boxTop() - 2 * inset;
        float y = sel * (rowH + gap);
        if (y < scroll) scroll = y;
        else if (y + rowH > scroll + area) scroll = y + rowH - area;
    }

    // ---- the pad ----------------------------------------------------------------------------------------------------
    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (rows == null || closing()) return super.dispatchKeyEvent(e);
        final int code = e.getKeyCode();
        if (e.getAction() == KeyEvent.ACTION_UP) {
            return isOurs(code) || super.dispatchKeyEvent(e);
        }
        final int n = nRows();
        final int was = sel;
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_UP:
                if (sel >= n) sel = Math.max(0, n - 1); else if (sel > 0) sel--;
                break;
            case KeyEvent.KEYCODE_DPAD_DOWN:
                if (sel < n - 1) sel++; else if (sel < n) sel = n;
                break;
            case KeyEvent.KEYCODE_DPAD_LEFT:
            case KeyEvent.KEYCODE_DPAD_RIGHT: {
                int dir = code == KeyEvent.KEYCODE_DPAD_LEFT ? -1 : 1;
                if (sel >= n) { sel = n + Math.max(0, Math.min(FOOTER.length - 1, sel - n + dir)); break; }
                Row r = cur().get(sel);
                if (r.kind != Row.ACTION && r.nudge(dir)) cb.changed(r);
                break;
            }
            case KeyEvent.KEYCODE_BUTTON_A:
            case KeyEvent.KEYCODE_DPAD_CENTER:
            case KeyEvent.KEYCODE_ENTER:
                activate();
                break;
            case KeyEvent.KEYCODE_BUTTON_B:
            case KeyEvent.KEYCODE_BACK:
            case KeyEvent.KEYCODE_ESCAPE:
                cb.close();
                return true;
            case KeyEvent.KEYCODE_BUTTON_L1:
                switchTab(-1);
                break;
            case KeyEvent.KEYCODE_BUTTON_R1:
                switchTab(1);
                break;
            default:
                return super.dispatchKeyEvent(e);
        }
        if (sel != was) focusMoved();
        keepVisible();
        invalidate();
        return true;
    }

    private static boolean isOurs(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_UP: case KeyEvent.KEYCODE_DPAD_DOWN: case KeyEvent.KEYCODE_DPAD_LEFT:
            case KeyEvent.KEYCODE_DPAD_RIGHT: case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_DPAD_CENTER:
            case KeyEvent.KEYCODE_ENTER: case KeyEvent.KEYCODE_BUTTON_B: case KeyEvent.KEYCODE_BACK:
            case KeyEvent.KEYCODE_ESCAPE: case KeyEvent.KEYCODE_BUTTON_L1: case KeyEvent.KEYCODE_BUTTON_R1:
                return true;
            default:
                return false;
        }
    }

    private void switchTab(int dir) {
        setTab(Options.step(tab, dir, tabs.length));
        cb.tab(tab);
    }

    private void activate() {
        final int n = nRows();
        if (sel >= n) { cb.footer(sel - n); return; }
        Row r = cur().get(sel);
        if (!r.enabled) return;
        if (r.kind == Row.ACTION) cb.action(r);
        else if (r.press()) cb.changed(r);
    }

    // ---- touch ------------------------------------------------------------------------------------------------------
    private int dragRow = -1;

    private int rowAt(float y) {
        float rel = y - boxTop() - inset + scroll;
        if (rel < 0) return -1;
        int i = (int) (rel / (rowH + gap));
        return i < nRows() ? i : -1;
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (rows == null || closing()) return false;
        final float x = e.getX(), y = e.getY();
        final int h = getHeight();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: {
                dragRow = -1;
                if (y < headerH) {
                    if (y >= tabTop && y <= tabTop + tabH && x >= tabLeft(0) && x < tabLeft(tabs.length)) {
                        int i = (int) ((x - tabLeft(0)) / segW);
                        if (i != tab) { setTab(i); cb.tab(i); }
                    }
                    return true;
                }
                if (y > h - footerH) {
                    int i = (int) ((x - pad / 2) / (btnW() + pad));
                    if (i >= 0 && i < FOOTER.length) { moveFocus(nRows() + i); cb.footer(i); }
                    return true;
                }
                int i = rowAt(y);
                if (i < 0) return true;
                moveFocus(i);
                Row r = cur().get(i);
                if (r.kind == Row.SLIDER) { dragRow = i; slide(r, x); }
                return true;
            }
            case MotionEvent.ACTION_MOVE:
                if (dragRow >= 0 && dragRow < nRows()) slide(cur().get(dragRow), x);
                return true;
            case MotionEvent.ACTION_UP: {
                if (dragRow < 0 && y >= headerH && y <= h - footerH) {
                    int i = rowAt(y);
                    if (i >= 0 && i == sel) activate();
                }
                dragRow = -1;
                invalidate();
                return true;
            }
            default:
                return true;
        }
    }

    private void moveFocus(int i) {
        if (i != sel) { sel = i; focusMoved(); }
        invalidate();
    }

    private void slide(Row r, float x) {
        float tx0 = trackLeft(getWidth()), tx1 = rowRight() - 16 * dp - value.measureText("100%") - 16 * dp;
        if (r.setFraction((x - tx0) / Math.max(1f, tx1 - tx0))) { cb.changed(r); invalidate(); }
    }
}
