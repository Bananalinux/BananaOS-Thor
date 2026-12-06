package org.bananaos.launcher;

import android.content.Context;
import android.graphics.Canvas;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;

import java.util.ArrayList;
import java.util.List;

/**
 * The top screen (display 0, 1920x1080 at 120 Hz; also the TV when docked): a header with the time and status, a big
 * "Jump back in" row of the games played last, one shelf per system with games, and a floating dock of pinned apps.
 *
 * One custom View, drawn in onDraw: no child views to measure or lay out. Focus is a ring that glides between items
 * on a spring, and the focused card grows and rounds its corners (Material 3 Expressive). Rows scroll on springs.
 * A frame is asked for only while a spring moves; a settled screen draws nothing.
 */
public class TopView extends View {
    public interface Listener {
        void open(Tile t, int row);
        /** the focused tile changed (the stick lights' colour in mode "screen") */
        void focused(Tile t);
    }

    public static final class Row {
        public final String title;
        public final boolean big;
        public final List<Tile> tiles;
        public Row(String title, boolean big, List<Tile> tiles) { this.title = title; this.big = big; this.tiles = tiles; }
    }

    private final Draw d;
    private Listener listener;
    private final List<Row> rows = new ArrayList<>();
    private final List<Tile> dock = new ArrayList<>();
    private Spring[] rowScroll = new Spring[0];
    private final Spring scrollY = new Spring(0, Tokens.SPATIAL_DEFAULT);
    private final Spring ringX = new Spring(0, Tokens.SPATIAL_FAST), ringY = new Spring(0, Tokens.SPATIAL_FAST),
            ringW = new Spring(0, Tokens.SPATIAL_FAST), ringH = new Spring(0, Tokens.SPATIAL_FAST),
            grow = new Spring(0, Tokens.SPATIAL_FAST), ringAlpha = new Spring(0, Tokens.EFFECTS_DEFAULT);
    private int row, col;	// focus: row index (rows.size() is the dock), column
    private int[] colOf = new int[0];	// each row's last focused column
    private boolean ringPlaced;
    private long lastFrame;

    // status, set by the activity (once a minute, and on battery or Wi-Fi changes)
    private String time = "", date = "";
    private int battery = -1, wifi = -1;
    private boolean charging;

    public TopView(Context c, Tokens t, float density) {
        super(c);
        d = new Draw(t, density, 1f);
        setFocusable(true);
        setFocusableInTouchMode(true);
    }

    public void setListener(Listener l) { listener = l; }

    public void setData(List<Row> newRows, List<Tile> newDock) {
        rows.clear();
        for (Row r : newRows) if (!r.tiles.isEmpty()) rows.add(r);
        dock.clear();
        dock.addAll(newDock);
        if (rowScroll.length != rows.size()) {
            Spring[] s = new Spring[rows.size()];
            for (int i = 0; i < s.length; i++) s[i] = i < rowScroll.length ? rowScroll[i] : new Spring(0, Tokens.SPATIAL_DEFAULT);
            rowScroll = s;
            int[] cs = new int[rows.size() + 1];
            System.arraycopy(colOf, 0, cs, 0, Math.min(colOf.length, cs.length));
            colOf = cs;
        }
        clampFocus();
        invalidate();
    }

    public void setStatus(String time, String date, int battery, boolean charging, int wifi) {
        this.time = time; this.date = date; this.battery = battery; this.charging = charging; this.wifi = wifi;
        invalidate();
    }

    // ---- geometry (dp) -------------------------------------------------------------------------------------------
    private static final float SIDE = 48, HEADER = 92, ROW_TITLE = 40, ROW_GAP = 20, BIG_W = 256, BIG_H = 144,
            SHELF_W = 108, SHELF_H = 144, GAP = 16, DOCK_H = 72, DOCK_ICON = 48, DOCK_BOTTOM = 20;

