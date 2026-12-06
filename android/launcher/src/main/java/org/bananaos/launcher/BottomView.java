package org.bananaos.launcher;

import android.content.Context;
import android.graphics.Canvas;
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
    private final String[] runningLabel = new String[1];

    public BottomView(Context c, Tokens t, float density) {
        super(c);
        d = new Draw(t, density, 1f);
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
        runningLabel[0] = null;
        if (tab == RUNNING) clampFocus();
        invalidate();
    }

    public void setQuery(String q) {
        query = q == null ? "" : q;
        filter();
    }

    public void setStatus(String time, int battery, boolean charging, int wifi) {
        this.time = time; this.battery = battery; this.charging = charging; this.wifi = wifi;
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
    private static final float SIDE = 24, STATUS = 44, TABS_TOP = 52, TABS_H = 44, SEARCH_TOP = 112, SEARCH_H = 52,
            GRID_TOP = 184, CELL_H = 108, ICON = 60, RUN_TOP = 128, RUN_W = 248, RUN_THUMB = 140, RUN_H = 140 + 52,
            CLEAR_H = 44;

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
            // the close button in the card's corner
            if (x > cardX + (RUN_W - 52) * dp && y < top + 52 * dp) listener.close(running.get(i));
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
        long now = System.nanoTime();
        float dt = lastFrame == 0 ? 0f : (now - lastFrame) / 1e9f;
        lastFrame = now;
        boolean moving = scroll.step(dt) | runScroll.step(dt) | tabPos.step(dt) | ringX.step(dt) | ringY.step(dt)
                | ringW.step(dt) | ringH.step(dt) | ringR.step(dt) | grow.step(dt) | ringAlpha.step(dt);
        Tokens t = d.t;
        float dp = d.dp, W = getWidth();
        c.drawColor(t.surfaceContainerLowest);

        if (tab == APPS) drawApps(c); else drawRunning(c);

        // status row and tabs over the content (drawn last: the grid scrolls under them)
        c.save();
        c.clipRect(0, 0, W, (tab == APPS ? SEARCH_TOP + SEARCH_H + 12 : RUN_TOP) * dp);
        c.drawColor(t.surfaceContainerLowest);
        c.restore();
        d.label(c, time, SIDE * dp, 30 * dp, Tokens.TITLE_MEDIUM, d.medium, t.onSurface);
        String pct = battery >= 0 ? battery + "%" : "";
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
        // a connected button group: the selected one filled (secondary container), the other outlined in tone
        float sel = tabPos.value;
        for (int i = 0; i < 2; i++) {
            float bx = x + i * (w + 4 * dp);
            float on = 1f - Math.min(1f, Math.abs(sel - i));
            d.round(c, bx, y, bx + w, y + h, Tokens.PILL, Draw.mix(t.surfaceContainerHigh, t.secondaryContainer, on));
            String label = i == 0 ? "Apps" : running.isEmpty() ? "Running" : "Running · " + running.size();
            if (i == 1 && runningLabel[0] == null) runningLabel[0] = label;
            String l = i == 1 ? runningLabel[0] : label;
            float lw = d.width(l, Tokens.LABEL_LARGE, d.medium);
            d.label(c, l, bx + (w - lw) / 2, y + h / 2 + 5 * dp, Tokens.LABEL_LARGE, d.medium,
                    Draw.mix(t.onSurfaceVariant, t.onSecondaryContainer, on));
        }
    }

    private void drawSearch(Canvas c) {
        Tokens t = d.t;
        float dp = d.dp, y = SEARCH_TOP * dp, h = SEARCH_H * dp;
        d.round(c, SIDE * dp, y, getWidth() - SIDE * dp, y + h, Tokens.PILL, t.surfaceContainerHigh);
        d.search(c, SIDE * dp + 30 * dp, y + h / 2, 20 * dp, t.onSurfaceVariant);
        String s = query.isEmpty() ? "Search apps" : query;
        d.label(c, s, SIDE * dp + 56 * dp, y + h / 2 + 6 * dp, Tokens.BODY_LARGE, d.regular, query.isEmpty() ? t.onSurfaceVariant : t.onSurface);
    }

    private void drawApps(Canvas c) {
        Tokens t = d.t;
        float dp = d.dp, top = GRID_TOP * dp, cw = cellW();
        int cols = cols();
        int first = Math.max(0, (int) (scroll.value / (CELL_H * dp)) * cols - cols);
        int save = c.save();
        c.clipRect(0, (SEARCH_TOP + SEARCH_H + 8) * dp, getWidth(), getHeight());
        if (shown.isEmpty()) {
            String s = apps.isEmpty() ? "Loading apps…" : "No apps match";
            float w = d.width(s, Tokens.BODY_LARGE, d.regular);
            d.label(c, s, (getWidth() - w) / 2, top + 48 * dp, Tokens.BODY_LARGE, d.regular, t.onSurfaceVariant);
        }
        for (int i = first; i < shown.size(); i++) {
            int col = i % cols, row = i / cols;
            float y = top + row * CELL_H * dp - scroll.value;
            if (y > getHeight()) break;
            Tile tile = shown.get(i);
            float cx = SIDE * dp + col * cw + cw / 2, s = ICON * dp;
            boolean focused = area == ITEMS && index == i && ringAlpha.target > 0;
            float g = focused ? grow.value : 0, grown = s * (1 + (Tokens.FOCUS_SCALE - 1) * g), off = (grown - s) / 2;
            if (tile.image != null) d.card(c, tile, cx - s / 2 - off, y - off, cx + s / 2 + off, y + s + off, grown / 2, false);
            else {
                int bg = tile.tone == 0 ? t.primaryContainer : tile.tone == 1 ? t.secondaryContainer : t.tertiaryContainer;
                int fg = tile.tone == 0 ? t.onPrimaryContainer : tile.tone == 1 ? t.onSecondaryContainer : t.onTertiaryContainer;
                d.round(c, cx - s / 2 - off, y - off, cx + s / 2 + off, y + s + off, Tokens.PILL, bg);
                String l = tile.title == null || tile.title.isEmpty() ? "?" : tile.title.substring(0, 1).toUpperCase(Locale.ROOT);
                float lw = d.width(l, Tokens.HEADLINE_SMALL, d.medium);
                d.label(c, l, cx - lw / 2, y + s / 2 + 9 * dp, Tokens.HEADLINE_SMALL, d.medium, fg);
            }
            d.text.setTypeface(d.regular);
            d.text.setTextSize(Tokens.LABEL_MEDIUM * d.sp);
            d.text.setColor(focused ? t.onSurface : t.onSurfaceVariant);
            float lw = Math.min(cw - 8 * dp, d.text.measureText(tile.cut != null && tile.cutFor == cw - 8 * dp ? tile.cut : d.cut(tile.title, cw - 8 * dp)));
            d.textIn(c, tile, cx - lw / 2, y + s + 22 * dp, cw - 8 * dp);
        }
        c.restoreToCount(save);
    }

    private void drawRunning(Canvas c) {
        Tokens t = d.t;
        float dp = d.dp, top = (RUN_TOP + 16) * dp;
        if (running.isEmpty()) {
            String a = "Nothing running", b = "Games and apps you open show up here";
            float wa = d.width(a, Tokens.TITLE_LARGE, d.regular), wb = d.width(b, Tokens.BODY_MEDIUM, d.regular);
            d.label(c, a, (getWidth() - wa) / 2, top + 96 * dp, Tokens.TITLE_LARGE, d.regular, t.onSurface);
            d.label(c, b, (getWidth() - wb) / 2, top + 124 * dp, Tokens.BODY_MEDIUM, d.regular, t.onSurfaceVariant);
            return;
        }
        for (int i = 0; i < running.size(); i++) {
            Tile tile = running.get(i);
            float x = SIDE * dp + i * (RUN_W + 16) * dp - runScroll.value;
            if (x > getWidth() || x + RUN_W * dp < 0) continue;
            boolean focused = area == ITEMS && index == i && ringAlpha.target > 0;
            float g = focused ? grow.value : 0, k = 1 + (Tokens.FOCUS_SCALE - 1) * g;
            float w = RUN_W * dp * k, h = RUN_H * dp * k, cx = x + RUN_W * dp / 2, cy = top + RUN_H * dp / 2;
            float l = cx - w / 2, tp = cy - h / 2, rad = (Tokens.CORNER_LARGE + (Tokens.CONTAINER - Tokens.CORNER_LARGE) * g) * dp;
            d.round(c, l, tp, l + w, tp + h, rad, focused ? t.secondaryContainer : t.surfaceContainerHigh);
            float pad = 8 * dp * k, thumbH = RUN_THUMB * dp * k;
            d.card(c, tile, l + pad, tp + pad, l + w - pad, tp + pad + thumbH - pad, rad - pad, false);
            d.text.setTypeface(d.medium);
            d.text.setTextSize(Tokens.TITLE_MEDIUM * d.sp);
            d.text.setColor(focused ? t.onSecondaryContainer : t.onSurface);
            d.textIn(c, tile, l + 16 * dp, tp + thumbH + 34 * dp * k, w - 32 * dp);
            // close: a small tonal circle in the corner
            float bx = l + w - 30 * dp, by = tp + 30 * dp;
            d.fill.setColor(Draw.withAlpha(t.surfaceContainerHighest, 0.92f));
            c.drawCircle(bx, by, 16 * dp, d.fill);
            d.cross(c, bx, by, 10 * dp, t.onSurface);
        }
        // Close all: a tonal pill under the cards
        float w = 136 * dp, x = (getWidth() - w) / 2f, y = top + RUN_H * dp + 28 * dp;
        d.round(c, x, y, x + w, y + CLEAR_H * dp, Tokens.PILL, t.surfaceContainerHigh);
        float lw = d.width("Close all", Tokens.LABEL_LARGE, d.medium);
        d.label(c, "Close all", x + (w - lw) / 2, y + CLEAR_H * dp / 2 + 5 * dp, Tokens.LABEL_LARGE, d.medium, t.onSurface);
    }
}
