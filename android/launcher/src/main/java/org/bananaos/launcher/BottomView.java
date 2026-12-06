package org.bananaos.launcher;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.os.SystemClock;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * The bottom screen (display 1, 1240x1080 at 60 Hz): the companion. A status row, two tabs as a Material 3 button
 * group, and under them either
 *   Apps     a search bar (a pill) over an alphabetical grid of round icons, as Android 17's app drawer, or
 *   Running  the apps and games running now, as cards with their last picture; pick one to go back to it as it
 *            was (never a fresh start), or close it.
 * One custom View like the top screen (TopView): drawn in onDraw, springs for focus and scrolling, nothing drawn when
 * settled. Only the visible icons are drawn (the grid is virtual: no view per app).
 */
public class BottomView extends View {
    public interface Listener {
        void openApp(Tile t);
        void resume(Tile t);
        void close(Tile t);
        void closeAll();
        void search();
        /** X on an app: pinned to the top screen's dock, or taken off it */
        void pin(Tile t);
        void tabChanged(int tab);
    }

    public static final int APPS = 0, RUNNING = 1;

    private final Draw d;
    private Listener listener;
    private final List<Tile> apps = new ArrayList<>(), shown = new ArrayList<>(), running = new ArrayList<>();
    private String query = "";
    private int tab = APPS;
    // focus: area (TABS, SEARCH, ITEMS, CLEAR), index within it
    private static final int TABS = 0, SEARCH = 1, ITEMS = 2, CLEAR = 3;
    private int area = ITEMS, index;
    private final Spring scroll = new Spring(0, Tokens.SPATIAL_DEFAULT), runScroll = new Spring(0, Tokens.SPATIAL_DEFAULT),
            tabPos = new Spring(0, Tokens.SPATIAL_FAST), ringX = new Spring(0, Tokens.SPATIAL_FAST),
            ringY = new Spring(0, Tokens.SPATIAL_FAST), ringW = new Spring(0, Tokens.SPATIAL_FAST),
            ringH = new Spring(0, Tokens.SPATIAL_FAST), ringR = new Spring(0, Tokens.SPATIAL_FAST),
            grow = new Spring(0, Tokens.SPATIAL_FAST), ringAlpha = new Spring(0, Tokens.EFFECTS_DEFAULT);
    private boolean ringPlaced;
    private long lastFrame;
    private String time = "";
    private int battery = -1, wifi = -1;
    private boolean charging;
    private String pct = "";	// (made when the status changes, not per frame)
    private String runCount;	// (how many are running, for the tab's badge: made when the list changes)
    private final Paint fade;	// (the background from clear to solid: the grid's ends)

    public BottomView(Context c, Tokens t, float density) {
        super(c);
        d = new Draw(t, density, 1f);
        fade = Draw.gradient(0, 1, new int[] { Draw.withAlpha(t.surfaceContainerLowest, 0f), t.surfaceContainerLowest }, new float[] { 0f, 1f });
        setFocusable(true);
        setFocusableInTouchMode(true);
    }

    public void setListener(Listener l) { listener = l; }

    public void setApps(List<Tile> list) {
        apps.clear();
        apps.addAll(list);
        filter();
    }

    public void setRunning(List<Tile> list) {
        running.clear();
        running.addAll(list);
        runCount = running.isEmpty() ? null : String.valueOf(running.size());
        if (tab == RUNNING) clampFocus();
        invalidate();
    }

    public void setQuery(String q) {
        query = q == null ? "" : q;
        filter();
    }

    public void setStatus(String time, int battery, boolean charging, int wifi) {
        this.time = time; this.battery = battery; this.charging = charging; this.wifi = wifi;
        pct = battery >= 0 ? battery + "%" : "";
        invalidate();
    }

    public void setTab(int t) {
        if (t == tab) return;
        tab = t;
        tabPos.to(t);
        area = ITEMS; index = 0;
        focusChanged(true);
        if (listener != null) listener.tabChanged(t);
    }

    public int tab() { return tab; }

    private void filter() {
        shown.clear();
        String q = query.trim().toLowerCase(Locale.ROOT);
        for (Tile t : apps) if (q.isEmpty() || (t.title != null && t.title.toLowerCase(Locale.ROOT).contains(q))) shown.add(t);
        clampFocus();
        invalidate();
    }

