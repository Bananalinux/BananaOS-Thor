package org.hypnos.launcher;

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
 * The bottom screen (display 1, 1240x1080 at 60 Hz): the companion, in the top screen's look. A status row with the
 * HypnOS mark, two tabs as pills with a glyph each (L1 and R1 change them), and under them either
 *   Apps     a search bar (a pill) over an alphabetical grid of round icons, as Android 17's app drawer, or
 *   Running  what is running now: the one used last as one large card with its last picture ("Now playing" for the
 *            game being played: its name, system and play time, and Resume), the others as small cards under it,
 *            each with a close button; pick one to go back to it as it was (never a fresh start), or close it.
 * A line at the foot says what the buttons do where the focus is.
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
        /** A (or a tap) on a game the search found: it starts on the top screen */
        default void openGame(Tile t) { }
    }

    public static final int APPS = 0, RUNNING = 1;

    private final Draw d;
    private Listener listener;
    private final List<Tile> apps = new ArrayList<>(), shown = new ArrayList<>(), running = new ArrayList<>(), games = new ArrayList<>();
    /** the most games a search shows (before the apps): one search for the whole device, games first */
    static final int GAMES_MAX = 10;
    private final List<Tile> shownBefore = new ArrayList<>();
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
    // the item the focus left shrinks back on its own spring (litArea/litIndex: the item grow is for)
    private final Spring growOut = new Spring(0, Tokens.SPATIAL_FAST);
    private int litArea = -1, litIndex = -1, litTab = -1, prevArea = -1, prevIndex = -1, prevTab = -1;
    // a press: the focused item squeezes to Tokens.PRESS_SCALE and springs back
    private final Spring press = new Spring(0, Tokens.SPATIAL_FAST);
    // switching tabs: the new tab's content fades in (effects) and slides in from the side it is on (standard
    // spatial) while the one before fades out
    private final Spring tabIn = new Spring(1, Tokens.EFFECTS_DEFAULT), tabSlide = new Spring(0, Tokens.STANDARD_DEFAULT);
    private int tabBefore = -1;
    private final Entrance in = new Entrance();
    private boolean ringPlaced, touchHid;	// (touchHid: a touch hid the ring, until a key shows it)
    private long lastFrame;
    private String time = "";
    private int battery = -1, wifi = -1;
    private boolean charging;
    private String pct = "";	// (made when the status changes, not per frame)
    private String runCount;	// (how many are running, for the tab's badge: made when the list changes)
    private int lastSmall = 1;	// (the small card the focus was on last: where down from the large one goes)
    // the foot: what the buttons do where the focus is, as pairs of a button and a word (made when the focus moves)
    private final String[] hintButton = new String[4], hintWord = new String[4];
    private int hintCount;
    private final Paint fade;	// (the background from clear to solid: the grid's ends)
    // the reflow, when a list changes under the eye (a search narrowing the apps, a task closed or come): what stays
    // moves from where it was (Tile.was) to its new place on a spatial spring (reflow, 0 to 1); what is new fades and
    // grows in, what went (gone, drawn where it was) fades and shrinks away, on an effects spring (reflowIn: no
    // overshoot). gone: at most GONE_MAX, the ones that were in view
    private final Spring reflow = new Spring(1, Tokens.SPATIAL_DEFAULT), reflowIn = new Spring(1, Tokens.EFFECTS_DEFAULT);
    private static final int GONE_MAX = 40;
    private final Tile[] gone = new Tile[GONE_MAX];
    private int goneCount, goneTab;
    private final List<Tile> before = new ArrayList<>();
    /** a new or going item's size at the reflow's start: it grows from (or shrinks to) this */
    private static final float REFLOW_SCALE = 0.8f;

    public BottomView(Context c, Tokens t, float density) {
        super(c);
        d = new Draw(t, density, 1f);
        fade = Draw.gradient(0, 1, new int[] { Draw.withAlpha(t.surfaceContainerLowest, 0f), t.surfaceContainerLowest }, new float[] { 0f, 1f });
        setFocusable(true);
        setFocusableInTouchMode(true);
    }

    public void setListener(Listener l) { listener = l; }

    public void setApps(List<Tile> list) {
        Tile was = tab == APPS ? focusedItem() : null;
        apps.clear();
        apps.addAll(list);
        filter(was, false);
    }

    /**
     * The library's games (Tile.game; the subtitle is the system's name), for the search: a query shows the games it
     * matches first (GAMES_MAX at most), then the apps. Without a query only the apps are shown.
     */
    public void setGames(List<Tile> list) {
        Tile w = tab == APPS ? focusedItem() : null;
        games.clear();
        for (Tile t : list) { t.game = true; games.add(t); }
        if (!query.trim().isEmpty()) filter(w, false);
    }

    /** the games the search shows now (BottomActivity asks for their covers), into out */
    void shownGames(List<Tile> out) {
        out.clear();
        for (Tile t : shown) if (t.game) out.add(t); else break;
    }

    /**
     * The running tasks (each poll makes new tiles; the same task is the same title and subtitle): a card closed
     * shrinks and fades where it was while the ones after it slide into its place; a new one fades and grows in.
     */
    public void setRunning(List<Tile> list) {
        Tile was = tab == RUNNING ? focusedItem() : null;
        before.clear();
        before.addAll(running);
        running.clear();
        running.addAll(list);
        boolean changed = before.size() != running.size();
        for (int i = 0; i < running.size(); i++) {
            Tile t = running.get(i);
            t.was = -1;
            for (int k = 0; k < before.size(); k++) if (Tile.same(before.get(k), t)) { t.was = k; break; }
            changed |= t.was != i;
        }
        if (changed && tab == RUNNING && ringPlaced && !before.isEmpty()) {
            goneCount = 0;
            goneTab = RUNNING;
            for (int k = 0; k < before.size() && goneCount < GONE_MAX; k++) {
                Tile o = before.get(k);
                boolean stays = false;
                for (Tile t : running) if (Tile.same(o, t)) { stays = true; break; }
                if (!stays) { o.was = k; gone[goneCount++] = o; }
            }
            startReflow();
        } else if (goneTab == RUNNING) endReflow();
        before.clear();
        runCount = running.isEmpty() ? null : String.valueOf(running.size());
        if (tab == RUNNING) refocus(was);
        hints();
        invalidate();
    }

    /** the search's words: the grid narrows (or widens) with motion, the apps that stay moving to their new places */
    public void setQuery(String q) {
        query = q == null ? "" : q;
        filter(null, true);
    }

    private void startReflow() {
        reflow.snap(0);
        reflow.to(1);
        reflowIn.snap(0);
        reflowIn.to(1);
        invalidate();
    }

    private void endReflow() {
        reflow.snap(1);
        reflowIn.snap(1);
        for (int i = 0; i < goneCount; i++) gone[i] = null;
        goneCount = 0;
    }

    public void setStatus(String time, int battery, boolean charging, int wifi) {
        this.time = time; this.battery = battery; this.charging = charging; this.wifi = wifi;
        pct = battery >= 0 ? battery + "%" : "";
        invalidate();
    }

    public void setTab(int t) {
        if (t == tab) return;
        tabBefore = tab;
        tab = t;
        tabPos.to(t);
        tabIn.snap(0);
        tabIn.to(1);
        tabSlide.snap(t > tabBefore ? 1 : -1);
        tabSlide.to(0);
        endReflow();	// (a reflow belongs to the tab it was in)
        area = ITEMS; index = 0;
        focusChanged(true);
        if (listener != null) listener.tabChanged(t);
    }

    public int tab() { return tab; }

    /** the apps the search keeps; animate: the ones that stay move, the rest fade (a search typed, not a reload) */
    private void filter(Tile was, boolean animate) {
        String q = query.trim().toLowerCase(Locale.ROOT);
        animate &= tab == APPS && ringPlaced && getWidth() > 0;
        if (animate) {
            // where each was (the same tiles: the search filters the one list), and the ones going, if in view
            for (Tile t : apps) t.was = -1;
            for (Tile t : games) t.was = -1;
            for (int i = 0; i < shown.size(); i++) shown.get(i).was = i;
            shownBefore.clear();
            shownBefore.addAll(shown);
        }
        // games first (a query only, GAMES_MAX at most), then the apps
        shown.clear();
        if (!q.isEmpty()) for (Tile t : games) { if (shown.size() >= GAMES_MAX) break; if (matches(t, q)) shown.add(t); }
        for (Tile t : apps) if (matches(t, q)) shown.add(t);
        if (animate) {
            goneCount = 0;
            goneTab = APPS;
            int cols = cols(), first = Math.max(0, (int) (scroll.value / (CELL_H * d.dp)) * cols);
            int last = first + ((int) (getHeight() / (CELL_H * d.dp)) + 1) * cols;
            for (int i = first; i < shownBefore.size() && i <= last && goneCount < GONE_MAX; i++)
                if (!shown.contains(shownBefore.get(i))) gone[goneCount++] = shownBefore.get(i);
            shownBefore.clear();
        }
        if (animate) startReflow(); else if (goneTab == APPS) endReflow();
        refocus(was);
        hints();
    }

    private static boolean matches(Tile t, String q) {
        return q.isEmpty() || (t.title != null && t.title.toLowerCase(Locale.ROOT).contains(q));
    }

    /** the focused app or card, or null (the focus elsewhere) */
    Tile focusedItem() {
        List<Tile> l = tab == APPS ? shown : running;
        return area == ITEMS && index < l.size() ? l.get(index) : null;
    }

    /**
     * The list under the focus changed (a package, a task ended or came forward, a search): the focus stays on what
     * it was on (was; where it was first) if it is still there, else where it was, and the ring follows it there (or
     * to the search bar or the tabs when the list is empty now), never left over a card that is gone.
     */
    private void refocus(Tile was) {
        List<Tile> l = tab == APPS ? shown : running;
        if (was != null && area == ITEMS && (index >= l.size() || !Tile.same(l.get(index), was)))
            for (int i = 0; i < l.size(); i++) if (Tile.same(l.get(i), was)) { index = i; break; }
        if (!ringPlaced) { clampFocus(); invalidate(); return; }
        focusChanged(true);
        if (touchHid) ringAlpha.to(0);	// (a list made again does not bring back a ring a touch hid)
    }

    // ---- geometry (dp) -------------------------------------------------------------------------------------------
    // (on the 8dp grid. Running: the large card, the "Also running" line with Close all at its end, then the small
    // cards: 8 around a picture, the picture, a foot with the name and the close button)
    private static final float SIDE = 24, TABS_TOP = 54, TABS_H = 40, SEARCH_TOP = 112, SEARCH_H = 52,
            GRID_TOP = 200, CELL_H = 112, ICON = 64, GAME_W = 48, NOW_TOP = 118, NOW_H = 204, ALSO_BASE = 356, RUN_TOP = 370, RUN_W = 180,
            RUN_THUMB = 76, RUN_FOOT = 38, RUN_H = 8 + RUN_THUMB + RUN_FOOT, CLEAR_H = 32, NOW_SCALE = 1.02f,
            FOOT = 44;	// (FOOT: the line of button hints at the bottom)
    private static final String[] TAB = { "Apps", "Running" };

    private int cols() { return Math.max(3, (int) ((getWidth() / d.dp - 2 * SIDE) / 112)); }
    private float cellW() { return (getWidth() - 2 * SIDE * d.dp) / cols(); }
    /** a tab's pill: its glyph, its name and, on Running, the badge with how many */
    private float tabW(int i) {
        return (14 + 20 + 8) * d.dp + d.width(TAB[i], Tokens.LABEL_LARGE, d.medium) + (i == RUNNING && runCount != null ? 8 + 22 + 12 : 18) * d.dp;
    }
    private float tabX(int i) {
        float left = (getWidth() - tabW(0) - tabW(1) - 8 * d.dp) / 2f;
        return i == 0 ? left : left + tabW(0) + 8 * d.dp;
    }
    /**
     * How opaque the scrim over the large card's picture is where its name's capitals begin (70dp above the card's
     * foot): Draw.scrim's stops, 0 to 55% of Tokens.ART_SCRIM over the first 45% and on to all of it (the contrast
     * check asks)
     */
    static float nowScrim() {
        float at = 1f - 70f / NOW_H;
        return Tokens.ART_SCRIM * (0.55f + 0.45f * (at - 0.45f) / 0.55f);
    }
    private float clearW() { return d.width("Close all", Tokens.LABEL_LARGE, d.medium) + 32 * d.dp; }

    private int count() {
        if (area == TABS) return 2;
        if (area == SEARCH || area == CLEAR) return 1;
        return tab == APPS ? shown.size() : running.size();
    }

    private void clampFocus() {
        if (tab == RUNNING && area == SEARCH) area = ITEMS;
        if (tab == APPS && area == CLEAR) area = ITEMS;
        if (tab == RUNNING && area == CLEAR && running.isEmpty()) area = TABS;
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
                float x = tabX(index);
                set(x, TABS_TOP * dp, x + tabW(index), (TABS_TOP + TABS_H) * dp, TABS_H * dp / 2);
                return true;
            }
            case SEARCH:
                set(SIDE * dp, SEARCH_TOP * dp, getWidth() - SIDE * dp, (SEARCH_TOP + SEARCH_H) * dp, SEARCH_H * dp / 2);
                return true;
            case CLEAR: {
                float w = clearW(), x = getWidth() - SIDE * dp - w, y = (ALSO_BASE - 21) * dp;
                set(x, y, x + w, y + CLEAR_H * dp, CLEAR_H * dp / 2);
                return true;
            }
            default:
                if (count() == 0) return false;
                if (tab == APPS) {
                    int c = index % cols(), r = index / cols();
                    float cx = SIDE * dp + c * cellW() + cellW() / 2, y = GRID_TOP * dp + r * CELL_H * dp - scroll.target;
                    // (a game's cover: a rounded card; an app's icon: a circle)
                    boolean game = index < shown.size() && shown.get(index).game;
                    float hw = (game ? GAME_W : ICON) * dp / 2;
                    set(cx - hw, y, cx + hw, y + ICON * dp, game ? Tokens.CORNER_LARGE * dp : ICON * dp / 2);
                } else if (index == 0) {
                    set(SIDE * dp, NOW_TOP * dp, getWidth() - SIDE * dp, (NOW_TOP + NOW_H) * dp, Tokens.CARD_FOCUSED * dp);
                } else {
                    float x = SIDE * dp + (index - 1) * (RUN_W + 16) * dp - runScroll.target, y = RUN_TOP * dp;
                    set(x, y, x + RUN_W * dp, y + RUN_H * dp, Tokens.CORNER_LARGE * dp);
                }
                return true;
        }
    }

    private void set(float l, float t, float r, float b, float rad) { fr[0] = l; fr[1] = t; fr[2] = r; fr[3] = b; fr[4] = rad; }

    private void focusChanged(boolean animate) {
        clampFocus();
        float dp = d.dp;
        if (area == ITEMS && tab == APPS && count() > 0) {
            float rowTop = (index / cols()) * CELL_H * dp, view = getHeight() - (GRID_TOP + FOOT) * dp;
            float want = scroll.target;
            if (rowTop - want < 0) want = rowTop;
            if (rowTop + CELL_H * dp - want > view) want = rowTop + CELL_H * dp - view;
            scroll.to(Math.max(0, want));
        }
        if (area == ITEMS && tab == RUNNING && index > 0) {
            lastSmall = index;
            float x = (index - 1) * (RUN_W + 16) * dp, view = getWidth() - 2 * SIDE * dp, want = runScroll.target;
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
            if (area != litArea || index != litIndex || tab != litTab) {
                // the item left shrinks back from where it was, the new one grows (each on its own spring)
                prevArea = litArea; prevIndex = litIndex; prevTab = litTab;
                growOut.snap(grow.value); growOut.to(0);
                grow.snap(0); grow.to(1);
                press.snap(0);
                litArea = area; litIndex = index; litTab = tab;
            }
            ringAlpha.to(1);
        } else ringAlpha.to(0);
        hints();
        invalidate();
    }

    /** what the buttons do where the focus is, for the foot (and for the checks) */
    private void hints() {
        hintCount = 0;
        pageHint = false;
        if (tab == APPS) {
            Tile f = focusedItem();
            if (f != null && f.game) hint("A", "Play");
            else if (area == ITEMS && !shown.isEmpty()) { hint("A", "Open"); hint("X", "Pin to dock"); }
            else if (area == SEARCH) hint("A", "Search");
            hint("Y", "Search");
            // a grid longer than the screen: L2 and R2 page through it, when the foot has room for it
            if (area == ITEMS && getWidth() > 0 && rowsPerScreen() < (shown.size() + cols() - 1) / cols()) {
                float dp = d.dp, room = getWidth() - 2 * SIDE * dp - d.hintWidth("SELECT", "Games") - 28 * dp;
                for (int i = 0; i < hintCount; i++) room -= d.hintWidth(hintButton[i], hintWord[i]) + 28 * dp;
                pageHint = room >= d.hintWidth("L2", "") + 6 * dp + d.hintWidth("R2", "Page");
            }
        } else if (!running.isEmpty()) {
            if (area == ITEMS) { hint("A", "Resume"); hint("X", "Close"); }
            else if (area == CLEAR) hint("A", "Close all");
            hint("START", "Close all");
        }
    }

    private void hint(String button, String word) { hintButton[hintCount] = button; hintWord[hintCount++] = word; }

    private boolean pageHint;

    /** the grid's rows a screen holds (a page: what L2 and R2 move by, in rows) */
    private int rowsPerScreen() { return Math.max(1, (int) ((getHeight() - (GRID_TOP + FOOT) * d.dp) / (CELL_H * d.dp))); }

    // ---- what the checks ask (tests/preview) -------------------------------------------------------------------------
    /** the foot's words, as "A Resume, X Close, START Close all, SELECT Games" */
    String hintLine() {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < hintCount; i++) b.append(hintButton[i]).append(' ').append(hintWord[i]).append(", ");
        if (pageHint) b.append("L2 R2 Page, ");
        return b.append("SELECT Games").toString();
    }
    /** the shown items' titles, in order (the search's results) */
    String shownLine() {
        StringBuilder b = new StringBuilder();
        for (Tile t : shown) b.append(b.length() > 0 ? ", " : "").append(t.game ? "game " : "").append(t.title);
        return b.toString();
    }
    /** the focused thing: "tabs", "search", "clear", or the item's index */
    String focus() { return area == TABS ? "tabs" : area == SEARCH ? "search" : area == CLEAR ? "clear" : String.valueOf(index); }

    /** the entrance (the first appearance after the process starts): black until enterPlay() (TopView's) */
    public void enterWait() { in.await(); invalidate(); }

    /** the content first (search, then the grid row by row and icon by icon, or the cards), the tabs and status last */
    public void enterPlay() { in.play(ENTER_CHROME + ENTER_SETTLE); invalidate(); }

    // the entrance's timing (s) and rises (dp), as TopView's
    private static final float ENTER_SEARCH = 0.08f, ENTER_ITEMS = 0.14f, ENTER_ROW_STEP = 0.06f, ENTER_ITEM_STEP = 0.03f,
            ENTER_CHROME = 0.42f, ENTER_SETTLE = 0.45f, ENTER_RISE = 24, ENTER_CHROME_RISE = 8;

    /** the focused item squeezes (press to 1; onDraw sends it back once it is nearly there) */
    private void squeeze() { press.to(1); invalidate(); }

    private float pressScale() { return 1f - (1f - Tokens.PRESS_SCALE) * press.value; }

    // ---- input -------------------------------------------------------------------------------------------------
    /** Start and the menu key (no constant for them in every SDK the sources build against) */
    private static final int KEY_START = 108, KEY_MENU = 82, KEY_L2 = 104, KEY_R2 = 105;

    @Override
    public boolean onKeyDown(int code, KeyEvent e) {
        touchHid = false;
        int cols = tab == APPS && area == ITEMS ? cols() : 1;
        boolean run = tab == RUNNING && area == ITEMS;
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_LEFT:
                if (area == TABS && index > 0) setTab(0);
                else if (run) { if (index > 1) { index--; focusChanged(true); } }
                else if (area == ITEMS && index % cols > 0) { index--; focusChanged(true); }
                return true;
            case KeyEvent.KEYCODE_DPAD_RIGHT:
                if (area == TABS && index < 1) setTab(1);
                else if (run) { if (index > 0 && index + 1 < count()) { index++; focusChanged(true); } }
                else if (area == ITEMS && index + 1 < count() && (index + 1) % cols != 0) { index++; focusChanged(true); }
                return true;
            case KeyEvent.KEYCODE_DPAD_UP:
                // (Running: from a small card to the large one, from the large one to the tabs)
                if (run && index > 0) index = 0;
                else if (area == ITEMS && tab == APPS && index >= cols) index -= cols;
                else if (area == ITEMS) area = tab == APPS ? SEARCH : TABS;
                else if (area == SEARCH) area = TABS;
                else if (area == CLEAR) { area = running.isEmpty() ? TABS : ITEMS; index = running.size() > 1 ? lastSmall : 0; }
                focusChanged(true);
                return true;
            case KeyEvent.KEYCODE_DPAD_DOWN:
                if (area == TABS) { area = tab == APPS ? SEARCH : running.isEmpty() ? TABS : ITEMS; index = 0; }
                else if (area == SEARCH) { area = ITEMS; index = 0; }
                else if (area == ITEMS && tab == APPS && index + cols < count()) index += cols;
                else if (area == ITEMS && tab == APPS && index / cols < (count() - 1) / cols) index = count() - 1;
                else if (run && index == 0 && running.size() > 1) index = Math.min(lastSmall, running.size() - 1);
                else if (run) area = CLEAR;
                focusChanged(true);
                return true;
            // L2 and R2: the Apps grid a screenful up or down (the same column, stopping at the ends)
            case KEY_L2: case KEY_R2:
                if (tab == APPS && area == ITEMS && count() > 0) {
                    int by = rowsPerScreen() * cols, to = index + (code == KEY_R2 ? by : -by);
                    if (to < 0) to = index % cols;
                    if (to > count() - 1) to = count() - 1;
                    if (to != index) { index = to; focusChanged(true); }
                }
                return true;
            case KeyEvent.KEYCODE_BUTTON_L1: setTab(APPS); return true;
            case KeyEvent.KEYCODE_BUTTON_R1: setTab(RUNNING); return true;
            case KeyEvent.KEYCODE_BUTTON_Y: if (tab == APPS && listener != null) listener.search(); return true;
            case KeyEvent.KEYCODE_BUTTON_X:
                if (tab == RUNNING && area == ITEMS && index < running.size() && listener != null) listener.close(running.get(index));
                if (tab == APPS && area == ITEMS && index < shown.size() && !shown.get(index).game && listener != null) listener.pin(shown.get(index));
                return true;
            case KEY_START: case KEY_MENU:
                if (tab == RUNNING && !running.isEmpty() && listener != null) listener.closeAll();
                return true;
            case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_ENTER: case KeyEvent.KEYCODE_DPAD_CENTER:
                press();
                return true;
        }
        return super.onKeyDown(code, e);
    }

    private void press() {
        if (area == ITEMS && index < count()) squeeze();
        if (listener == null) return;
        if (area == TABS) setTab(index);
        else if (area == SEARCH) listener.search();
        else if (area == CLEAR) listener.closeAll();
        else if (tab == APPS && index < shown.size()) {
            Tile t = shown.get(index);
            if (t.game) listener.openGame(t); else listener.openApp(t);
        }
        else if (tab == RUNNING && index < running.size()) listener.resume(running.get(index));
    }

    private float downX, downY;
    private long downAt;
    /** a touch held this long on an app is a long press (ViewConfiguration's default long-press timeout) */
    static final long LONG_PRESS_NS = 400_000_000L;

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        float dp = d.dp;
        if (e.getActionMasked() == MotionEvent.ACTION_DOWN) { downX = e.getX(); downY = e.getY(); downAt = SystemClock.elapsedRealtimeNanos(); return true; }
        if (e.getActionMasked() != MotionEvent.ACTION_UP) return true;
        float x = e.getX(), y = e.getY(), dx = x - downX, dy = y - downY;
        ringAlpha.to(0);	// (touch: no focus ring until a key comes)
        touchHid = true;
        if (Math.abs(dx) > 16 * dp || Math.abs(dy) > 16 * dp) {
            if (tab == APPS) {
                int rows = (shown.size() + cols() - 1) / cols();
                float max = Math.max(0, rows * CELL_H * dp - (getHeight() - (GRID_TOP + FOOT) * dp));
                scroll.to(Math.max(0, Math.min(max, scroll.target - dy)));
            } else {
                float max = Math.max(0, (running.size() - 1) * (RUN_W + 16) * dp - 16 * dp - (getWidth() - 2 * SIDE * dp));
                runScroll.to(Math.max(0, Math.min(max, runScroll.target - dx)));
            }
            invalidate();
            return true;
        }
        if (y >= TABS_TOP * dp && y <= (TABS_TOP + TABS_H) * dp) {
            if (x >= tabX(0) && x < tabX(0) + tabW(0) + 4 * dp) setTab(APPS);
            else if (x >= tabX(1) - 4 * dp && x < tabX(1) + tabW(1)) setTab(RUNNING);
            return true;
        }
        if (tab == APPS) {
            if (y >= SEARCH_TOP * dp && y <= (SEARCH_TOP + SEARCH_H) * dp) { if (listener != null) listener.search(); return true; }
            if (y >= GRID_TOP * dp) {
                int c = (int) ((x - SIDE * dp) / cellW()), r = (int) ((y - GRID_TOP * dp + scroll.value) / (CELL_H * dp));
                int i = r * cols() + c;
                if (c >= 0 && c < cols() && i >= 0 && i < shown.size() && listener != null) {
                    // held: pinned to the top screen's dock or taken off it (as X), else opened
                    Tile t = shown.get(i);
                    if (t.game) listener.openGame(t);
                    else if (SystemClock.elapsedRealtimeNanos() - downAt >= LONG_PRESS_NS) listener.pin(t);
                    else listener.openApp(t);
                }
            }
            return true;
        }
        if (running.isEmpty() || listener == null) return true;
        // the large card; a small card (its close button at the right of its foot); Close all
        if (y >= NOW_TOP * dp && y <= (NOW_TOP + NOW_H) * dp) { listener.resume(running.get(0)); return true; }
        float top = RUN_TOP * dp;
        if (y >= top && y <= top + RUN_H * dp) {
            int i = 1 + (int) Math.floor((x - SIDE * dp + runScroll.value) / ((RUN_W + 16) * dp));
            if (i < 1 || i >= running.size()) return true;
            float cardX = SIDE * dp + (i - 1) * (RUN_W + 16) * dp - runScroll.value;
            if (x > cardX + (RUN_W - 48) * dp && y > top + (8 + RUN_THUMB) * dp) listener.close(running.get(i));
            else listener.resume(running.get(i));
            return true;
        }
        float cy = (ALSO_BASE - 21) * dp;
        if (x >= getWidth() - SIDE * dp - clearW() - 8 * dp && y >= cy - 8 * dp && y <= cy + (CLEAR_H + 8) * dp) listener.closeAll();
        return true;
    }

    // ---- drawing -----------------------------------------------------------------------------------------------
    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) { focusChanged(false); }

    @Override
    protected void onDraw(Canvas c) {
        long now = SystemClock.elapsedRealtimeNanos();
        if (in.waiting()) {
            // the entrance waits for the boot animation to be gone: black, and no frame asked for
            c.drawColor(0xFF000000);
            lastFrame = 0;
            return;
        }
        float dt = lastFrame == 0 ? 0f : (now - lastFrame) / 1e9f;
        lastFrame = now;
        boolean moving = in.frame(now);
        press.step(dt);
        if (press.target == 1 && press.value >= 0.8f) press.to(0);	// (the squeeze's bottom: it springs back out)
        moving |= press.moving();
        moving |= scroll.step(dt) | runScroll.step(dt) | tabPos.step(dt) | ringX.step(dt) | ringY.step(dt)
                | ringW.step(dt) | ringH.step(dt) | ringR.step(dt) | grow.step(dt) | growOut.step(dt) | ringAlpha.step(dt)
                | tabIn.step(dt) | tabSlide.step(dt) | reflow.step(dt) | reflowIn.step(dt);
        if (goneCount > 0 && !reflowIn.moving() && !reflow.moving()) endReflow();	// (what went is gone)
        Tokens t = d.t;
        float dp = d.dp, W = getWidth();
        c.drawColor(t.surfaceContainerLowest);
        if (in.playing()) {
            // the entrance: the background comes out of black first, the rest over it
            d.fill.setColor(Draw.withAlpha(0xFF000000, 1f - in.background()));
            c.drawRect(0, 0, W, getHeight(), d.fill);
        }

        // the tabs' contents: the one shown fading in and sliding from its side, the one before fading out (twice as
        // fast: they barely overlap). The apps grid first: its top edge hides only the grid scrolling under it.
        float v = tabIn.value, before = tabBefore >= 0 && tabBefore != tab ? Math.max(0f, 1f - 2f * v) : 0f;
        for (int which = APPS; which <= RUNNING; which++) {
            float a = which == tab ? v : which == tabBefore ? before : 0f;
            if (a <= 0.01f) continue;
            int save = c.save();
            if (which == tab) c.translate(tabSlide.value * 32 * dp, 0);
            if (which == APPS) drawApps(c, which == tab, a); else drawRunning(c, which == tab, a);
            c.restoreToCount(save);
        }
        d.fade = 1f;

        // status row and tabs over the content (last at the entrance)
        d.fade = in.alpha(ENTER_CHROME);
        int save = c.save();
        c.translate(0, in.rise(ENTER_CHROME) * ENTER_CHROME_RISE * dp);
        d.mark(c, (SIDE + 11) * dp, 24.5f * dp, 12 * dp);
        d.label(c, time, (SIDE + 32) * dp, 30 * dp, Tokens.TITLE_MEDIUM, d.medium, t.onSurface);
        String pct = this.pct;
        float pw = d.width(pct, Tokens.LABEL_LARGE, d.medium);
        d.label(c, pct, W - SIDE * dp - pw, 30 * dp, Tokens.LABEL_LARGE, d.medium, t.onSurface);
        d.battery(c, W - SIDE * dp - pw - 32 * dp, 25 * dp, 11 * dp, Math.max(0, battery), charging, t.onSurface);
        d.wifi(c, W - SIDE * dp - pw - 52 * dp, 33 * dp, 16 * dp, wifi, t.onSurface);
        drawTabs(c);
        c.restoreToCount(save);
        d.fade = 1f;

        // the focus ring, gliding between things
        if (ringPlaced && ringAlpha.value > 0.01f) {
            boolean large = area == ITEMS && tab == RUNNING && index == 0;
            float g = grow.value, k = large ? (NOW_SCALE - 1) * g : area == ITEMS ? (Tokens.FOCUS_SCALE - 1) * g : 0f, ps = area == ITEMS ? pressScale() : 1f;
            float w = ringW.value * (1 + k) * ps, h = ringH.value * (1 + k) * ps;
            float cx = ringX.value + ringW.value / 2, cy = ringY.value + ringH.value / 2;
            float sy = area == ITEMS && tab == APPS ? scroll.target - scroll.value : 0;
            float sx = area == ITEMS && tab == RUNNING && index > 0 ? runScroll.target - runScroll.value : 0;
            float rad = ringR.value * (1 + k) * ps;
            // (it comes in with what it is on: the focused item at the entrance, the tab's content when switching)
            float delay = area == ITEMS ? itemDelay(index) : area == SEARCH ? ENTER_SEARCH : ENTER_CHROME;
            float lift = in.rise(delay) * (area == TABS ? ENTER_CHROME_RISE : ENTER_RISE) * dp;
            d.fade = in.alpha(delay) * (area == TABS ? 1f : v);
            if (area != TABS) sx += tabSlide.value * 32 * dp;
            // (the glow: on the things picked with A, not on the tabs and the search pill over the grid)
            if (area == ITEMS) d.glow(c, cx - w / 2 + sx, cy - h / 2 + sy + lift, cx + w / 2 + sx, cy + h / 2 + sy + lift, rad, ringAlpha.value);
            d.focusRing(c, cx - w / 2 + sx, cy - h / 2 + sy + lift, cx + w / 2 + sx, cy + h / 2 + sy + lift, rad, ringAlpha.value);
            d.fade = 1f;
        }
        if (moving) postInvalidateOnAnimation(); else lastFrame = 0;
    }

    /** the entrance: when item i of the shown tab comes in (s): row by row, item by item, from the first in view */
    private float itemDelay(int i) {
        if (tab == RUNNING) {
            // (the large card, then the small ones from the first in view)
            int first = (int) (runScroll.value / ((RUN_W + 16) * d.dp));
            return ENTER_ITEMS + (i == 0 ? 0f : ENTER_ROW_STEP * Math.min(Math.max(1, i - first), 6));
        }
        int cols = cols(), first = (int) (scroll.value / (CELL_H * d.dp));
        return ENTER_ITEMS + ENTER_ROW_STEP * Math.min(Math.max(0, i / cols - first), 8) + ENTER_ITEM_STEP * (i % cols);
    }

    private void drawTabs(Canvas c) {
        Tokens t = d.t;
        float dp = d.dp, y = TABS_TOP * dp, h = TABS_H * dp, cy = y + h / 2;
        // two pills, as the top screen's strip: a glyph and a name each, the one shown in the secondary container
        // (the color follows the selection on a spring); Running says how many
        float sel = tabPos.value;
        for (int i = 0; i < 2; i++) {
            float bx = tabX(i), w = tabW(i), on = Math.max(0f, Math.min(1f, 1f - Math.abs(sel - i)));
            int ink = Draw.mix(t.onSurfaceVariant, t.onSecondaryContainer, on);
            d.round(c, bx, y, bx + w, y + h, Tokens.PILL, Draw.mix(t.surfaceContainerHigh, t.secondaryContainer, on));
            d.sys(c, i == APPS ? Systems.APPS : Systems.RUNNING, bx + 24 * dp, cy, 18 * dp, ink);
            d.label(c, TAB[i], bx + 42 * dp, cy + 5 * dp, Tokens.LABEL_LARGE, d.medium, ink);
            String n = i == RUNNING ? runCount : null;
            if (n != null) {
                float nw = d.width(n, Tokens.LABEL_MEDIUM, d.medium), x = bx + w - 34 * dp;
                d.round(c, x, cy - 10 * dp, x + 22 * dp, cy + 10 * dp, Tokens.PILL, Draw.mix(t.surfaceContainerHighest, t.primary, on));
                d.label(c, n, x + 11 * dp - nw / 2, cy + 4.3f * dp, Tokens.LABEL_MEDIUM, d.medium, Draw.mix(t.onSurface, t.onPrimary, on));
            }
        }
        // the shoulder buttons that switch the tabs, beside them
        d.button(c, "L1", tabX(0) - 46 * dp, cy, 24 * dp, t.surfaceContainerHigh, t.onSurfaceVariant);
        d.button(c, "R1", tabX(1) + tabW(1) + 14 * dp, cy, 24 * dp, t.surfaceContainerHigh, t.onSurfaceVariant);
    }

    private void drawSearch(Canvas c) {
        Tokens t = d.t;
        float dp = d.dp, y = SEARCH_TOP * dp, h = SEARCH_H * dp, W = getWidth();
        d.round(c, SIDE * dp, y, W - SIDE * dp, y + h, Tokens.PILL, t.surfaceContainerHigh);
        d.search(c, SIDE * dp + 30 * dp, y + h / 2, 20 * dp, t.onSurfaceVariant);
        String s = query.isEmpty() ? "Search games and apps" : query;
        d.label(c, s, SIDE * dp + 56 * dp, y + h / 2 + 6 * dp, Tokens.BODY_LARGE, d.regular, query.isEmpty() ? t.onSurfaceVariant : t.onSurface);
        d.button(c, "Y", W - SIDE * dp - 40 * dp, y + h / 2, 24 * dp, t.surfaceContainerHighest, t.onSurfaceVariant);
    }

    /**
     * One app of the grid: its icon (top at y, centred on cx) scaled by k, morphed by g (its share of the focus) from
     * a circle into the 9-sided cookie, and its label under it on up to two lines, lit with the focus
     */
    private void drawIcon(Canvas c, Tile tile, float cx, float y, float k, float g, float cw) {
        Tokens t = d.t;
        float dp = d.dp, s = ICON * dp;
        float rad = s / 2 * (1 + (Tokens.FOCUS_SCALE - 1) * g) * k;
        if (tile.game) {
            // a game the search found: its cover as a small card (a plate with its system's glyph without one),
            // growing with the focus as an icon does, its system's badge at its corner
            float hh = rad, hw = GAME_W / ICON * rad, cr = (Tokens.CORNER_LARGE + 4 * g) * dp;
            if (tile.image != null) d.cover(c, tile, cx - hw, y + s / 2 - hh, cx + hw, y + s / 2 + hh, cr);
            else d.plate(c, tile, cx - hw, y + s / 2 - hh, cx + hw, y + s / 2 + hh, cr, cx, y + s / 2, hh * 0.8f);
        } else
        d.shaped(c, tile, cx, y + s / 2, rad, Shapes.CIRCLE, Shapes.COOKIE9, g, 40f * g);
        // the label, centered on up to two lines: broken for the medium weight (the wider), lit with the focus
        float lw = cw - 16 * dp, on = Math.max(0f, Math.min(1f, g));
        d.text.setTypeface(d.medium);
        d.text.setTextSize(Tokens.LABEL_LARGE * d.sp);
        d.lines(tile, lw);
        if (on <= 0.5f) d.text.setTypeface(d.regular);
        d.text.setColor(d.f(Draw.mix(t.onSurfaceVariant, t.onSurface, on)));
        c.drawText(tile.line1, cx - d.text.measureText(tile.line1) / 2, y + s + 22 * dp, d.text);
        if (tile.line2 != null) c.drawText(tile.line2, cx - d.text.measureText(tile.line2) / 2, y + s + 40 * dp, d.text);
    }
    /** the Apps tab: the grid, its edges, the search pill. current: the tab shown (the focus is in it); a: its opacity */
    private void drawApps(Canvas c, boolean current, float a) {
        Tokens t = d.t;
        float dp = d.dp, top = GRID_TOP * dp, cw = cellW(), W = getWidth(), H = getHeight();
        int cols = cols();
        int first = Math.max(0, (int) (scroll.value / (CELL_H * dp)) * cols - cols);
        // the reflow (a search typed): this tab's, else at rest
        boolean mine = goneTab == APPS;
        float rp = mine ? reflow.value : 1f, ri = mine ? reflowIn.value : 1f;
        boolean flowing = mine && (reflow.moving() || reflowIn.moving() || goneCount > 0);
        if (mine) {
            // what the search took away: where it was, fading and shrinking (effects: no overshoot)
            for (int k = 0; k < goneCount; k++) {
                Tile tile = gone[k];
                int w = tile.was;
                float y = top + (w / cols) * CELL_H * dp - scroll.value;
                if (y > H || y < top - CELL_H * dp) continue;
                d.fade = a * (1f - ri);
                drawIcon(c, tile, SIDE * dp + (w % cols) * cw + cw / 2, y, REFLOW_SCALE + (1f - REFLOW_SCALE) * (1f - ri), 0f, cw);
            }
        }
        if (shown.isEmpty()) {
            // nothing to show: say why, with the stack glyph on a tonal disc (fading in as the last apps go)
            d.fade = a * in.alpha(ENTER_ITEMS) * ri;
            boolean loading = apps.isEmpty();
            String s1 = loading ? "Loading apps…" : "No apps match", s2 = loading ? "One moment" : "Try another name, or clear the search";
            float cy = top + 72 * dp;
            d.fill.setColor(d.f(t.surfaceContainerHigh));
            c.drawCircle(W / 2, cy, 40 * dp, d.fill);
            d.search(c, W / 2, cy, 32 * dp, t.primary);
            d.label(c, s1, (W - d.width(s1, Tokens.TITLE_LARGE, d.regular)) / 2, cy + 84 * dp, Tokens.TITLE_LARGE, d.regular, t.onSurface);
            d.label(c, s2, (W - d.width(s2, Tokens.BODY_MEDIUM, d.regular)) / 2, cy + 110 * dp, Tokens.BODY_MEDIUM, d.regular, t.onSurfaceVariant);
        } else {
            boolean lit = current && area == ITEMS && ringAlpha.target > 0;
            if (lit && ringPlaced) {
                // the focused cell's plate: it glides with the ring, under the icons
                d.fade = a * in.alpha(itemDelay(index));
                float cx = ringX.value + ringW.value / 2, y = ringY.value + scroll.target - scroll.value + in.rise(itemDelay(index)) * ENTER_RISE * dp;
                d.round(c, cx - cw / 2 + 4 * dp, y - 12 * dp, cx + cw / 2 - 4 * dp, y + (CELL_H - 12) * dp, Tokens.CONTAINER * dp,
                        Draw.withAlpha(t.surfaceContainerHigh, ringAlpha.value));
            }
            boolean leftHere = prevTab == APPS && prevArea == ITEMS && growOut.value > 0.001f;
            // (while the grid reflows an app may come from a row out of view: every app is placed, those out of view skipped)
            for (int i = flowing ? 0 : first; i < shown.size(); i++) {
                int col = i % cols, row = i / cols;
                float delay = current ? itemDelay(i) : 0f;
                Tile tile = shown.get(i);
                float cx = SIDE * dp + col * cw + cw / 2, y = top + row * CELL_H * dp, k = 1f, al = 1f;
                if (flowing) {
                    int w = tile.was;
                    if (w >= 0) {
                        // an app the search kept: from its old cell to its new one (spatial)
                        cx += (SIDE * dp + (w % cols) * cw + cw / 2 - cx) * (1f - rp);
                        y += ((w / cols) - row) * CELL_H * dp * (1f - rp);
                    } else {
                        // one the search brought back: it fades and grows in where it goes
                        al = ri;
                        k = REFLOW_SCALE + (1f - REFLOW_SCALE) * ri;
                    }
                }
                y += -scroll.value + in.rise(delay) * ENTER_RISE * dp;
                if (y > H) { if (flowing) continue; break; }
                if (y < top - CELL_H * dp) continue;
                d.fade = a * in.alpha(delay) * al;
                boolean focused = lit && index == i, leaving = !focused && leftHere && prevIndex == i;
                // focused: it grows and morphs from a circle into the 9-sided cookie (a lobe's turn as it does),
                // on the focus's spatial spring; the one left goes back to a circle on its own
                float g = focused ? grow.value : leaving ? growOut.value : 0f;
                drawIcon(c, tile, cx, y, k * (focused ? pressScale() : 1f), g, cw);
            }
        }
        // the grid's ends: solid under the status, the tabs and the search, then fading (it scrolls under them)
        d.fade = 1f;
        float edge = (SEARCH_TOP + SEARCH_H + 12) * dp;
        d.fill.setColor(t.surfaceContainerLowest);
        c.drawRect(-W, 0, 2 * W, edge, d.fill);
        d.unit(c, fade, -W, edge + 12 * dp, 2 * W, edge);
        // and at the foot: the grid fades out above the line that says what the buttons do
        d.unit(c, fade, -W, H - (FOOT + 24) * dp, 2 * W, H - FOOT * dp);
        c.drawRect(-W, H - FOOT * dp, 2 * W, H, d.fill);
        if (in.playing() && current) {
            // (the entrance's black, again over the edges just drawn)
            d.fill.setColor(Draw.withAlpha(0xFF000000, 1f - in.background()));
            c.drawRect(-W, 0, 2 * W, edge + 12 * dp, d.fill);
        }
        d.fade = a * in.alpha(ENTER_SEARCH);
        int save = c.save();
        c.translate(0, in.rise(ENTER_SEARCH) * ENTER_RISE * dp);
        drawSearch(c);
        c.restoreToCount(save);
        drawFoot(c);
        d.fade = 1f;
    }

    /** the foot: what the buttons do where the focus is, at the left; Select, which leaves this screen, at the right */
    private void drawFoot(Canvas c) {
        float dp = d.dp, cy = getHeight() - FOOT * dp / 2, x = SIDE * dp;
        for (int i = 0; i < hintCount; i++) x += d.hint(c, hintButton[i], hintWord[i], x, cy, i == 0 && hintButton[i].equals("A")) + 28 * dp;
        d.hint(c, "SELECT", "Games", getWidth() - SIDE * dp - d.hintWidth("SELECT", "Games"), cy, false);
    }

    /**
     * The Running tab: the task used last as one large card (its last picture under a scrim, what it is, its name,
     * its system and play time when it is a game, and Resume), the others as small cards with a close button each,
     * and Close all. current: the tab shown (the focus is in it); a: its opacity
     */
    private void drawRunning(Canvas c, boolean current, float a) {
        Tokens t = d.t;
        float dp = d.dp, W = getWidth();
        // the reflow (a task closed or come): this tab's, else at rest
        boolean mine = goneTab == RUNNING;
        float rp = mine ? reflow.value : 1f, ri = mine ? reflowIn.value : 1f;
        if (mine) {
            // a card closed: where it was, shrinking and fading away (effects: no overshoot) as the others close up
            for (int k = 0; k < goneCount; k++) {
                Tile tile = gone[k];
                float s = REFLOW_SCALE + (1f - REFLOW_SCALE) * (1f - ri);
                if (tile.was == 0) drawLarge(c, tile, a * (1f - ri), s, 0f, 0f, false);
                else drawSmall(c, tile, smallX(tile.was), 0f, a * (1f - ri), s, 0f);
            }
        }
        if (running.isEmpty()) {
            d.fade = a * in.alpha(ENTER_ITEMS) * ri;
            String s1 = "Nothing running", s2 = "Games and apps you open show up here, ready to go back to";
            float cy = (NOW_TOP + 104) * dp;
            d.fill.setColor(d.f(t.surfaceContainerHigh));
            c.drawCircle(W / 2, cy, 40 * dp, d.fill);
            d.stack(c, W / 2, cy, 52 * dp, t.primary);
            d.label(c, s1, (W - d.width(s1, Tokens.TITLE_LARGE, d.regular)) / 2, cy + 84 * dp, Tokens.TITLE_LARGE, d.regular, t.onSurface);
            d.label(c, s2, (W - d.width(s2, Tokens.BODY_MEDIUM, d.regular)) / 2, cy + 110 * dp, Tokens.BODY_MEDIUM, d.regular, t.onSurfaceVariant);
            drawFoot(c);
            d.fade = 1f;
            return;
        }
        boolean lit = current && area == ITEMS && ringAlpha.target > 0, leftHere = prevTab == RUNNING && prevArea == ITEMS && growOut.value > 0.001f;

        // the large card (a task new to it fades and grows in)
        Tile np = running.get(0);
        float delay = current ? itemDelay(0) : 0f, lift = in.rise(delay) * ENTER_RISE * dp;
        boolean focused = lit && index == 0, leaving = !focused && leftHere && prevIndex == 0, fresh = mine && np.was != 0;
        float g = focused ? grow.value : leaving ? growOut.value : 0f;
        drawLarge(c, np, a * in.alpha(delay) * (fresh ? ri : 1f), (fresh ? REFLOW_SCALE + (1f - REFLOW_SCALE) * ri : 1f) * (focused ? pressScale() : 1f), g, lift, true);

        // the others: small cards with their last picture (or a plate), their name and a close button; those that
        // stay slide from where they were to their place, a new one fades and grows in
        for (int i = 1; i < running.size(); i++) {
            Tile tile = running.get(i);
            float x = smallX(i), k = 1f, al = 1f;
            if (mine && tile.was >= 1) x += (smallX(tile.was) - x) * (1f - rp);
            else if (mine) { al = ri; k = REFLOW_SCALE + (1f - REFLOW_SCALE) * ri; }
            if (x > W || x + RUN_W * dp < 0) continue;
            delay = current ? itemDelay(i) : 0f;
            focused = lit && index == i;
            leaving = !focused && leftHere && prevIndex == i;
            g = focused ? grow.value : leaving ? growOut.value : 0f;
            drawSmall(c, tile, x, in.rise(delay) * ENTER_RISE * dp, a * in.alpha(delay) * al, k * (focused ? pressScale() : 1f), g);
        }
        // "Also running" over them, and Close all at the line's end (they come in after the cards)
        float rest = current ? ENTER_ITEMS + ENTER_ROW_STEP * Math.min(running.size(), 4) : 0f, rise = in.rise(rest) * ENTER_RISE * dp;
        d.fade = a * in.alpha(rest);
        if (running.size() > 1) d.label(c, "Also running", SIDE * dp, ALSO_BASE * dp + rise, Tokens.TITLE_MEDIUM, d.medium, t.onSurfaceVariant);
        float cw = clearW(), x = W - SIDE * dp - cw, y = (ALSO_BASE - 21) * dp + rise;
        d.round(c, x, y, x + cw, y + CLEAR_H * dp, Tokens.PILL, t.surfaceContainerHigh);
        d.label(c, "Close all", x + 16 * dp, y + CLEAR_H * dp / 2 + 5 * dp, Tokens.LABEL_LARGE, d.medium, t.onSurface);
        drawFoot(c);
        d.fade = 1f;
    }

    /** a small card's left edge at rest: card i of the list (1, the first under the large one), scrolled */
    private float smallX(int i) { return SIDE * d.dp + (i - 1) * (RUN_W + 16) * d.dp - runScroll.value; }

    /**
     * The large card: the task's last picture under a scrim (or a plate), what it is, its name, its system and play
     * time when it is a game, and Resume. alpha: its opacity; s: a scale about its centre (a press, the reflow); g: its
     * share of the focus (it grows by NOW_SCALE); lift: the entrance's rise; actions: Resume drawn (not on a closing one)
     */
    private void drawLarge(Canvas c, Tile np, float alpha, float s, float g, float lift, boolean actions) {
        if (alpha <= 0.004f) return;
        Tokens t = d.t;
        float dp = d.dp, W = getWidth();
        d.fade = alpha;
        float k = (1 + (NOW_SCALE - 1) * g) * s;
        float w0 = W - 2 * SIDE * dp, w = w0 * k, h = NOW_H * dp * k, cx = W / 2, cy = (NOW_TOP + NOW_H / 2) * dp + lift;
        float l = cx - w / 2, tp = cy - h / 2, rt = cx + w / 2, b = cy + h / 2, rad = Tokens.CARD_FOCUSED * dp;
        boolean art = np.image != null;
        d.lift(c, l, tp, rt, b, rad, 0.5f + 0.5f * Math.max(0f, Math.min(1f, g)));
        if (art) d.art(c, np, l, tp, rt, b, rad, b - tp);
        else d.plate(c, np, l, tp, rt, b, rad, cx, tp + h * 0.36f, 72 * dp);
        int ink = art ? 0xFFFFFFFF : d.onContainer(np), ink2 = art ? 0xD9FFFFFF : Draw.withAlpha(d.onContainer(np), 0.85f);
        // (a task that is a game has its system as the subtitle: BottomActivity names the game being played)
        String what = np.subtitle != null ? "NOW PLAYING" : "LAST OPENED";
        float sw = d.width(what, Tokens.LABEL_MEDIUM, d.medium) + 20 * dp;
        d.round(c, l + 16 * dp, tp + 16 * dp, l + 16 * dp + sw, tp + 40 * dp, Tokens.PILL, t.primary);
        d.label(c, what, l + 26 * dp, tp + 32.3f * dp, Tokens.LABEL_MEDIUM, d.medium, t.onPrimary);
        float aw = (8 + 24 + 8 + 20) * dp + d.width("Resume", Tokens.TITLE_MEDIUM, d.medium), ah = 40 * dp;
        boolean facts = np.subtitle != null || np.meta != null;
        d.text.setTypeface(d.medium);
        d.text.setTextSize(Tokens.HEADLINE_MEDIUM * d.sp);
        d.text.setColor(d.f(ink));
        d.textIn(c, np, l + 20 * dp, b - (facts ? 50 : 28) * dp, w0 - 60 * dp - aw);
        if (facts) {
            d.system(np);
            float bw = np.subtitle != null ? d.badge(c, np.code, l + 20 * dp, b - 38 * dp, np.accent) : 0;
            String fact = np.meta != null ? np.meta : np.subtitle;
            d.label(c, fact, l + 20 * dp + (bw > 0 ? bw + 8 * dp : 0), b - 23.5f * dp, Tokens.LABEL_LARGE, d.medium, ink2);
        }
        if (!actions) return;
        float ax = rt - 20 * dp - aw, ay = b - 20 * dp - ah;
        d.round(c, ax, ay, ax + aw, ay + ah, Tokens.PILL, t.primary);
        d.button(c, "A", ax + 8 * dp, ay + ah / 2, 24 * dp, t.onPrimary, t.primary);
        d.label(c, "Resume", ax + 40 * dp, ay + ah / 2 + 5.5f * dp, Tokens.TITLE_MEDIUM, d.medium, t.onPrimary);
    }

    /**
     * A small card at x (its left edge at rest): its last picture (or a plate), its name and a close button. lift: the
     * entrance's rise; alpha: its opacity; s: a scale about its centre (a press, the reflow); g: its share of the focus
     */
    private void drawSmall(Canvas c, Tile tile, float x, float lift, float alpha, float s, float g) {
        if (alpha <= 0.004f) return;
        Tokens t = d.t;
        float dp = d.dp, top = RUN_TOP * dp;
        d.fade = alpha;
        float k = (1 + (Tokens.FOCUS_SCALE - 1) * g) * s;
        float w = RUN_W * dp * k, h = RUN_H * dp * k, cx = x + RUN_W * dp / 2, cy = top + lift + RUN_H * dp / 2;
        float l = cx - w / 2, tp = cy - h / 2, rad = Tokens.CORNER_LARGE * dp * k;
        float on = Math.max(0f, Math.min(1f, g));
        d.shadow(c, l, tp, l + w, tp + h, rad, g);
        d.round(c, l, tp, l + w, tp + h, rad, Draw.mix(t.surfaceContainerHigh, t.secondaryContainer, on));
        float pad = 8 * dp * k, thumbH = RUN_THUMB * dp * k, foot = tp + pad + thumbH + RUN_FOOT * dp * k / 2;
        if (tile.image != null) d.art(c, tile, l + pad, tp + pad, l + w - pad, tp + pad + thumbH, rad - pad, 0);
        else d.plate(c, tile, l + pad, tp + pad, l + w - pad, tp + pad + thumbH, rad - pad, cx, tp + pad + thumbH / 2, 48 * dp * k);
        int name = Draw.mix(t.onSurface, t.onSecondaryContainer, on);
        d.text.setTypeface(d.medium);
        d.text.setTextSize(Tokens.TITLE_SMALL * d.sp);
        d.text.setColor(d.f(name));
        d.textIn(c, tile, l + 14 * dp, foot + 1 * dp, RUN_W * dp - 60 * dp);
        float bx = l + w - 24 * dp * k, by = foot - 4 * dp;
        d.fill.setColor(d.f(Draw.mix(t.surfaceContainerHighest, Draw.withAlpha(t.onSecondaryContainer, 0.14f), on)));
        c.drawCircle(bx, by, 12 * dp * k, d.fill);
        d.cross(c, bx, by, 8 * dp * k, name);
    }
}