    private float cardW(Row r) { return (r.big ? BIG_W : SHELF_W) * d.dp; }
    private float cardH(Row r) { return (r.big ? BIG_H : SHELF_H) * d.dp; }
    private float rowHeight(Row r) { return (ROW_TITLE + ROW_GAP) * d.dp + cardH(r) + (r.big ? 0 : 24 * d.dp); }
    private float rowTop(int i) {
        float y = HEADER * d.dp;
        for (int k = 0; k < i; k++) y += rowHeight(rows.get(k));
        return y;
    }
    private float dockTop() { return getHeight() - (DOCK_BOTTOM + DOCK_H) * d.dp; }
    private float dockLeft() {
        float w = dockWidth();
        return (getWidth() - w) / 2f;
    }
    private float dockWidth() { return (dock.size() * (DOCK_ICON + 16) + 16) * d.dp; }

    /** the focused item's rectangle on screen, into out[0..3]; false if none */
    private boolean focusRect(float[] out, boolean target) {
        if (row < rows.size()) {
            Row r = rows.get(row);
            float sx = target ? rowScroll[row].target : rowScroll[row].value, sy = target ? scrollY.target : scrollY.value;
            float x = SIDE * d.dp + col * (cardW(r) + GAP * d.dp) - sx;
            float y = rowTop(row) + ROW_TITLE * d.dp - sy;
            out[0] = x; out[1] = y; out[2] = x + cardW(r); out[3] = y + cardH(r);
            return true;
        }
        if (dock.isEmpty()) return false;
        float x = dockLeft() + (16 + col * (DOCK_ICON + 16)) * d.dp, y = dockTop() + (DOCK_H - DOCK_ICON) / 2f * d.dp;
        out[0] = x; out[1] = y; out[2] = x + DOCK_ICON * d.dp; out[3] = y + DOCK_ICON * d.dp;
        return true;
    }

    private final float[] fr = new float[4];

    private void clampFocus() {
        int n = rows.size();
        if (row > n || (row == n && dock.isEmpty())) row = Math.max(0, n - 1);
        int count = row < n ? rows.get(row).tiles.size() : dock.size();
        col = Math.max(0, Math.min(col, count - 1));
    }

    /** focus moved: scroll targets so it is in view, the ring and the growth on their springs */
    private void focusChanged(boolean animate) {
        clampFocus();
        if (row < rows.size()) {
            Row r = rows.get(row);
            float step = cardW(r) + GAP * d.dp, viewW = getWidth() - 2 * SIDE * d.dp;
            float want = rowScroll[row].target, x = col * step;
            if (x - want > viewW - cardW(r)) want = x - (viewW - cardW(r));
            if (x - want < 0) want = x;
            rowScroll[row].to(Math.max(0, want));
            float top = rowTop(row) - HEADER * d.dp, avail = dockTop() - HEADER * d.dp;
            float wantY = scrollY.target;
            if (top - wantY < 0) wantY = top;
            if (top + rowHeight(r) - wantY > avail) wantY = top + rowHeight(r) - avail;
            scrollY.to(Math.max(0, wantY));
        }
        if (focusRect(fr, true)) {
            if (!ringPlaced || !animate) {
                ringX.snap(fr[0]); ringY.snap(fr[1]); ringW.snap(fr[2] - fr[0]); ringH.snap(fr[3] - fr[1]);
                ringPlaced = true;
            } else {
                ringX.to(fr[0]); ringY.to(fr[1]); ringW.to(fr[2] - fr[0]); ringH.to(fr[3] - fr[1]);
            }
            grow.snap(0);
            grow.to(1);
            ringAlpha.to(1);
        }
        if (listener != null) { Tile t = focusedTile(); if (t != null) listener.focused(t); }
        invalidate();
    }

    public Tile focusedTile() {
        if (row < rows.size()) { List<Tile> l = rows.get(row).tiles; return col < l.size() ? l.get(col) : null; }
        return col < dock.size() ? dock.get(col) : null;
    }