    // ---- geometry (dp) -------------------------------------------------------------------------------------------
    // (on the 8dp grid; a running card: 8 around its picture, the picture, a foot with the name and the close button)
    private static final float SIDE = 24, TABS_TOP = 52, TABS_H = 44, SEARCH_TOP = 112, SEARCH_H = 52,
            GRID_TOP = 200, CELL_H = 112, ICON = 64, RUN_TOP = 104, RUN_W = 264, RUN_THUMB = 144, RUN_FOOT = 56,
            RUN_H = 8 + RUN_THUMB + RUN_FOOT, CLEAR_H = 44;

    private int cols() { return Math.max(3, (int) ((getWidth() / d.dp - 2 * SIDE) / 112)); }
    private float cellW() { return (getWidth() - 2 * SIDE * d.dp) / cols(); }
    private float tabW() { return 148 * d.dp; }
    private float tabsLeft() { return (getWidth() - 2 * tabW() - 4 * d.dp) / 2f; }

    private int count() {
        if (area == TABS) return 2;
        if (area == SEARCH || area == CLEAR) return 1;
        return tab == APPS ? shown.size() : running.size();
    }

    private void clampFocus() {
        if (tab == RUNNING && area == SEARCH) area = ITEMS;
        if (tab == APPS && area == CLEAR) area = ITEMS;
        if (area == ITEMS && count() == 0) area = tab == APPS ? SEARCH : running.isEmpty() ? TABS : ITEMS;
        if (area == TABS) index = tab;
        index = Math.max(0, Math.min(index, count() - 1));
    }

    private final float[] fr = new float[5];

    /** the focused thing's rectangle (scroll targets applied) and corner radius, into fr */
    private boolean focusRect() {
        float dp = d.dp;
        switch (area) {
            case TABS: {
                float x = tabsLeft() + index * (tabW() + 4 * dp);
                set(x, TABS_TOP * dp, x + tabW(), (TABS_TOP + TABS_H) * dp, TABS_H * dp / 2);
                return true;
            }
            case SEARCH:
                set(SIDE * dp, SEARCH_TOP * dp, getWidth() - SIDE * dp, (SEARCH_TOP + SEARCH_H) * dp, SEARCH_H * dp / 2);
                return true;
            case CLEAR: {
                float w = 136 * dp, x = (getWidth() - w) / 2f, y = (RUN_TOP + 16) * dp + RUN_H * dp + 28 * dp;
                set(x, y, x + w, y + CLEAR_H * dp, CLEAR_H * dp / 2);
                return true;
            }
            default:
                if (count() == 0) return false;
                if (tab == APPS) {
                    int c = index % cols(), r = index / cols();
                    float cx = SIDE * dp + c * cellW() + cellW() / 2, y = GRID_TOP * dp + r * CELL_H * dp - scroll.target;
                    set(cx - ICON * dp / 2, y, cx + ICON * dp / 2, y + ICON * dp, ICON * dp / 2);
                } else {
                    float x = SIDE * dp + index * (RUN_W + 16) * dp - runScroll.target, y = (RUN_TOP + 16) * dp;
                    set(x, y, x + RUN_W * dp, y + RUN_H * dp, Tokens.CONTAINER * dp);
                }
                return true;
        }
    }

    private void set(float l, float t, float r, float b, float rad) { fr[0] = l; fr[1] = t; fr[2] = r; fr[3] = b; fr[4] = rad; }

    private void focusChanged(boolean animate) {
        clampFocus();
        float dp = d.dp;
        if (area == ITEMS && tab == APPS && count() > 0) {
            float rowTop = (index / cols()) * CELL_H * dp, view = getHeight() - GRID_TOP * dp;
            float want = scroll.target;
            if (rowTop - want < 0) want = rowTop;
            if (rowTop + CELL_H * dp - want > view) want = rowTop + CELL_H * dp - view;
            scroll.to(Math.max(0, want));
        }
        if (area == ITEMS && tab == RUNNING && count() > 0) {
            float x = index * (RUN_W + 16) * dp, view = getWidth() - 2 * SIDE * dp, want = runScroll.target;
            if (x - want < 0) want = x;
            if (x + RUN_W * dp - want > view) want = x + RUN_W * dp - view;
            runScroll.to(Math.max(0, want));
        }
        if (focusRect()) {
            if (!ringPlaced || !animate) {
                ringX.snap(fr[0]); ringY.snap(fr[1]); ringW.snap(fr[2] - fr[0]); ringH.snap(fr[3] - fr[1]); ringR.snap(fr[4]);
                ringPlaced = true;
            } else {
                ringX.to(fr[0]); ringY.to(fr[1]); ringW.to(fr[2] - fr[0]); ringH.to(fr[3] - fr[1]); ringR.to(fr[4]);
            }
            grow.snap(0); grow.to(1); ringAlpha.to(1);
        } else ringAlpha.to(0);
        invalidate();
    }

