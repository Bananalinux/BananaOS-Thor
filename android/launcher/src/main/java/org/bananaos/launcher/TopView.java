package org.bananaos.launcher;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.os.SystemClock;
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
        /** how many games the shelf has, as its header says it ("12 games"); null for the row of games played last */
        public final String count;
        float titleW = -1;	// (the title's width, measured once)
        public Row(String title, boolean big, List<Tile> tiles) {
            this.title = title; this.big = big; this.tiles = tiles;
            count = big ? null : tiles.size() == 1 ? "1 game" : tiles.size() + " games";
        }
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
    // the hero: the focused tile's name, facts and action over a backdrop tinted with its picture's color
    private final Spring heroIn = new Spring(1, Tokens.EFFECTS_SLOW), tint = new Spring(1, Tokens.EFFECTS_SLOW);
    private final Spring dockUp = new Spring(0, Tokens.SPATIAL_DEFAULT);
    private Tile heroTile;
    private int tintFrom, tintTo;
    private float actionRight;	// (the action pill's right edge, for a tap)
    private String place = "";	// ("3 / 12": where the focus is in its row; made when it moves, not per frame)
    private final Paint glowAcross, glowDown, fadeDown;
    // the hero's picture: the focused game's screenshot and the one it replaces, crossfading (never more than two)
    private Bitmap backNow, backPrev;
    private final Spring backIn = new Spring(1, Tokens.EFFECTS_SLOW);
    private boolean ringPlaced;
    private long lastFrame;

    // status, set by the activity (once a minute, and on battery or Wi-Fi changes)
    private String time = "", date = "";
    private int battery = -1, wifi = -1;
    private boolean charging;
    private String pct = "";	// (made when the status changes, not per frame)

    public TopView(Context c, Tokens t, float density) {
        super(c);
        d = new Draw(t, density, 1f);
        tintFrom = tintTo = t.surface;
        // the hero's backdrop fades into the surface to the right and downwards; the rows fade out above the dock
        int clear = Draw.withAlpha(t.surface, 0f);
        glowAcross = Draw.gradient(1, 0, new int[] { clear, Draw.withAlpha(t.surface, 0.7f) }, new float[] { 0f, 1f });
        glowDown = Draw.gradient(0, 1, new int[] { clear, Draw.withAlpha(t.surface, 0.55f), t.surface }, new float[] { 0f, 0.5f, 1f });
        fadeDown = Draw.gradient(0, 1, new int[] { clear, t.surface }, new float[] { 0f, 1f });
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

    /**
     * The hero's picture: the focused game's screenshot, decoded by the activity once the focus has rested (null:
     * none, the color tint alone). It fades in over the one before, which is recycled once it is out: the view
     * owns the bitmaps it is given, at most two at a time.
     */
    public void setBackdrop(Bitmap b) {
        if (b == backNow) return;
        if (backPrev != null) backPrev.recycle();
        backPrev = backNow;
        backNow = b;
        backIn.snap(0);
        backIn.to(1);
        invalidate();
    }

    public void setStatus(String time, String date, int battery, boolean charging, int wifi) {
        this.time = time; this.date = date; this.battery = battery; this.charging = charging; this.wifi = wifi;
        pct = battery >= 0 ? battery + "%" : "";
        invalidate();
    }

    // ---- geometry (dp, on the 8dp grid) ----------------------------------------------------------------------------
    // the header: the clock's baseline, the status pill; the hero: its title's baseline, the action row; the rows
    // (at rest the hero, the row of games played last and one whole shelf of covers fit the 540dp of the panel)
    /** the hero's height for a backdrop, in dp: the activity decodes a screenshot no larger than the view by this */
    public static final float BACKDROP_H = 320;
    private static final float SIDE = 48, CLOCK_BASE = 44, PILL_TOP = 16, PILL_H = 40, HERO_BASE = 112, ACTION_TOP = 128,
            ACTION_H = 40, CHIP_H = 32, HEADER = 176, GLOW_H = BACKDROP_H, ROW_TITLE = 44, ROW_BASE = 27, BIG_W = 256, BIG_H = 128,
            BIG_FOOT = 12, SHELF_W = 96, SHELF_H = 128, SHELF_FOOT = 56, GAP = 16, DOCK_H = 64, DOCK_ICON = 44,
            DOCK_BOTTOM = 16;

    private float cardW(Row r) { return (r.big ? BIG_W : SHELF_W) * d.dp; }
    private float cardH(Row r) { return (r.big ? BIG_H : SHELF_H) * d.dp; }
    private float rowHeight(Row r) { return ROW_TITLE * d.dp + cardH(r) + (r.big ? BIG_FOOT : SHELF_FOOT) * d.dp; }
    private float rowTop(int i) {
        float y = HEADER * d.dp;
        for (int k = 0; k < i; k++) y += rowHeight(rows.get(k));
        return y;
    }
    /** the dock's top when it is up; it waits below the screen's edge until the focus goes to it (dockUp) */
    private float dockTop() { return getHeight() - (DOCK_BOTTOM + DOCK_H) * d.dp; }
    private float dockDrop() { return (1 - dockUp.value) * (DOCK_BOTTOM + DOCK_H + 8) * d.dp; }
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
            // the focused row sits right under the hero, the next one showing its head above the dock
            float wantY = rowTop(row) - HEADER * d.dp;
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
        dockUp.to(row == rows.size() && !dock.isEmpty() ? 1 : 0);
        if (!animate) dockUp.snap(dockUp.target);
        Tile now = focusedTile();
        int count = row < rows.size() ? rows.get(row).tiles.size() : dock.size();
        place = now == null || count < 2 ? "" : (col + 1) + " / " + count;
        if (now != heroTile) {
            // the hero: its text comes in again, and the backdrop goes from the color it shows to the new picture's
            heroTile = now;
            tintFrom = Draw.mix(tintFrom, tintTo, tint.value);
            tintTo = now == null ? d.t.surface : Draw.tint(d.t.surface, now.average != 0 ? now.average : d.container(now));
            tint.snap(0);
            tint.to(1);
            heroIn.snap(animate ? 0 : 1);
            heroIn.to(1);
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
                if (e.getY() >= ACTION_TOP * d.dp && e.getY() <= (ACTION_TOP + ACTION_H) * d.dp && e.getX() >= SIDE * d.dp
                        && e.getX() <= actionRight) {
                    // the hero's action pill: what A does
                    Tile f = focusedTile();
                    if (f != null && listener != null) listener.open(f, row < rows.size() ? row : -1);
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
            float max = rows.isEmpty() ? 0 : rowTop(rows.size() - 1) - HEADER * d.dp;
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
        if (!dock.isEmpty() && dockUp.target == 0) {
            // the dock is down: a tap on its handle at the foot of the screen brings it up
            if (y >= getHeight() - 28 * d.dp && Math.abs(x - getWidth() / 2f) < 80 * d.dp) return new int[] { rows.size(), Math.min(colOf[rows.size()], dock.size() - 1) };
        } else if (!dock.isEmpty() && y >= dockTop()) {
            int c = (int) ((x - dockLeft() - 8 * d.dp) / ((DOCK_ICON + 16) * d.dp));
            return c >= 0 && c < dock.size() ? new int[] { rows.size(), c } : null;
        }
        if (y < HEADER * d.dp) return null;	// (the hero: rows scrolled under it take no taps)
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
        long now = SystemClock.elapsedRealtimeNanos();
        float dt = lastFrame == 0 ? 0f : (now - lastFrame) / 1e9f;
        lastFrame = now;
        boolean moving = scrollY.step(dt);
        for (Spring s : rowScroll) moving |= s.step(dt);
        moving |= ringX.step(dt) | ringY.step(dt) | ringW.step(dt) | ringH.step(dt) | grow.step(dt) | ringAlpha.step(dt)
                | heroIn.step(dt) | tint.step(dt) | dockUp.step(dt) | backIn.step(dt);

        Tokens t = d.t;
        float W = getWidth(), H = getHeight(), dp = d.dp;
        c.drawColor(t.surface);
        // the backdrop: the focused picture's color behind the hero, fading into the surface (gradients, no blur),
        // and over it on the right the game's screenshot when it has one, rising out of the tint from its left edge
        int glow = Draw.mix(tintFrom, tintTo, tint.value);
        boolean pictures = backNow != null || backPrev != null;
        if (glow != t.surface) {
            d.fill.setColor(glow);
            c.drawRect(0, 0, W, GLOW_H * dp, d.fill);
            d.unit(c, glowAcross, 0, 0, W, GLOW_H * dp);
        }
        if (pictures) {
            float l = W * Tokens.BACKDROP_LEFT, b = GLOW_H * dp, v = backIn.value;
            if (backPrev != null) d.picture(c, backPrev, l, 0, W, b, (1 - v) * Tokens.BACKDROP_ALPHA, Tokens.BACKDROP_RAMP);
            if (backNow != null) d.picture(c, backNow, l, 0, W, b, v * Tokens.BACKDROP_ALPHA, Tokens.BACKDROP_RAMP);
            if (backPrev != null && !backIn.moving()) { backPrev.recycle(); backPrev = null; }
        }
        if (glow != t.surface || pictures) d.unit(c, glowDown, 0, 0, W, GLOW_H * dp);

        // rows (clipped under the hero)
        float rowsBottom = H;
        int save = c.save();
        c.clipRect(0, HEADER * dp, W, rowsBottom);
        for (int i = 0; i < rows.size(); i++) {
            Row r = rows.get(i);
            float top = rowTop(i) - scrollY.value;
            if (top > H || top + rowHeight(r) < 0) continue;
            boolean here = i == row;
            if (r.titleW < 0) r.titleW = d.width(r.title, Tokens.TITLE_LARGE, d.regular);
            d.label(c, r.title, SIDE * dp, top + ROW_BASE * dp, Tokens.TITLE_LARGE, d.regular, here ? t.onSurface : t.onSurfaceVariant);
            if (r.count != null) d.label(c, r.count, SIDE * dp + r.titleW + 12 * dp, top + ROW_BASE * dp, Tokens.LABEL_LARGE, d.medium, t.onSurfaceVariant);
            float cw = cardW(r), ch = cardH(r), y = top + ROW_TITLE * dp;
            float x0 = SIDE * dp - rowScroll[i].value;
            int lit = here && ringAlpha.target > 0 ? col : -1;
            for (int k = 0; k < r.tiles.size(); k++) {
                float x = x0 + k * (cw + GAP * dp);
                if (x > W) break;
                if (x + cw < 0 || k == lit) continue;
                drawCard(c, r, r.tiles.get(k), x, y, cw, ch, 0f);
            }
            // (the focused card last: it grows over its neighbours, on a shadow)
            if (lit >= 0 && lit < r.tiles.size()) drawCard(c, r, r.tiles.get(lit), x0 + lit * (cw + GAP * dp), y, cw, ch, grow.value);
        }
        c.restoreToCount(save);

        // the focus ring over the rows (it glides between items on its own springs)
        if (row < rows.size() && ringPlaced) {
            float g = grow.value, sw = ringW.value * (1 + (Tokens.FOCUS_SCALE - 1) * g), sh = ringH.value * (1 + (Tokens.FOCUS_SCALE - 1) * g);
            float cx = ringX.value + ringW.value / 2, cy = ringY.value + ringH.value / 2;
            float rad = (Tokens.CARD + (Tokens.CARD_FOCUSED - Tokens.CARD) * g) * dp;
            save = c.save();
            c.clipRect(0, HEADER * dp, W, rowsBottom);
            d.focusRing(c, cx - sw / 2, cy - sh / 2, cx + sw / 2, cy + sh / 2, rad, ringAlpha.value);
            c.restoreToCount(save);
        }
        // the rows fade out above the dock instead of ending at an edge
        if (!dock.isEmpty() && dockUp.value > 0.01f) {
            float top = dockTop() + dockDrop() - 24 * dp;
            d.unit(c, fadeDown, 0, top, W, top + 40 * dp);
            d.fill.setColor(t.surface);
            c.drawRect(0, top + 40 * dp, W, H, d.fill);
        }

        if (rows.isEmpty()) drawEmpty(c);
        drawHeader(c);
        drawHero(c);
        drawDock(c);

        if (moving) postInvalidateOnAnimation();
        else lastFrame = 0;
    }

    private void drawCard(Canvas c, Row r, Tile tile, float x, float y, float w, float h, float g) {
        Tokens t = d.t;
        float dp = d.dp, s = 1 + (Tokens.FOCUS_SCALE - 1) * g;
        float cx = x + w / 2, cy = y + h / 2, hw = w * s / 2, hh = h * s / 2;
        float l = cx - hw, tp = cy - hh, rt = cx + hw, b = cy + hh;
        float rad = (Tokens.CARD + (Tokens.CARD_FOCUSED - Tokens.CARD) * g) * dp;
        d.shadow(c, l, tp, rt, b, rad, g);
        if (r.big) {
            // 16:9: the picture under a scrim with the title and the system, or the plate with the same
            boolean art = tile.image != null;
            if (art && tile.image.getWidth() < 1.45f * tile.image.getHeight()) {
                // box art, not a wide picture: the whole cover at the left on its own dark tone, the name beside it
                float m = 12 * dp, ih = b - tp - 2 * m, iw = Math.min(ih * tile.image.getWidth() / tile.image.getHeight(), (rt - l) * 0.42f);
                d.round(c, l, tp, rt, b, rad, d.around(tile));
                d.art(c, tile, l + m, tp + m, l + m + iw, b - m, Math.max(Tokens.CORNER_SMALL * dp, rad - m), 0);
                // (the text is laid out for the card at rest: its width must not change while the card grows)
                float iw0 = Math.min((h - 2 * m) * tile.image.getWidth() / tile.image.getHeight(), w * 0.42f);
                float tx = l + m + iw + 12 * dp, tw = w - 2 * m - iw0 - 12 * dp;
                d.text.setTypeface(d.medium);
                d.text.setTextSize(Tokens.TITLE_MEDIUM * d.sp);
                d.text.setColor(t.onSurface);
                d.lines(tile, tw);
                c.drawText(tile.line1, tx, tp + m + 20 * dp, d.text);
                if (tile.line2 != null) c.drawText(tile.line2, tx, tp + m + 42 * dp, d.text);
                if (tile.subtitle != null) d.label(c, tile.subtitle, tx, b - m - 6 * dp, Tokens.LABEL_MEDIUM, d.medium, t.onSurfaceVariant);
                return;
            }
            if (art) d.art(c, tile, l, tp, rt, b, rad, 80 * dp);
            else d.plate(c, tile, l, tp, rt, b, rad, cx, tp + (b - tp) * 0.36f, 56 * dp);
            float pad = 16 * dp;
            d.text.setTypeface(d.medium);
            d.text.setTextSize(Tokens.TITLE_MEDIUM * d.sp);
            d.text.setColor(art ? 0xFFFFFFFF : d.onContainer(tile));
            d.textIn(c, tile, l + pad, b - (tile.subtitle != null ? 32 : 16) * dp, w - 2 * pad);
            if (tile.subtitle != null)
                d.label(c, tile.subtitle, l + pad, b - 14 * dp, Tokens.LABEL_MEDIUM, d.medium,
                        art ? 0xD9FFFFFF : Draw.withAlpha(d.onContainer(tile), 0.85f));
            return;
        }
        // 3:4 box art, or the plate; the name under it on up to two lines
        if (tile.image != null) d.cover(c, tile, l, tp, rt, b, rad);
        else d.plate(c, tile, l, tp, rt, b, rad, cx, cy, 56 * dp);
        d.text.setTypeface(d.medium);
        d.text.setTextSize(Tokens.LABEL_LARGE * d.sp);
        d.lines(tile, w);
        boolean on = g > 0.5f;
        if (!on) d.text.setTypeface(d.regular);
        d.text.setColor(on ? t.onSurface : t.onSurfaceVariant);
        float ty = y + h + 28 * dp;	// (clear of the grown card's ring)
        c.drawText(tile.line1, x, ty, d.text);
        if (tile.line2 != null) c.drawText(tile.line2, x, ty + 18 * dp, d.text);
    }

    private void drawHeader(Canvas c) {
        Tokens t = d.t;
        float dp = d.dp, W = getWidth();
        d.label(c, time, SIDE * dp, CLOCK_BASE * dp, Tokens.HEADLINE_SMALL, d.medium, t.onSurface);
        float tw = d.width(time, Tokens.HEADLINE_SMALL, d.medium);
        d.label(c, date, SIDE * dp + tw + 12 * dp, CLOCK_BASE * dp, Tokens.TITLE_MEDIUM, d.regular, t.onSurfaceVariant);
        // the status pill: Wi-Fi, battery glyph and percent
        String pct = this.pct;
        float pw = (16 + 22 + 12 + 26 + 8 + 16) * dp + d.width(pct, Tokens.LABEL_LARGE, d.medium);
        float px = W - SIDE * dp - pw, py = PILL_TOP * dp, ph = PILL_H * dp;
        d.round(c, px, py, px + pw, py + ph, Tokens.PILL, t.surfaceContainerHigh);
        d.wifi(c, px + 27 * dp, py + 29 * dp, 18 * dp, wifi, t.onSurface);
        d.battery(c, px + 50 * dp, py + ph / 2, 13 * dp, Math.max(battery, 0), charging, t.onSurface);
        d.label(c, pct, px + 84 * dp, py + 25 * dp, Tokens.LABEL_LARGE, d.medium, t.onSurface);
    }

    /** the hero: the focused tile's name in the display size, then what A does and its facts as chips */
    private void drawHero(Canvas c) {
        Tile f = heroTile;
        if (f == null) return;
        Tokens t = d.t;
        float dp = d.dp, a = heroIn.value, x = SIDE * dp + (1 - a) * 16 * dp, avail = getWidth() - 2 * SIDE * dp;
        d.text.setTypeface(d.medium);
        if (f.heroFor != avail || f.hero == null) {
            // the display size, or the headline size for a name too long for it (then cut)
            f.heroSize = Tokens.DISPLAY_MEDIUM;
            d.text.setTextSize(f.heroSize * d.sp);
            String s = f.title == null ? "" : f.title;
            if (d.text.measureText(s) > avail) { f.heroSize = Tokens.HEADLINE_LARGE; d.text.setTextSize(f.heroSize * d.sp); }
            f.hero = d.cut(s, avail);
            f.heroFor = avail;
        }
        d.label(c, f.hero, x, HERO_BASE * dp, f.heroSize, d.medium, Draw.withAlpha(t.onSurface, a));

        // the action: a filled pill with the button that does it (a tap on it does the same)
        String action = row < rows.size() ? "Play" : "Open";
        float y = ACTION_TOP * dp, h = ACTION_H * dp, lw = d.width(action, Tokens.TITLE_MEDIUM, d.medium);
        float pw = 8 * dp + 24 * dp + 8 * dp + lw + 20 * dp;
        d.round(c, x, y, x + pw, y + h, Tokens.PILL, Draw.withAlpha(t.primary, a));
        d.button(c, "A", x + 8 * dp, y + h / 2, 24 * dp, Draw.withAlpha(t.onPrimary, a), t.primary);
        d.label(c, action, x + 40 * dp, y + h / 2 + 5.5f * dp, Tokens.TITLE_MEDIUM, d.medium, Draw.withAlpha(t.onPrimary, a));
        actionRight = x + pw;
        float cx = x + pw + 12 * dp, cy = y + (ACTION_H - CHIP_H) / 2 * dp;
        int chip = Draw.withAlpha(t.onSurface, 0.12f * a), on = Draw.withAlpha(t.onSurface, a);
        String sub = f.subtitle != null ? f.subtitle : row < rows.size() ? rows.get(row).title : "App";
        cx += d.chip(c, sub, cx, cy, CHIP_H * dp, chip, on) + 8 * dp;
        if (f.meta != null) d.chip(c, f.meta, cx, cy, CHIP_H * dp, chip, on);
        // where the focus is in its row, at the right
        String place = this.place;
        d.label(c, place, getWidth() - SIDE * dp - d.width(place, Tokens.LABEL_LARGE, d.medium), y + h / 2 + 5 * dp,
                Tokens.LABEL_LARGE, d.medium, t.onSurfaceVariant);
    }

    /** no games yet: a quiet panel where the shelves will be, saying where games go */
    private void drawEmpty(Canvas c) {
        Tokens t = d.t;
        float dp = d.dp, l = SIDE * dp, tp = (HEADER + 16) * dp, rt = getWidth() - SIDE * dp;
        float b = (dock.isEmpty() ? getHeight() : dockTop()) - 24 * dp, cx = (l + rt) / 2, cy = (tp + b) / 2;
        d.round(c, l, tp, rt, b, Tokens.CONTAINER * dp, t.surfaceContainerLow);
        d.outline(c, l, tp, rt, b, Tokens.CONTAINER * dp, dp, t.outlineVariant);
        d.fill.setColor(t.surfaceContainerHighest);
        c.drawCircle(cx, cy - 44 * dp, 32 * dp, d.fill);
        d.stack(c, cx, cy - 44 * dp, 44 * dp, t.primary);
        String a = "No games yet", s = "Copy games to the roms folder on the SD card or the internal storage: one folder per system.";
        d.label(c, a, cx - d.width(a, Tokens.TITLE_LARGE, d.regular) / 2, cy + 22 * dp, Tokens.TITLE_LARGE, d.regular, t.onSurface);
        d.label(c, s, cx - d.width(s, Tokens.BODY_LARGE, d.regular) / 2, cy + 50 * dp, Tokens.BODY_LARGE, d.regular, t.onSurfaceVariant);
    }

    private void drawDock(Canvas c) {
        if (dock.isEmpty()) return;
        Tokens t = d.t;
        float dp = d.dp, x = dockLeft(), y = dockTop() + dockDrop(), w = dockWidth(), h = DOCK_H * dp;
        if (dockUp.value < 0.99f) {
            // down: a handle at the foot of the screen says it is there (R1, down from the last shelf, or a tap)
            float hw = 40 * dp, hy = getHeight() - 10 * dp;
            d.round(c, getWidth() / 2f - hw / 2, hy - 2 * dp, getWidth() / 2f + hw / 2, hy + 2 * dp, Tokens.PILL,
                    Draw.withAlpha(t.outline, 1 - dockUp.value));
        }
        if (y >= getHeight()) return;
        d.round(c, x, y, x + w, y + h, Tokens.PILL, t.surfaceContainerHigh);
        d.outline(c, x, y, x + w, y + h, Tokens.PILL, dp, t.outlineVariant);
        for (int i = 0; i < dock.size(); i++) {
            Tile tile = dock.get(i);
            float ix = x + (16 + i * (DOCK_ICON + 16)) * dp, iy = y + (DOCK_H - DOCK_ICON) / 2f * dp, s = DOCK_ICON * dp;
            boolean focused = row == rows.size() && i == col && ringAlpha.target > 0;
            float g = focused ? grow.value : 0, grown = s * (1 + 0.12f * g), off = (grown - s) / 2;
            if (tile.image != null) d.art(c, tile, ix - off, iy - off, ix + s + off, iy + s + off, grown / 2, 0);
            else d.plate(c, tile, ix - off, iy - off, ix + s + off, iy + s + off, grown / 2, ix + s / 2, iy + s / 2, grown);
            if (focused) d.focusRing(c, ix - off, iy - off, ix + s + off, iy + s + off, Tokens.PILL, ringAlpha.value);
        }
    }
}
