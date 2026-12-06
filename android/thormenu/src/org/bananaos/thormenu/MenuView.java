package org.bananaos.thormenu;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;

import java.util.List;

/**
 * The menu, drawn by one view: the tabs and the statistics line at the top, the current tab's rows, and the bar of
 * actions at the bottom (Return to game, Home, Screenshot, Close game). One view and a canvas rather than a tree of
 * widgets: nothing to inflate or lay out when it opens (it is built once and reused), a redraw is a few dozen text
 * and rectangle draws, and onDraw allocates nothing (every string is made when its value changes; Paint and RectF
 * are fields).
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
    private final float dp;
    private String[] tabs = new String[0];
    private List<Row>[] rows;
    private int tab, sel;           // sel: a row index, or rows.size() + i for bar button i
    private float scroll;
    private String stats = "", title = "";
    private Drawable[] icons;       // per row of the current tab, or null

    private final Paint bg = new Paint(), panel = new Paint(), selP = new Paint(), track = new Paint(), fill = new Paint();
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG), dim = new Paint(Paint.ANTI_ALIAS_FLAG), head = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint info = new Paint(Paint.ANTI_ALIAS_FLAG), btn = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF rect = new RectF();
    private final float tabH, headerH, footerH, rowH, pad;
    private int dragRow = -1;

    MenuView(Context c, Callbacks cb) {
        super(c);
        this.cb = cb;
        dp = c.getResources().getDisplayMetrics().density;
        // the header: the tabs (tabH), then a line with the game's name (left) and the statistics (right); on the
        // bottom panel (1240x1080 at density 320: 620x540 dp) the statistics don't fit beside the tabs
        tabH = 60 * dp; headerH = 92 * dp; footerH = 72 * dp; rowH = 56 * dp; pad = 16 * dp;
        bg.setColor(0xF0101216);
        panel.setColor(0xFF1C1F26);
        selP.setColor(0xFF3A4150);
        track.setColor(0xFF2A2E38);
        fill.setColor(0xFFFFBE00); // (BananaOS's yellow)
        text.setColor(0xFFF2F2F2); text.setTextSize(20 * dp);
        dim.setColor(0xFFA8ADB8); dim.setTextSize(17 * dp);
        head.setColor(0xFFF2F2F2); head.setTextSize(22 * dp); head.setTypeface(Typeface.DEFAULT_BOLD);
        info.setColor(0xFFA8ADB8); info.setTextSize(15 * dp);
        btn.setColor(0xFFF2F2F2); btn.setTextSize(17 * dp); // ("Return to game" fits a quarter of 620 dp)
        setFocusable(true);
        setFocusableInTouchMode(true);
    }

    void setModel(String[] tabs, List<Row>[] rows) {
        this.tabs = tabs;
        this.rows = rows;
        if (tab >= tabs.length) tab = 0;
        clampSel();
        invalidate();
    }

    void setTab(int t) { tab = t; sel = 0; scroll = 0; icons = null; invalidate(); }
    int tab() { return tab; }
    void setStats(String s) { stats = s; invalidate(); }
    void setTitle(String s) { title = s == null ? "" : s; invalidate(); }
    void setIcons(Drawable[] d) { icons = d; invalidate(); }
    void reset() { sel = 0; scroll = 0; }

    private List<Row> cur() { return rows[tab]; }
    private int nRows() { return rows == null ? 0 : cur().size(); }
    private void clampSel() { sel = Math.max(0, Math.min(sel, nRows() + FOOTER.length - 1)); }

    // ---- drawing ------------------------------------------------------------------------------------------------------
    @Override
    protected void onDraw(Canvas c) {
        final int w = getWidth(), h = getHeight();
        c.drawRect(0, 0, w, h, bg);
        if (rows == null) return;

        // tabs, left; the game's name and the statistics, right
        float x = pad;
        final float ty = tabH / 2 + head.getTextSize() / 3;
        for (int i = 0; i < tabs.length; i++) {
            float tw = head.measureText(tabs[i]);
            if (i == tab) { rect.set(x - 10 * dp, 8 * dp, x + tw + 10 * dp, tabH - 8 * dp); c.drawRoundRect(rect, 10 * dp, 10 * dp, selP); }
            c.drawText(tabs[i], x, ty, i == tab ? head : dim);
            x += tw + 32 * dp;
        }
        final float iy = tabH + (headerH - tabH) / 2 + info.getTextSize() / 3;
        float sx = w - pad - info.measureText(stats);
        c.drawText(stats, sx, iy, info);
        c.save();
        c.clipRect(0, tabH, Math.max(pad, sx - 16 * dp), headerH); // a long name is cut short, not drawn under them
        c.drawText(title, pad, iy, info);
        c.restore();

        // the rows
        final float top = headerH, bottom = h - footerH;
        c.save();
        c.clipRect(0, top, w, bottom);
        final List<Row> rs = cur();
        for (int i = 0; i < rs.size(); i++) {
            float y = top + i * rowH - scroll;
            if (y + rowH < top || y > bottom) continue;
            Row r = rs.get(i);
            rect.set(pad, y + 4 * dp, w - pad, y + rowH - 4 * dp);
            c.drawRoundRect(rect, 12 * dp, 12 * dp, i == sel ? selP : panel);
            float lx = pad + 16 * dp;
            Drawable icon = icons != null && i < icons.length ? icons[i] : null;
            if (icon != null) {
                int s = (int) (rowH - 20 * dp);
                icon.setBounds((int) lx, (int) (y + 10 * dp), (int) lx + s, (int) (y + 10 * dp) + s);
                icon.draw(c);
                lx += s + 12 * dp;
            }
            final float by = y + rowH / 2 + text.getTextSize() / 3;
            c.drawText(r.label, lx, by, r.enabled ? text : dim);
            if (!r.hint.isEmpty()) c.drawText(r.hint, lx + text.measureText(r.label) + 12 * dp, by, dim); // (the profiled game)
            float vw = dim.measureText(r.valueText);
            if (r.kind == Row.SLIDER) {
                float tx0 = trackLeft(w), tx1 = w - pad - 16 * dp - vw - 16 * dp;
                rect.set(tx0, y + rowH / 2 - 5 * dp, tx1, y + rowH / 2 + 5 * dp);
                c.drawRoundRect(rect, 5 * dp, 5 * dp, track);
                if (r.value > 0) { rect.right = tx0 + (tx1 - tx0) * r.value; c.drawRoundRect(rect, 5 * dp, 5 * dp, fill); }
            }
            c.drawText(r.valueText, w - pad - 16 * dp - vw, by, r.kind == Row.TOGGLE && r.on ? text : dim);
        }
        c.restore();

        // the bar
        final float bw = (w - pad * (FOOTER.length + 1)) / FOOTER.length;
        for (int i = 0; i < FOOTER.length; i++) {
            float bx = pad + i * (bw + pad);
            rect.set(bx, bottom + 10 * dp, bx + bw, h - 10 * dp);
            c.drawRoundRect(rect, 14 * dp, 14 * dp, sel == rs.size() + i ? fill : panel);
            float lw = btn.measureText(FOOTER[i]);
            btn.setColor(sel == rs.size() + i ? 0xFF101216 : 0xFFF2F2F2);
            c.drawText(FOOTER[i], bx + (bw - lw) / 2, (bottom + h) / 2 + btn.getTextSize() / 3, btn);
        }
    }

    /** where a slider's track starts: past the longest label ("Bottom screen brightness") on a 620 dp panel */
    private static float trackLeft(int w) { return w * 0.5f; }

    private void keepVisible() {
        if (sel >= nRows()) return;
        float area = getHeight() - headerH - footerH;
        float y = sel * rowH;
        if (y < scroll) scroll = y;
        else if (y + rowH > scroll + area) scroll = y + rowH - area;
    }

    // ---- the pad ----------------------------------------------------------------------------------------------------
    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (rows == null) return super.dispatchKeyEvent(e);
        final int code = e.getKeyCode();
        if (e.getAction() == KeyEvent.ACTION_UP) {
            return isOurs(code) || super.dispatchKeyEvent(e);
        }
        final int n = nRows();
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
    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (rows == null) return false;
        final float x = e.getX(), y = e.getY();
        final int w = getWidth(), h = getHeight();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: {
                dragRow = -1;
                if (y < tabH) { tabAt(x); return true; }
                if (y < headerH) return true;
                if (y > h - footerH) {
                    float bw = (w - pad * (FOOTER.length + 1)) / FOOTER.length;
                    int i = (int) ((x - pad / 2) / (bw + pad));
                    if (i >= 0 && i < FOOTER.length) { sel = nRows() + i; invalidate(); cb.footer(i); }
                    return true;
                }
                int i = (int) ((y - headerH + scroll) / rowH);
                if (i < 0 || i >= nRows()) return true;
                sel = i;
                Row r = cur().get(i);
                if (r.kind == Row.SLIDER) { dragRow = i; slide(r, x); }
                invalidate();
                return true;
            }
            case MotionEvent.ACTION_MOVE:
                if (dragRow >= 0 && dragRow < nRows()) slide(cur().get(dragRow), x);
                return true;
            case MotionEvent.ACTION_UP: {
                if (dragRow < 0 && y >= headerH && y <= h - footerH) {
                    int i = (int) ((y - headerH + scroll) / rowH);
                    if (i == sel && i < nRows()) activate();
                }
                dragRow = -1;
                invalidate();
                return true;
            }
            default:
                return true;
        }
    }

    private void slide(Row r, float x) {
        float tx0 = trackLeft(getWidth()), tx1 = getWidth() - pad - 16 * dp - dim.measureText("100%") - 16 * dp;
        if (r.setFraction((x - tx0) / Math.max(1f, tx1 - tx0))) { cb.changed(r); invalidate(); }
    }

    private void tabAt(float x) {
        float tx = pad;
        for (int i = 0; i < tabs.length; i++) {
            float tw = head.measureText(tabs[i]);
            if (x >= tx - 10 * dp && x <= tx + tw + 16 * dp) {
                if (i != tab) { setTab(i); cb.tab(i); }
                return;
            }
            tx += tw + 32 * dp;
        }
    }
}