    // ---- input -------------------------------------------------------------------------------------------------
    @Override
    public boolean onKeyDown(int code, KeyEvent e) {
        int n = rows.size();
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_LEFT: if (col > 0) { col--; focusChanged(true); } return true;
            case KeyEvent.KEYCODE_DPAD_RIGHT: col++; focusChanged(true); return true;
            case KeyEvent.KEYCODE_DPAD_UP:
                if (row > 0) { colOf[row] = col; row--; col = colOf[row]; focusChanged(true); }
                return true;
            case KeyEvent.KEYCODE_DPAD_DOWN:
                if (row < n - 1 || (row == n - 1 && !dock.isEmpty())) { colOf[row] = col; row++; col = colOf[row]; focusChanged(true); }
                return true;
            case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_ENTER: case KeyEvent.KEYCODE_DPAD_CENTER:
                Tile t = focusedTile();
                if (t != null && listener != null) listener.open(t, row < n ? row : -1);
                return true;
            case KeyEvent.KEYCODE_BUTTON_L1: case KeyEvent.KEYCODE_PAGE_UP:
                if (row > 0) { colOf[row] = col; row = 0; col = colOf[0]; focusChanged(true); }
                return true;
            case KeyEvent.KEYCODE_BUTTON_R1: case KeyEvent.KEYCODE_PAGE_DOWN:
                if (!dock.isEmpty() || n > 0) { colOf[Math.min(row, colOf.length - 1)] = col; row = dock.isEmpty() ? n - 1 : n; col = 0; focusChanged(true); }
                return true;
        }
        return super.onKeyDown(code, e);
    }

    private float downX, downY;

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: downX = e.getX(); downY = e.getY(); return true;
            case MotionEvent.ACTION_UP:
                if (Math.abs(e.getX() - downX) > 16 * d.dp || Math.abs(e.getY() - downY) > 16 * d.dp) {
                    // a swipe: the row under the finger (or the page) moves by the swipe
                    swipe(downX, downY, e.getX() - downX, e.getY() - downY);
                    return true;
                }
                int[] hit = hit(e.getX(), e.getY());
                if (hit != null) {
                    boolean same = hit[0] == row && hit[1] == col;
                    row = hit[0]; col = hit[1];
                    focusChanged(true);
                    Tile t = focusedTile();
                    if (t != null && listener != null && (same || true)) listener.open(t, row < rows.size() ? row : -1);
                }
                return true;
        }
        return true;
    }

    private void swipe(float x, float y, float dx, float dy) {
        if (Math.abs(dy) > Math.abs(dx)) {
            float max = Math.max(0, rowTop(rows.size()) - dockTop());
            scrollY.to(Math.max(0, Math.min(max, scrollY.target - dy)));
        } else {
            int[] h = hit(x, y);
            if (h == null || h[0] >= rows.size()) return;
            Row r = rows.get(h[0]);
            float max = Math.max(0, r.tiles.size() * (cardW(r) + GAP * d.dp) - (getWidth() - 2 * SIDE * d.dp));
            rowScroll[h[0]].to(Math.max(0, Math.min(max, rowScroll[h[0]].target - dx)));
        }
        ringAlpha.to(0);	// (touch: no focus ring until a key moves it again)
        invalidate();
    }

    private int[] hit(float x, float y) {
        if (!dock.isEmpty() && y >= dockTop()) {
            int c = (int) ((x - dockLeft() - 8 * d.dp) / ((DOCK_ICON + 16) * d.dp));
            return c >= 0 && c < dock.size() ? new int[] { rows.size(), c } : null;
        }
        for (int i = 0; i < rows.size(); i++) {
            Row r = rows.get(i);
            float top = rowTop(i) + ROW_TITLE * d.dp - scrollY.value;
            if (y < top || y > top + cardH(r)) continue;
            int c = (int) ((x - SIDE * d.dp + rowScroll[i].value) / (cardW(r) + GAP * d.dp));
            if (c >= 0 && c < r.tiles.size()) return new int[] { i, c };
        }
        return null;
    }

    // ---- drawing -----------------------------------------------------------------------------------------------
    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) { focusChanged(false); }

    @Override
    protected void onDraw(Canvas c) {
        long now = System.nanoTime();
        float dt = lastFrame == 0 ? 0f : (now - lastFrame) / 1e9f;
        lastFrame = now;
        boolean moving = scrollY.step(dt);
        for (Spring s : rowScroll) moving |= s.step(dt);
        moving |= ringX.step(dt) | ringY.step(dt) | ringW.step(dt) | ringH.step(dt) | grow.step(dt) | ringAlpha.step(dt);

        Tokens t = d.t;
        c.drawColor(t.surface);
        float W = getWidth(), dp = d.dp;

        // rows (clipped under the header and above the dock)
        int save = c.save();
        c.clipRect(0, HEADER * dp - 8 * dp, W, dock.isEmpty() ? getHeight() : dockTop() - 4 * dp);
        for (int i = 0; i < rows.size(); i++) {
            Row r = rows.get(i);
            float top = rowTop(i) - scrollY.value;
            if (top > getHeight() || top + rowHeight(r) < 0) continue;
            d.label(c, r.title, SIDE * dp, top + 26 * dp, Tokens.TITLE_LARGE, d.regular, t.onSurface);
            float cw = cardW(r), ch = cardH(r), y = top + ROW_TITLE * dp;
            float x0 = SIDE * dp - rowScroll[i].value;
            for (int k = 0; k < r.tiles.size(); k++) {
                float x = x0 + k * (cw + GAP * dp);
                if (x > W || x + cw < 0) continue;
                boolean focused = i == row && k == col && ringAlpha.target > 0;
                drawCard(c, r, r.tiles.get(k), x, y, cw, ch, focused ? grow.value : 0f);
            }
        }
        c.restoreToCount(save);

        // the focus ring over the rows (it glides between items on its own springs)
        if (row < rows.size() && ringPlaced) {
            float g = grow.value, sw = ringW.value * (1 + (Tokens.FOCUS_SCALE - 1) * g), sh = ringH.value * (1 + (Tokens.FOCUS_SCALE - 1) * g);
            float cx = ringX.value + ringW.value / 2, cy = ringY.value + ringH.value / 2;
            float rad = (Tokens.CARD + (Tokens.CARD_FOCUSED - Tokens.CARD) * g) * dp;
            save = c.save();
            c.clipRect(0, HEADER * dp - 12 * dp, W, dock.isEmpty() ? getHeight() : dockTop());
            d.focusRing(c, cx - sw / 2, cy - sh / 2, cx + sw / 2, cy + sh / 2, rad, ringAlpha.value);
            c.restoreToCount(save);
        }

        drawHeader(c);
        drawDock(c);

        if (moving) postInvalidateOnAnimation();
        else lastFrame = 0;
    }

    private void drawCard(Canvas c, Row r, Tile tile, float x, float y, float w, float h, float g) {
        float dp = d.dp, s = 1 + (Tokens.FOCUS_SCALE - 1) * g;
        float cx = x + w / 2, cy = y + h / 2, hw = w * s / 2, hh = h * s / 2;
        float rad = (Tokens.CARD + (Tokens.CARD_FOCUSED - Tokens.CARD) * g) * dp;
        d.card(c, tile, cx - hw, cy - hh, cx + hw, cy + hh, rad, true);
        if (r.big && tile.image != null) {
            // the title on a scrim strip at the card's foot, as Android's media cards
            d.round(c, cx - hw, cy + hh - 44 * dp, cx + hw, cy + hh, 0, Draw.withAlpha(d.t.scrim, 0.55f));
            d.text.setTypeface(d.medium);
            d.text.setTextSize(Tokens.TITLE_MEDIUM * d.sp);
            d.text.setColor(0xFFFFFFFF);
            d.textIn(c, tile, cx - hw + 14 * dp, cy + hh - 16 * dp, 2 * hw - 28 * dp);
        }
        if (r.big && tile.subtitle != null) {
            d.label(c, tile.subtitle, x, y + h + 0, 0, d.regular, 0);	// (no-op size 0: subtitle below big cards is not drawn)
        }
        if (!r.big) {
            // the game's name under its box, in the label style
            d.text.setTypeface(g > 0.5f ? d.medium : d.regular);
            d.text.setTextSize(Tokens.LABEL_LARGE * d.sp);
            d.text.setColor(g > 0.5f ? d.t.onSurface : d.t.onSurfaceVariant);
            if (tile.image != null) d.textIn(c, tile, x, y + h + 18 * dp + (hh - h / 2), w);
        }
    }

    private void drawHeader(Canvas c) {
        Tokens t = d.t;
        float dp = d.dp, W = getWidth();
        c.save();
        c.clipRect(0, 0, W, HEADER * dp - 8 * dp);
        c.drawColor(t.surface);
        c.restore();
        d.label(c, time, SIDE * dp, 58 * dp, Tokens.DISPLAY_SMALL, d.regular, t.onSurface);
        float tw = d.width(time, Tokens.DISPLAY_SMALL, d.regular);
        d.label(c, date, SIDE * dp + tw + 16 * dp, 58 * dp, Tokens.TITLE_MEDIUM, d.regular, t.onSurfaceVariant);
        // the status pill: Wi-Fi, battery glyph and percent
        String pct = battery >= 0 ? battery + "%" : "";
        float pw = (20 + 22 + 12 + 34 + 8) * dp + d.width(pct, Tokens.LABEL_LARGE, d.medium) + 16 * dp;
        float px = W - SIDE * dp - pw, py = 28 * dp, ph = 40 * dp;
        d.round(c, px, py, px + pw, py + ph, Tokens.PILL, t.surfaceContainerHigh);
        d.wifi(c, px + 28 * dp, py + 29 * dp, 18 * dp, wifi, t.onSurface);
        d.battery(c, px + 52 * dp, py + ph / 2, 13 * dp, Math.max(battery, 0), charging, t.onSurface);
        d.label(c, pct, px + 52 * dp + 34 * dp, py + 26 * dp, Tokens.LABEL_LARGE, d.medium, t.onSurface);
    }

    private void drawDock(Canvas c) {
        if (dock.isEmpty()) return;
        Tokens t = d.t;
        float dp = d.dp, x = dockLeft(), y = dockTop(), w = dockWidth(), h = DOCK_H * dp;
        d.round(c, x, y, x + w, y + h, Tokens.CONTAINER * dp, t.surfaceContainerHigh);
        for (int i = 0; i < dock.size(); i++) {
            Tile tile = dock.get(i);
            float ix = x + (16 + i * (DOCK_ICON + 16)) * dp, iy = y + (DOCK_H - DOCK_ICON) / 2f * dp, s = DOCK_ICON * dp;
            boolean focused = row == rows.size() && i == col && ringAlpha.target > 0;
            float g = focused ? grow.value : 0, grown = s * (1 + 0.1f * g), off = (grown - s) / 2;
            if (tile.image != null) {
                d.card(c, tile, ix - off, iy - off, ix + s + off, iy + s + off, grown / 2, false);
            } else {
                d.round(c, ix - off, iy - off, ix + s + off, iy + s + off, Tokens.PILL, t.secondaryContainer);
                String l = tile.title == null || tile.title.isEmpty() ? "?" : tile.title.substring(0, 1);
                float lw = d.width(l, Tokens.TITLE_LARGE, d.medium);
                d.label(c, l, ix + s / 2 - lw / 2, iy + s / 2 + 8 * dp, Tokens.TITLE_LARGE, d.medium, t.onSecondaryContainer);
            }
            if (focused) d.focusRing(c, ix - off, iy - off, ix + s + off, iy + s + off, Tokens.PILL, ringAlpha.value);
        }
    }
}