    // ---- input -------------------------------------------------------------------------------------------------
    @Override
    public boolean onKeyDown(int code, KeyEvent e) {
        int cols = tab == APPS && area == ITEMS ? cols() : 1;
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_LEFT:
                if (area == TABS && index > 0) setTab(0);
                else if (area == ITEMS && index % (tab == APPS ? cols : Integer.MAX_VALUE) > 0) { index--; focusChanged(true); }
                return true;
            case KeyEvent.KEYCODE_DPAD_RIGHT:
                if (area == TABS && index < 1) setTab(1);
                else if (area == ITEMS && index + 1 < count() && (tab != APPS || (index + 1) % cols != 0)) { index++; focusChanged(true); }
                return true;
            case KeyEvent.KEYCODE_DPAD_UP:
                if (area == ITEMS && tab == APPS && index >= cols) index -= cols;
                else if (area == ITEMS) area = tab == APPS ? SEARCH : TABS;
                else if (area == SEARCH) area = TABS;
                else if (area == CLEAR) area = running.isEmpty() ? TABS : ITEMS;
                focusChanged(true);
                return true;
            case KeyEvent.KEYCODE_DPAD_DOWN:
                if (area == TABS) { area = tab == APPS ? SEARCH : running.isEmpty() ? TABS : ITEMS; index = 0; }
                else if (area == SEARCH) { area = ITEMS; index = 0; }
                else if (area == ITEMS && tab == APPS && index + cols < count()) index += cols;
                else if (area == ITEMS && tab == APPS && index / cols < (count() - 1) / cols) index = count() - 1;
                else if (area == ITEMS && tab == RUNNING) area = CLEAR;
                focusChanged(true);
                return true;
            case KeyEvent.KEYCODE_BUTTON_L1: setTab(APPS); return true;
            case KeyEvent.KEYCODE_BUTTON_R1: setTab(RUNNING); return true;
            case KeyEvent.KEYCODE_BUTTON_Y: if (tab == APPS && listener != null) listener.search(); return true;
            case KeyEvent.KEYCODE_BUTTON_X:
                if (tab == RUNNING && area == ITEMS && index < running.size() && listener != null) listener.close(running.get(index));
                if (tab == APPS && area == ITEMS && index < shown.size() && listener != null) listener.pin(shown.get(index));
                return true;
            case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_ENTER: case KeyEvent.KEYCODE_DPAD_CENTER:
                press();
                return true;
        }
        return super.onKeyDown(code, e);
    }

    private void press() {
        if (listener == null) return;
        if (area == TABS) setTab(index);
        else if (area == SEARCH) listener.search();
        else if (area == CLEAR) listener.closeAll();
        else if (tab == APPS && index < shown.size()) listener.openApp(shown.get(index));
        else if (tab == RUNNING && index < running.size()) listener.resume(running.get(index));
    }

    private float downX, downY;

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        float dp = d.dp;
        if (e.getActionMasked() == MotionEvent.ACTION_DOWN) { downX = e.getX(); downY = e.getY(); return true; }
        if (e.getActionMasked() != MotionEvent.ACTION_UP) return true;
        float x = e.getX(), y = e.getY(), dx = x - downX, dy = y - downY;
        ringAlpha.to(0);	// (touch: no focus ring until a key comes)
        if (Math.abs(dx) > 16 * dp || Math.abs(dy) > 16 * dp) {
            if (tab == APPS) {
                int rows = (shown.size() + cols() - 1) / cols();
                float max = Math.max(0, rows * CELL_H * dp - (getHeight() - GRID_TOP * dp));
                scroll.to(Math.max(0, Math.min(max, scroll.target - dy)));
            } else {
                float max = Math.max(0, running.size() * (RUN_W + 16) * dp - (getWidth() - 2 * SIDE * dp));
                runScroll.to(Math.max(0, Math.min(max, runScroll.target - dx)));
            }
            invalidate();
            return true;
        }
        if (y >= TABS_TOP * dp && y <= (TABS_TOP + TABS_H) * dp) {
            if (x >= tabsLeft() && x < tabsLeft() + tabW()) setTab(APPS);
            else if (x >= tabsLeft() + tabW() && x < tabsLeft() + 2 * tabW() + 4 * dp) setTab(RUNNING);
            return true;
        }
        if (tab == APPS) {
            if (y >= SEARCH_TOP * dp && y <= (SEARCH_TOP + SEARCH_H) * dp) { if (listener != null) listener.search(); return true; }
            if (y >= GRID_TOP * dp) {
                int c = (int) ((x - SIDE * dp) / cellW()), r = (int) ((y - GRID_TOP * dp + scroll.value) / (CELL_H * dp));
                int i = r * cols() + c;
                if (c >= 0 && c < cols() && i >= 0 && i < shown.size() && listener != null) listener.openApp(shown.get(i));
            }
            return true;
        }
        float top = (RUN_TOP + 16) * dp;
        if (y >= top && y <= top + RUN_H * dp) {
            int i = (int) ((x - SIDE * dp + runScroll.value) / ((RUN_W + 16) * dp));
            if (i < 0 || i >= running.size() || listener == null) return true;
            float cardX = SIDE * dp + i * (RUN_W + 16) * dp - runScroll.value;
            // the close button at the right of the card's foot
            if (x > cardX + (RUN_W - 60) * dp && y > top + (RUN_H - RUN_FOOT) * dp) listener.close(running.get(i));
            else listener.resume(running.get(i));
            return true;
        }
        // Close all, under the cards
        float w = 136 * dp, cx = (getWidth() - w) / 2f, cy = top + RUN_H * dp + 28 * dp;
        if (x >= cx && x <= cx + w && y >= cy && y <= cy + CLEAR_H * dp && !running.isEmpty() && listener != null) listener.closeAll();
        return true;
    }

    // ---- drawing -----------------------------------------------------------------------------------------------
    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) { focusChanged(false); }

    @Override
    protected void onDraw(Canvas c) {
        long now = SystemClock.elapsedRealtimeNanos();
        float dt = lastFrame == 0 ? 0f : (now - lastFrame) / 1e9f;
        lastFrame = now;
        boolean moving = scroll.step(dt) | runScroll.step(dt) | tabPos.step(dt) | ringX.step(dt) | ringY.step(dt)
                | ringW.step(dt) | ringH.step(dt) | ringR.step(dt) | grow.step(dt) | ringAlpha.step(dt);
        Tokens t = d.t;
        float dp = d.dp, W = getWidth(), H = getHeight();
        c.drawColor(t.surfaceContainerLowest);

        if (tab == APPS) drawApps(c); else drawRunning(c);

        // status row and tabs over the content (drawn last: the grid scrolls under them and fades out at both ends)
        if (tab == APPS) {
            float edge = (SEARCH_TOP + SEARCH_H + 12) * dp;
            d.fill.setColor(t.surfaceContainerLowest);
            c.drawRect(0, 0, W, edge, d.fill);
            d.unit(c, fade, 0, edge + 12 * dp, W, edge);
            d.unit(c, fade, 0, H - 24 * dp, W, H);
        }
        d.label(c, time, SIDE * dp, 30 * dp, Tokens.TITLE_MEDIUM, d.medium, t.onSurface);
        String pct = this.pct;
        float pw = d.width(pct, Tokens.LABEL_LARGE, d.medium);
        d.label(c, pct, W - SIDE * dp - pw, 30 * dp, Tokens.LABEL_LARGE, d.medium, t.onSurface);
        d.battery(c, W - SIDE * dp - pw - 32 * dp, 25 * dp, 11 * dp, Math.max(0, battery), charging, t.onSurface);
        d.wifi(c, W - SIDE * dp - pw - 52 * dp, 33 * dp, 16 * dp, wifi, t.onSurface);
        drawTabs(c);
        if (tab == APPS) drawSearch(c);

        // the focus ring, gliding between things
        if (ringPlaced && ringAlpha.value > 0.01f) {
            float g = grow.value, k = area == ITEMS ? (Tokens.FOCUS_SCALE - 1) * g : 0f;
            float w = ringW.value * (1 + k), h = ringH.value * (1 + k);
            float cx = ringX.value + ringW.value / 2, cy = ringY.value + ringH.value / 2;
            float sy = area == ITEMS && tab == APPS ? scroll.target - scroll.value : 0;
            float sx = area == ITEMS && tab == RUNNING ? runScroll.target - runScroll.value : 0;
            float rad = ringR.value * (1 + k);
            if (area == ITEMS && tab == RUNNING) rad = (Tokens.CORNER_LARGE + (Tokens.CONTAINER - Tokens.CORNER_LARGE) * g) * dp;
            d.focusRing(c, cx - w / 2 + sx, cy - h / 2 + sy, cx + w / 2 + sx, cy + h / 2 + sy, rad, ringAlpha.value);
        }
        if (moving) postInvalidateOnAnimation(); else lastFrame = 0;
    }

    private void drawTabs(Canvas c) {
        Tokens t = d.t;
        float dp = d.dp, x = tabsLeft(), y = TABS_TOP * dp, w = tabW(), h = TABS_H * dp;
        // a connected button group: the selected button a full pill in the secondary container, the other squarer
        // on the side they meet (the shape follows the selection on a spring)
        float sel = tabPos.value;
        for (int i = 0; i < 2; i++) {
            float bx = x + i * (w + 4 * dp);
            float on = Math.max(0f, 1f - Math.abs(sel - i));
            float inner = (Tokens.CORNER_SMALL + (TABS_H / 2 - Tokens.CORNER_SMALL) * Math.min(1f, on)) * dp;
            d.round(c, bx, y, bx + w, y + h, i == 0 ? h / 2 : inner, i == 0 ? inner : h / 2,
                    Draw.mix(t.surfaceContainerHigh, t.secondaryContainer, on));
            String l = i == 0 ? "Apps" : "Running";
            String n = i == 1 ? runCount : null;
            float lw = d.width(l, Tokens.LABEL_LARGE, d.medium), badge = n == null ? 0 : 28 * dp;
            float lx = bx + (w - lw - badge) / 2;
            d.label(c, l, lx, y + h / 2 + 5 * dp, Tokens.LABEL_LARGE, d.medium, Draw.mix(t.onSurfaceVariant, t.onSecondaryContainer, on));
            if (n != null) {
                // how many are running: a badge after the label
                float nw = d.width(n, Tokens.LABEL_MEDIUM, d.medium), bw = Math.max(20 * dp, nw + 12 * dp);
                d.round(c, lx + lw + 8 * dp, y + h / 2 - 10 * dp, lx + lw + 8 * dp + bw, y + h / 2 + 10 * dp, Tokens.PILL,
                        Draw.mix(t.surfaceContainerHighest, t.primary, on));
                d.label(c, n, lx + lw + 8 * dp + (bw - nw) / 2, y + h / 2 + 4.3f * dp, Tokens.LABEL_MEDIUM, d.medium,
                        Draw.mix(t.onSurface, t.onPrimary, on));
            }
        }
        // the shoulder buttons that switch the tabs, beside the group
        d.button(c, "L1", x - 44 * dp, y + h / 2, 24 * dp, t.surfaceContainerHigh, t.onSurfaceVariant);
        d.button(c, "R1", x + 2 * w + 4 * dp + 14 * dp, y + h / 2, 24 * dp, t.surfaceContainerHigh, t.onSurfaceVariant);
    }

    private void drawSearch(Canvas c) {
        Tokens t = d.t;
        float dp = d.dp, y = SEARCH_TOP * dp, h = SEARCH_H * dp, W = getWidth();
        d.round(c, SIDE * dp, y, W - SIDE * dp, y + h, Tokens.PILL, t.surfaceContainerHigh);
        d.search(c, SIDE * dp + 30 * dp, y + h / 2, 20 * dp, t.onSurfaceVariant);
        String s = query.isEmpty() ? "Search apps" : query;
        d.label(c, s, SIDE * dp + 56 * dp, y + h / 2 + 6 * dp, Tokens.BODY_LARGE, d.regular, query.isEmpty() ? t.onSurfaceVariant : t.onSurface);
        d.button(c, "Y", W - SIDE * dp - 40 * dp, y + h / 2, 24 * dp, t.surfaceContainerHighest, t.onSurfaceVariant);
    }

    private void drawApps(Canvas c) {
        Tokens t = d.t;
        float dp = d.dp, top = GRID_TOP * dp, cw = cellW(), W = getWidth(), H = getHeight();
        int cols = cols();
        int first = Math.max(0, (int) (scroll.value / (CELL_H * dp)) * cols - cols);
        if (shown.isEmpty()) {
            // nothing to show: say why, with the stack glyph on a tonal disc
            boolean loading = apps.isEmpty();
            String a = loading ? "Loading apps…" : "No apps match", b = loading ? "One moment" : "Try another name, or clear the search";
            float cy = top + 72 * dp;
            d.fill.setColor(t.surfaceContainerHigh);
            c.drawCircle(W / 2, cy, 40 * dp, d.fill);
            d.search(c, W / 2, cy, 32 * dp, t.primary);
            d.label(c, a, (W - d.width(a, Tokens.TITLE_LARGE, d.regular)) / 2, cy + 84 * dp, Tokens.TITLE_LARGE, d.regular, t.onSurface);
            d.label(c, b, (W - d.width(b, Tokens.BODY_MEDIUM, d.regular)) / 2, cy + 110 * dp, Tokens.BODY_MEDIUM, d.regular, t.onSurfaceVariant);
            return;
        }
        boolean lit = area == ITEMS && ringAlpha.target > 0;
        if (lit && ringPlaced) {
            // the focused cell's plate: it glides with the ring, under the icons
            float cx = ringX.value + ringW.value / 2, y = ringY.value + scroll.target - scroll.value;
            d.round(c, cx - cw / 2 + 4 * dp, y - 12 * dp, cx + cw / 2 - 4 * dp, y + (CELL_H - 12) * dp, Tokens.CONTAINER * dp,
                    Draw.withAlpha(t.surfaceContainerHigh, ringAlpha.value));
        }
        for (int i = first; i < shown.size(); i++) {
            int col = i % cols, row = i / cols;
            float y = top + row * CELL_H * dp - scroll.value;
            if (y > H) break;
            Tile tile = shown.get(i);
            float cx = SIDE * dp + col * cw + cw / 2, s = ICON * dp;
            boolean focused = lit && index == i;
            float g = focused ? grow.value : 0, grown = s * (1 + (Tokens.FOCUS_SCALE - 1) * g), off = (grown - s) / 2;
            if (tile.image != null) d.art(c, tile, cx - s / 2 - off, y - off, cx + s / 2 + off, y + s + off, grown / 2, 0);
            else d.plate(c, tile, cx - s / 2 - off, y - off, cx + s / 2 + off, y + s + off, grown / 2, cx, y + s / 2, grown);
            // the label, centered on up to two lines: broken for the medium weight (the wider), drawn medium when focused
            float lw = cw - 16 * dp;
            d.text.setTypeface(d.medium);
            d.text.setTextSize(Tokens.LABEL_LARGE * d.sp);
            d.lines(tile, lw);
            if (!focused) d.text.setTypeface(d.regular);
            d.text.setColor(focused ? t.onSurface : t.onSurfaceVariant);
            c.drawText(tile.line1, cx - d.text.measureText(tile.line1) / 2, y + s + 22 * dp, d.text);
            if (tile.line2 != null) c.drawText(tile.line2, cx - d.text.measureText(tile.line2) / 2, y + s + 40 * dp, d.text);
        }
    }

    private void drawRunning(Canvas c) {
        Tokens t = d.t;
        float dp = d.dp, top = (RUN_TOP + 16) * dp, W = getWidth(), H = getHeight();
        if (running.isEmpty()) {
            String a = "Nothing running", b = "Games and apps you open show up here, ready to go back to";
            float cy = top + 88 * dp;
            d.fill.setColor(t.surfaceContainerHigh);
            c.drawCircle(W / 2, cy, 40 * dp, d.fill);
            d.stack(c, W / 2, cy, 52 * dp, t.primary);
            d.label(c, a, (W - d.width(a, Tokens.TITLE_LARGE, d.regular)) / 2, cy + 84 * dp, Tokens.TITLE_LARGE, d.regular, t.onSurface);
            d.label(c, b, (W - d.width(b, Tokens.BODY_MEDIUM, d.regular)) / 2, cy + 110 * dp, Tokens.BODY_MEDIUM, d.regular, t.onSurfaceVariant);
            return;
        }
        for (int i = 0; i < running.size(); i++) {
            Tile tile = running.get(i);
            float x = SIDE * dp + i * (RUN_W + 16) * dp - runScroll.value;
            if (x > W || x + RUN_W * dp < 0) continue;
            boolean focused = area == ITEMS && index == i && ringAlpha.target > 0;
            float g = focused ? grow.value : 0, k = 1 + (Tokens.FOCUS_SCALE - 1) * g;
            float w = RUN_W * dp * k, h = RUN_H * dp * k, cx = x + RUN_W * dp / 2, cy = top + RUN_H * dp / 2;
            float l = cx - w / 2, tp = cy - h / 2, rad = (Tokens.CORNER_LARGE + (Tokens.CONTAINER - Tokens.CORNER_LARGE) * g) * dp;
            d.shadow(c, l, tp, l + w, tp + h, rad, g);
            d.round(c, l, tp, l + w, tp + h, rad, focused ? t.secondaryContainer : t.surfaceContainerHigh);
            // the task's last picture (or its plate), then a foot with its name and the close button
            float pad = 8 * dp * k, thumbH = RUN_THUMB * dp * k, foot = tp + pad + thumbH + RUN_FOOT * dp * k / 2;
            if (tile.image != null) d.art(c, tile, l + pad, tp + pad, l + w - pad, tp + pad + thumbH, rad - pad, 0);
            else d.plate(c, tile, l + pad, tp + pad, l + w - pad, tp + pad + thumbH, rad - pad, cx, tp + pad + thumbH / 2, 72 * dp);
            d.text.setTypeface(d.medium);
            d.text.setTextSize(Tokens.TITLE_MEDIUM * d.sp);
            d.text.setColor(focused ? t.onSecondaryContainer : t.onSurface);
            d.textIn(c, tile, l + 20 * dp, foot + 2 * dp, RUN_W * dp - 84 * dp);
            float bx = l + w - 32 * dp * k, by = foot - 4 * dp;
            d.fill.setColor(focused ? Draw.withAlpha(t.onSecondaryContainer, 0.14f) : t.surfaceContainerHighest);
            c.drawCircle(bx, by, 16 * dp, d.fill);
            d.cross(c, bx, by, 10 * dp, focused ? t.onSecondaryContainer : t.onSurface);
        }
        // Close all: a tonal pill under the cards
        float w = 136 * dp, x = (W - w) / 2f, y = top + RUN_H * dp + 28 * dp;
        d.round(c, x, y, x + w, y + CLEAR_H * dp, Tokens.PILL, t.surfaceContainerHigh);
        float lw = d.width("Close all", Tokens.LABEL_LARGE, d.medium);
        d.label(c, "Close all", x + (w - lw) / 2, y + CLEAR_H * dp / 2 + 5 * dp, Tokens.LABEL_LARGE, d.medium, t.onSurface);
        // what the buttons do here, at the foot
        float hy = H - 36 * dp, wa = d.width("Go back to it", Tokens.LABEL_LARGE, d.regular), wx = d.width("Close", Tokens.LABEL_LARGE, d.regular);
        float hx = (W - (24 + 8 + 24 + 24 + 8) * dp - wa - wx) / 2;
        d.button(c, "A", hx, hy, 24 * dp, t.surfaceContainerHighest, t.onSurface);
        d.label(c, "Go back to it", hx + 32 * dp, hy + 5 * dp, Tokens.LABEL_LARGE, d.regular, t.onSurfaceVariant);
        hx += 32 * dp + wa + 24 * dp;
        d.button(c, "X", hx, hy, 24 * dp, t.surfaceContainerHighest, t.onSurface);
        d.label(c, "Close", hx + 32 * dp, hy + 5 * dp, Tokens.LABEL_LARGE, d.regular, t.onSurfaceVariant);
    }
}
