package org.hypnos.thormenu;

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
 * Gamepad focus is one highlight that moves between rows and buttons on a spring: the focused item grows by the same
 * amount on every side (1.06 of its height), its card morphs from 16 to 28 dp; the highlight (secondaryContainer and
 * a 3 dp primary outline 3 dp outside it) keeps its full opacity as it moves, only the words' colour fades (effects).
 *
 * Motion (Material 3 Expressive: springs only, Theme17): the view draws its own way in and out, so the window has no
 * animation of its own. In: the scrim fades in (effects); the panel rises from the bottom edge (the Thor key's
 * edge) and grows from 0.92 (spatial default); then the tabs, the title and chip, each visible row and each bar
 * button fade in and rise, one after another (Theme17.STAGGER_MS apart, each on its own spring). Out (about 215 ms,
 * effects-led): everything fades on effects default while the panel sinks and shrinks a little (standard spatial
 * fast); the host's window goes when the fade is at rest. A tab change is a fade-through: the old page fades out
 * (effects fast) sliding away while the new page's rows come in from the side, staggered, so a page is always on
 * screen. The list scrolls on a spring (standard spatial default); rows that come, go or move when the model changes
 * (an app closed, the list read) fade in, fade out and slide to their new places, the focus staying on its row or
 * button. A press squeezes the item to 0.94 and back (spatial fast); a switch's thumb moves and morphs from a
 * circle to the HypnOS cookie when it turns on (Shapes, the morph spring); a stepped slider's handle springs to its
 * new place; a wait shows Material 3's loading indicator (Shapes.loading) once it lasts 150 ms.
 *
 * Frame pacing: one view and a canvas (nothing to inflate or lay out); onDraw allocates nothing (strings are made
 * when values change; Paint, RectF, Path and the radii are fields; springs are closed-form, Theme17.Spring; shapes
 * are precomputed tables). It invalidates per frame only while a spring is moving or a loading indicator turns.
 * Time is animator time (ValueAnimator.getDurationScale(); 0: every spring at rest at once, the indicator still).
 * Input never waits on an animation: keys act on the model from the first frame.
 *
 * The pad: up and down move through the rows and on to the bar, and round again (up from the first row is the bar,
 * down from the bar the first row); left and right change a row (or move along the bar); A changes a choice or a
 * switch, or runs an action; B closes (back to the game); L1 and R1 change the tab; Y takes a screenshot and X closes
 * the game (asked once), from anywhere in the menu, except on an app's row of the Apps tab, where X closes that app
 * (asked once too: the row says "Press X again"). Every button that does something is drawn where it acts: L1 and
 * R1 beside the tabs, B, Y and X in the bar's buttons, and what the d-pad, A (and X on an app's row) do to the focused
 * item in the line at the foot, beside one plain sentence on what the item is (Row.help). A dimmed row says why on a
 * second line under its label (Row.offShort), and in a whole sentence at the foot while focused (Row.off).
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
        /** X on a row: true if the row has a close of its own (an app on the Apps tab), else X is Close game */
        default boolean closeRow(Row r) { return false; }
    }

    static final String[] FOOTER = { "Resume", "Home", "Screenshot", "Close game" };
    /** the button that does the same from anywhere in the menu ("": none; Home is the Home button's) */
    static final String[] FOOTER_KEY = { "B", "", "Y", "X" };
    static final String[] FOOTER_HELP = { "Back to the game", "The game keeps running behind Home",
        "A picture of the game, without this menu", "Unsaved progress is lost" };
    static final int RESUME = 0, SCREENSHOT = 2, CLOSE_GAME = 3;
    /** with no game behind the menu, and Close game asking */
    static final String NO_GAME = "Close menu", NO_GAME_HELP = "Nothing is running behind this menu", CONFIRM = "Press again",
        CONFIRM_HELP = "Press X or A once more to close the game";
    // what the pad does to the focused item, for the line at the foot
    static final String HINT_ADJUST = "Adjust", HINT_CHANGE = "Change", HINT_SWITCH = "On / off", HINT_SELECT = "Select",
        HINT_CLOSE = "Close";
    /** an app row's X asking (Menu.closeRow), in place of its value */
    static final String ASK_ROW = "Press X again";

    // the entrance's choreography (ms after the first frame): what comes in when
    static final long TABS_AT = 30, HEADER_AT = 60, ROWS_AT = 90, FOOTER_AT = 120;
    /** the visible rows that stagger (any below them come in with the last) */
    static final int STAGGERED = 9;
    /** a page change fades through: the new page's rows start this long after the old page starts to fade (ms) */
    static final long THROUGH_MS = 30;
    /** words replaced in the same place (the foot's sentence, the chip's, a button's label) wait longer: the old words
     *  are nearly gone (effects fast, under a twentieth) before the new ones come, and what is left of them goes as the
     *  new ones come, so the two never read on top of each other (Material's fade through: out, then in) */
    static final long WORDS_THROUGH_MS = 80;
    /** the rows of a page the view keeps track of as drawn (past it rows don't animate their moves); rows leaving */
    private static final int MAX_ROWS = 64, MAX_LEAVING = 8;

    private final Callbacks cb;
    private final float dp, sp;
    private Theme17 theme;
    private String[] tabs = new String[0];
    private List<Row>[] rows;
    private int tab, sel;           // sel: a row index, or rows.size() + i for bar button i
    /** how many rows sel was counted against (a list that changes keeps a bar button focused where it is) */
    private int selN = -1;
    private String stats = "", title = "";
    /** the title being replaced: it fades out (effects fast) before the new one comes */
    private String titleOld = "";
    /** it was a page's heading (at the left) rather than the menu's game (at the right); when the new one comes in */
    private boolean titleOldHead;
    private long titleInAt = -1;
    private boolean hasGame = true, confirm;
    private Drawable[] icons;       // per row of the iconsTab tab, or null
    private int iconsTab = -1;
    private long iconsAt = -1;
    // the bar's buttons (the Thor menu's by default; HypnOS settings gives its own: setHub)
    private String[] footer = FOOTER, footerKey = FOOTER_KEY, footerHelp = FOOTER_HELP;
    /** HypnOS settings (HubModel): no game behind it, pages instead of a fixed set of tabs, X and Y do nothing */
    private boolean hub;
    /** the pad's drawing (PadArt): ART_SIDE beside the rows (the Controller page), ART_FULL the page itself (Help) */
    static final int ART_NONE = 0, ART_SIDE = 1, ART_FULL = 2;
    private PadArt art;
    private int artMode, lit, litFrom, forced;
    private long litAt = -1;
    private Guide.Label[] guide;    // ART_FULL: the labels around the drawing (Guide.PAGES[i])
    // the drawing as the last frame drew it: a page change takes the page shown (the new page's drawing is set first)
    private int drawnArt;
    private Guide.Label[] drawnGuide;
    /** the art the rows are laid out beside (artMode, but the leaving page's while that is drawn) */
    private int layoutArt;

    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint label = new Paint(Paint.ANTI_ALIAS_FLAG), value = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint tabP = new Paint(Paint.ANTI_ALIAS_FLAG), titleP = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint hintP = new Paint(Paint.ANTI_ALIAS_FLAG), helpP = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint subP = new Paint(Paint.ANTI_ALIAS_FLAG);    // a dimmed row's reason, under its label
    private final Paint headP = new Paint(Paint.ANTI_ALIAS_FLAG);   // a settings page's name
    private final RectF rect = new RectF();
    private final Path path = new Path(), box = new Path(), shape = new Path();
    private final float[] radii = new float[8];

    // layout (px)
    private final float pad, tabTop, tabH, chipTop, chipH, headerH, footerH, btnH, rowH, gap, inset, trackH;
    private float segW;
    /** a group heading's height above its first row; the foot line's height; a shoulder badge's width and its gap */
    private final float secH, hintH, keyW, keyGap;
    /** where this page's slider tracks start (the same for every slider of a page; worked out per frame) */
    private float trackX0;

    // motion (uptime ms; -1: not yet / none)
    private long openAt = -1, closeAt = -1, tabAt = -1, focusAt = -1, rowsAt = -1, titleAt = -1, statsAt = -1,
        statsWaitAt = -1, pressAt = -1, releaseAt = -1, confirmAt = -1, chipAt = -1, helpAt = -1;
    private Runnable onClosed;
    private final Runnable closeFallback = this::finishClose;
    private int tabFrom, selFrom = -1, rowsDir, pressed = -1, lastCount = -1;
    private final RectF hl = new RectF(), hlFrom = new RectF(), hlTo = new RectF();
    private float hlRadius, hlFromRadius, hlToRadius;
    /** the highlight's speed when its move started (px/s: left, top, right, bottom, corner), carried from the move a
     *  key interrupted, so it never stops for a frame; and the scroll offset its start was last drawn at */
    private final float[] hlV = new float[5];
    private float hlDy;
    /** the highlight was drawn; it was on a row (it moves with the list's scroll); the scroll it was drawn at */
    private boolean hlValid, hlOnRow, hlFromRow;
    private float hlFromScroll;
    // the list's scroll: where it rests (scroll), where it springs from (scrollFrom, at scrollAt), where it is drawn (sc)
    private float scroll, scrollFrom, sc, scrollV;
    private long scrollAt = -1;
    /** the tabs' selection: where it springs from (in tabs) and the speed it had then (tabs/s), at tabAt */
    private float segFrom, segV;
    // the chip: its width springs from chipFrom (at chipAt) to the new text's; the old text fades out (statsOld)
    private float chipW = -1, chipFrom;
    private String statsOld = "";
    // the foot line: the sentence and the hints, the old ones fading out while the new fade in
    private String help = "", helpOld = "";
    private int hints = -1, hintsOld = -1;
    // the rows as last drawn (for a list that changes: who moved, who went)
    private final Row[] drawn = new Row[MAX_ROWS];
    private int nDrawn, drawnTab = -1;
    private final boolean[] kept = new boolean[MAX_ROWS];
    private Row focusRow;           // the focused row as last drawn (a list that changes keeps it focused)
    // rows taken out of the list, drawn where they were while they fade
    private final Row[] leaving = new Row[MAX_LEAVING];
    private final float[] leavingY = new float[MAX_LEAVING];
    private final long[] leavingAt = new long[MAX_LEAVING];
    private final Drawable[] leavingIcon = new Drawable[MAX_LEAVING];
    private int nLeaving;
    // the page that was shown before a tab or page change, drawn leaving (fading, sliding away) under the new one
    private final Row[] outRows = new Row[MAX_ROWS];
    private final float[] outY = new float[MAX_ROWS];
    private final Drawable[] outIcons = new Drawable[MAX_ROWS];
    private int nOut, outArt, outDir;
    private Guide.Label[] outGuide;
    private long outAt = -1;
    private float outTrackX0;
    // per frame: the time, whether anything still moves, the menu's opacity (the exit), and the item being drawn's
    // opacity and offset
    private long now;
    private boolean moving;
    private float out = 1, a = 1, ox, oy;
    // a switch as drawn: size (spatial fast), position (standard spatial), track color (effects), thumb color (effects
    // fast), shape (morph)
    private float swQ, swX, swE, swT, swM;

    MenuView(Context c, Callbacks cb, Theme17 theme) {
        super(c);
        this.cb = cb;
        this.theme = theme;
        dp = c.getResources().getDisplayMetrics().density;
        sp = dp * c.getResources().getConfiguration().fontScale;
        pad = 16 * dp;
        tabTop = 12 * dp; tabH = 44 * dp; segW = 96 * dp;
        chipTop = 64 * dp; chipH = 28 * dp; headerH = 100 * dp;
        hintH = 24 * dp; secH = 32 * dp; keyW = 28 * dp; keyGap = 6 * dp;
        btnH = 44 * dp; footerH = btnH + 22 * dp + hintH;
        rowH = 52 * dp; gap = 4 * dp; inset = 8 * dp; trackH = 16 * dp;
        Typeface medium = Typeface.create(Theme17.FAMILY_MEDIUM, Typeface.NORMAL);
        fill.setStyle(Paint.Style.FILL);
        stroke.setStyle(Paint.Style.STROKE);
        label.setTextSize(Theme17.BODY_LARGE * sp); label.setTypeface(Typeface.DEFAULT);
        value.setTextSize(Theme17.LABEL_LARGE * sp); value.setTypeface(medium);
        tabP.setTextSize(Theme17.LABEL_LARGE * sp); tabP.setTypeface(medium);
        titleP.setTextSize(Theme17.TITLE_MEDIUM * sp); titleP.setTypeface(medium);
        hintP.setTextSize(Theme17.LABEL_MEDIUM * sp); hintP.setTypeface(medium);
        helpP.setTextSize(Theme17.BODY_MEDIUM * sp); helpP.setTypeface(Typeface.DEFAULT);
        subP.setTextSize(Theme17.LABEL_MEDIUM * sp); subP.setTypeface(Typeface.DEFAULT);
        headP.setTextSize(Theme17.TITLE_LARGE * sp); headP.setTypeface(medium);
        setFocusable(true);
        setFocusableInTouchMode(true);
        Shapes.outline(shape, Shapes.CIRCLE, Shapes.CIRCLE, 0, 0, 0, 1, 0); // (sizes the morph path's storage now)
    }

    void setTheme(Theme17 t) { theme = t; invalidate(); }

    /** HypnOS settings: its own bar (the first button is the way back, B), no game, X and Y unused */
    void setHub(String[] footer, String[] keys, String[] help) {
        hub = true;
        this.footer = footer; footerKey = keys; footerHelp = help;
        hasGame = false;
        art = new PadArt(dp, sp);
    }

    /**
     * A page of HypnOS settings in place of the one shown: its tabs (none, or Help's three), its rows, the focus, and
     * the way its rows come in (dir +1: a page opened, from the right, the old page leaving to the left; -1: back; 0:
     * in place: rows that stay move to their new places, rows that went fade out, new rows fade in).
     */
    void setPage(String[] tabs, List<Row>[] rows, int tab, int sel, int dir) {
        if (dir != 0) leave(dir);
        final boolean head = this.tabs.length == 0;
        this.tabs = tabs;
        this.rows = rows;
        this.tab = tabFrom = Math.max(0, Math.min(tab, rows.length - 1));
        segFrom = this.tab; segV = 0;
        icons = null; iconsTab = -1; pressed = -1;
        float widest = 0;
        for (String t : tabs) widest = Math.max(widest, tabP.measureText(t));
        segW = Math.max(96 * dp, widest + 28 * dp);
        if (dir != 0) {
            this.sel = sel;
            scrollTo(0, false);
            clampSel();
            if (hlValid) {
                titleAt = SystemClock.uptimeMillis(); rowsAt = titleAt + THROUGH_MS; rowsDir = dir;
                titleOld = title; titleOldHead = head; titleInAt = titleAt + (title.isEmpty() ? 0 : WORDS_THROUGH_MS);
            }
            selFrom = -1;
            focusMoved(false);
        } else {
            final int was = this.sel;
            relist(sel);
            if (this.sel != was) { selFrom = was; focusMoved(true); }
        }
        selN = nRows();
        if (getHeight() > 0) keepVisible();
        relight();
        invalidate();
    }

    /** the pad's drawing on this page (ART_*), and the labels around it when it is the page (Help) */
    void setArt(int mode, Guide.Label[] guide) { artMode = layoutArt = mode; this.guide = guide; relight(); invalidate(); }

    /** the controls lit on the drawing whatever the focus (the remap flow's pressed button); 0: the focused row's */
    void setLit(int mask) { forced = mask; release(); relight(); invalidate(); } // (a press the flow took is let go)

    private void relight() {
        final int n = nRows();
        final int want = forced != 0 ? forced : sel < n ? cur().get(sel).lit : 0;
        if (want == lit) return;
        litFrom = lit; lit = want; litAt = SystemClock.uptimeMillis();
    }
    int sel() { return sel; }

    void setModel(String[] tabs, List<Row>[] rows) {
        this.tabs = tabs;
        this.rows = rows;
        if (tab >= tabs.length) tab = 0;
        // a page that was empty (loading) and now has rows: they come in, staggered
        final boolean arrived = lastCount == 0 && nRows() > 0 && closeAt < 0;
        final int was = sel;
        relist(-1);
        if (arrived) { rowsAt = SystemClock.uptimeMillis(); rowsDir = 0; }
        if (sel != was && sel < nRows() && was < selN) { selFrom = was; focusMoved(true); }
        selN = nRows();
        relight();
        invalidate();
    }

    /**
     * The current page's list changed (read again, a row gone or come): the focus stays on its row (or bar button),
     * rows that stay spring from where they were drawn to their new places, rows that went fade out where they were,
     * new rows fade in. want >= 0: the focus the caller asks for instead.
     */
    private void relist(int want) {
        final List<Row> rs = cur();
        final int n = rs.size();
        if (want >= 0) sel = want;
        else if (selN >= 0 && sel >= selN) sel = n + (sel - selN); // (a bar button stays the one focused)
        else if (focusRow != null && sel < selN) {
            int at = -1;
            for (int i = 0; i < n && at < 0; i++) if (same(rs.get(i), focusRow)) at = i;
            sel = at >= 0 ? at : Math.min(sel, Math.max(0, n - 1));
            // (its row went: the highlight moves from where it is onto the row that takes its place, as that moves)
            if (at < 0) { selFrom = -1; focusMoved(true); }
        }
        clampSel();
        if (!hlValid || drawnTab != tab || nDrawn == 0) return;
        final long t = SystemClock.uptimeMillis();
        for (int j = 0; j < nDrawn; j++) kept[j] = false;
        for (int i = 0; i < n && i < MAX_ROWS; i++) {
            final Row r = rs.get(i);
            int j = -1;
            for (int q = 0; q < nDrawn && j < 0; q++) if (!kept[q] && same(drawn[q], r)) j = q;
            if (j < 0) { r.bornAt = t; continue; }
            kept[j] = true;
            final Row d = drawn[j];
            final float was = d.lastY + shift(d, t, false), y = rowY(rs, i);
            if (d != r) { r.flipAt = d.flipAt; r.flipQ = d.flipQ; r.flipE = d.flipE; r.flipM = d.flipM; r.bornAt = d.bornAt; }
            if (Math.abs(was - y) > 0.5f) { r.shiftFrom = was - y; r.shiftAt = t; }
            r.lastY = y;
        }
        for (int j = 0; j < nDrawn; j++) {
            if (kept[j]) continue;
            final Row d = drawn[j];
            final float y = d.lastY + shift(d, t, false);
            if (y + rowH < sc || y > sc + boxBottom() - boxTop()) continue; // (out of sight: nothing to see go)
            final int slot = nLeaving < MAX_LEAVING ? nLeaving++ : MAX_LEAVING - 1;
            leaving[slot] = d; leavingY[slot] = y; leavingAt[slot] = t;
            leavingIcon[slot] = icons != null && iconsTab == tab && j < icons.length ? icons[j] : null;
        }
        nDrawn = 0; // (until the next frame draws the new list)
    }

    /** the same row in a list read again: the same object, or the same key and label */
    private static boolean same(Row a, Row b) { return a == b || a.key.equals(b.key) && a.label.equals(b.label); }

    void setTab(int t) {
        if (t != tab && hlValid) {
            leave(t > tab ? 1 : -1);
            // (the selection springs on from where it is drawn, at its speed: a quick second R1 never makes it jump)
            final long now = SystemClock.uptimeMillis();
            final float st = since(tabAt, now);
            final Theme17.Spring sp = Theme17.SPATIAL_DEFAULT;
            final float shown = segFrom + (tab - segFrom) * sp.value(st) + segV * sp.kick(st);
            segV = sp.speed(st, segFrom, tab, segV);
            segFrom = shown;
            tabFrom = tab;
            tabAt = now;
            rowsAt = tabAt + THROUGH_MS;
            rowsDir = t > tab ? 1 : -1;
        } else { tabFrom = t; segFrom = t; segV = 0; }
        tab = t; sel = 0; scrollTo(0, false); focusMoved(false);
        selN = nRows();
        iconsAt = -1;
        invalidate();
    }
    int tab() { return tab; }

    /** the page shown now starts leaving (a tab or page change): it is drawn fading and sliding away (dir) */
    private void leave(int dir) {
        if (!hlValid || drawnTab < 0) return;
        final long t = SystemClock.uptimeMillis();
        nOut = Math.min(nDrawn, MAX_ROWS);
        for (int i = 0; i < nOut; i++) {
            outRows[i] = drawn[i];
            outY[i] = drawn[i].lastY + shift(drawn[i], t, false) - sc;
            outIcons[i] = icons != null && iconsTab == drawnTab && i < icons.length ? icons[i] : null;
        }
        outArt = drawnArt; outGuide = drawnGuide; outDir = dir; outTrackX0 = trackX0;
        outAt = t;
        nLeaving = 0;
    }

    void setStats(String s) {
        final long t = SystemClock.uptimeMillis();
        if (s.isEmpty()) { if (!stats.isEmpty() || statsWaitAt < 0) statsWaitAt = t; }
        else if (stats.isEmpty()) statsAt = t;
        if (!s.equals(stats)) {
            // (the chip's width springs to the new text's; the old text fades out as the new fades in)
            if (chipW >= 0 && hlValid) { chipFrom = chipW; chipAt = t; statsOld = stats; }
            else statsOld = "";
        }
        stats = s;
        invalidate();
    }

    void setTitle(String s) {
        s = s == null ? "" : s;
        if (hlValid && !s.equals(title)) {
            final long t = SystemClock.uptimeMillis();
            if (t != titleAt) { titleOld = title; titleOldHead = tabs.length == 0; } // (else a page change just did)
            titleAt = t;
            titleInAt = t + (titleOld.isEmpty() ? 0 : WORDS_THROUGH_MS);
        }
        title = s;
        invalidate();
    }
    /** the icons of the current tab's rows (the Apps tab's); they fade in over their places */
    void setIcons(Drawable[] d) {
        if ((icons == null || iconsTab != tab) && d != null && hlValid) iconsAt = SystemClock.uptimeMillis();
        icons = d; iconsTab = tab;
        invalidate();
    }

    /** is a game behind the menu: without one the first button closes the menu and Close game is off */
    void setGame(boolean has) { hasGame = has; if (!has) confirm = false; invalidate(); }

    /** Close game asks ("Press again", in the error color) or no longer does; the button fades between the two */
    void setConfirm(boolean on) {
        on = on && hasGame;
        if (on != confirm && hlValid) confirmAt = SystemClock.uptimeMillis();
        confirm = on;
        invalidate();
    }
    void reset() { sel = 0; scrollTo(0, false); }

    /**
     * Close: the exit plays (effects-led, about 215 ms in animator time), then done runs (the host takes the window
     * away); keys are no longer ours meanwhile. If no frame is drawn (the screen went off), done runs anyway, a
     * little after the exit would have ended.
     */
    void animateOut(Runnable done) {
        if (closeAt >= 0) return;
        onClosed = done;
        closeAt = SystemClock.uptimeMillis();
        float s = Math.max(0f, ValueAnimator.getDurationScale());
        postDelayed(closeFallback, (long) (Theme17.EFFECTS_DEFAULT.settleMs * s) + 300);
        invalidate();
    }

    boolean closing() { return closeAt >= 0; }

    private void finishClose() {
        if (onClosed == null) return;
        Runnable r = onClosed;
        onClosed = null;
        removeCallbacks(closeFallback);
        post(r);
    }

    private List<Row> cur() { return rows[tab]; }
    private int nRows() { return rows == null ? 0 : cur().size(); }
    private void clampSel() { sel = Math.max(0, Math.min(sel, nRows() + footer.length - 1)); }

    /** the focus moved: the highlight springs from where it is drawn now (inList: from its row's place in the list) */
    private void focusMoved(boolean inList) {
        final long t = SystemClock.uptimeMillis();
        if (hlValid) {
            // (its speed now, from the move it was making: the new move starts with it)
            final float ft = since(focusAt, t);
            final Theme17.Spring s = Theme17.SPATIAL_FAST;
            hlV[0] = s.speed(ft, hlFrom.left, hlTo.left, hlV[0]);
            hlV[1] = s.speed(ft, hlFrom.top + hlDy, hlTo.top, hlV[1]);
            hlV[2] = s.speed(ft, hlFrom.right, hlTo.right, hlV[2]);
            hlV[3] = s.speed(ft, hlFrom.bottom + hlDy, hlTo.bottom, hlV[3]);
            hlV[4] = s.speed(ft, hlFromRadius, hlToRadius, hlV[4]);
            hlFrom.set(hl.left, hl.top, hl.right, hl.bottom); hlFromRadius = hlRadius;
            hlFromRow = inList && hlOnRow; hlFromScroll = sc;
        }
        focusAt = t;
    }

    /** the list scrolls to target: on a spring from where it is drawn (animate), or at once */
    private void scrollTo(float target, boolean animate) {
        final long t = SystemClock.uptimeMillis();
        if (!animate || !hlValid) { scrollAt = -1; sc = target; scrollV = 0; }
        else if (target != scroll) {
            // (from where it is drawn, at the speed it has: a scroll interrupted by the next key never pauses)
            final float st = since(scrollAt, t);
            final float from = shownScroll(t);
            scrollV = scrollAt < 0 ? 0 : Theme17.STANDARD_SPATIAL_DEFAULT.speed(st, scrollFrom, scroll, scrollV);
            scrollFrom = from; scrollAt = t;
        }
        scroll = target;
    }

    private float shownScroll(long t) {
        if (scrollAt < 0) return scroll;
        final float st = since(scrollAt, t);
        return scrollFrom + (scroll - scrollFrom) * Theme17.STANDARD_SPATIAL_DEFAULT.value(st) + scrollV * Theme17.STANDARD_SPATIAL_DEFAULT.kick(st);
    }

    /** ms since start, in animator time (the developer option's duration scale; 0: animations off, at the end) */
    private static float since(long start, long now) {
        float s = ValueAnimator.getDurationScale();
        if (start < 0 || s <= 0) return Float.MAX_VALUE;
        return (now - start) / s;
    }

    /** a spring at t: notes whether it still moves (another frame), returns its value */
    private float spring(Theme17.Spring s, float t) {
        if (!s.settled(t)) moving = true;
        return s.value(t);
    }

    /** a row's offset from its place in the list (px) at t: it springs back after a row above it came or went */
    private float shift(Row r, long t, boolean frame) {
        if (r.shiftAt < 0) return 0;
        final float st = since(r.shiftAt, t);
        if (Theme17.STANDARD_SPATIAL_DEFAULT.settled(st)) { if (frame) r.shiftAt = -1; return 0; }
        return r.shiftFrom * (1 - (frame ? spring(Theme17.STANDARD_SPATIAL_DEFAULT, st) : Theme17.STANDARD_SPATIAL_DEFAULT.value(st)));
    }

    /** an item coming in at start: its opacity into a (with the exit's), its rise (px, rise at most) returned */
    private float enter(long start, float rise) {
        final float t = since(start, now);
        a = out * spring(Theme17.EFFECTS_DEFAULT, t);
        return (1 - spring(Theme17.STANDARD_SPATIAL_DEFAULT, t)) * rise;
    }

    /** row i's opacity and offset (a, ox, oy): the entrance (rising) or a page change (from the side), staggered; a
     *  row new to a list already shown fades in */
    private void rowMotion(Row r, int i) {
        // (a page change: the rows come in from the focused one outward, where the highlight already is)
        final int j = Math.max(0, Math.min(STAGGERED, rowsDir != 0 && sel < nRows() ? Math.abs(i - sel) : i - (int) (sc / (rowH + gap))));
        final float off = enter(rowsAt + j * (rowsDir == 0 ? Theme17.STAGGER_MS : 25), 1);
        ox = rowsDir * off * 32 * dp;
        oy = rowsDir == 0 ? off * 16 * dp : 0;
        if (r.bornAt >= 0) {
            final float bt = since(r.bornAt, now);
            if (Theme17.EFFECTS_DEFAULT.settled(bt)) r.bornAt = -1; else a *= spring(Theme17.EFFECTS_DEFAULT, bt);
        }
    }

    /** item's press squeeze: down at pressAt, up at releaseAt (at least 80 ms later), on spatial fast */
    private float squeeze(int item) {
        if (item != pressed) return 1;
        float in = spring(Theme17.SPATIAL_FAST, since(pressAt, now)), back = 0;
        if (releaseAt >= 0) back = spring(Theme17.SPATIAL_FAST, since(Math.max(releaseAt, pressAt + 80), now));
        return 1 - (1 - Theme17.PRESS_SCALE) * (in - back);
    }

    /** how much item i has the focus, on spatial fast (for its round control's emphasis) */
    private float emphasis(int i) {
        if (i != sel && i != selFrom) return 0;
        float f = hlValid ? spring(Theme17.SPATIAL_FAST, since(focusAt, now)) : 1;
        return i == sel ? f : 1 - f;
    }

    /** how much item i's text has the focus's color (onSecondaryContainer): a fade on effects default, both ways */
    private float focusInk(int i) {
        if (i != sel && i != selFrom) return 0;
        float f = hlValid ? spring(Theme17.EFFECTS_DEFAULT, since(focusAt, now)) : 1;
        return i == sel ? f : 1 - f;
    }

    /** a loading indicator's opacity: in once a wait (busyAt) lasts WAIT_SHOWN_AFTER_MS, out once done (idleAt) */
    private float waitAlpha(long busyAt, long idleAt) {
        if (busyAt < 0) return 0;
        final long shownAt = busyAt + Theme17.WAIT_SHOWN_AFTER_MS;
        if (idleAt < busyAt) return spring(Theme17.EFFECTS_DEFAULT, since(shownAt, now));
        final float s = ValueAnimator.getDurationScale();
        if (s <= 0 || idleAt <= shownAt) return 0;
        final float reached = Theme17.EFFECTS_DEFAULT.value((idleAt - shownAt) / s);
        return reached * (1 - spring(Theme17.EFFECTS_DEFAULT, since(idleAt, now)));
    }

    /** a fade between two states on effects default: toward on since at; at rest without a change (at < 0) */
    private float fade(boolean on, long at) {
        if (at < 0) return on ? 1 : 0;
        final float e = spring(Theme17.EFFECTS_DEFAULT, since(at, now));
        return on ? e : 1 - e;
    }

    /** a color at the current item's opacity (a), times its own */
    private int ink(int color) { return Theme17.alpha(color, a); }
    private int ink(int color, float own) { return Theme17.alpha(color, a * own); }

    /** a slider's handle where it is drawn: springing from where it was to its value after a step */
    private float shownValue(Row r, long at) {
        if (r.movedAt < 0 || r.value < 0) return r.value;
        float t = since(r.movedAt, at);
        // (the speed carried from an earlier step may run it on a little at an end of the track: held at the end)
        final float kv = r.fromV * Theme17.STANDARD_SPATIAL_FAST.kick(t);
        final float p = at == now ? spring(Theme17.STANDARD_SPATIAL_FAST, t) : Theme17.STANDARD_SPATIAL_FAST.value(t);
        return Math.max(0f, Math.min(1f, r.from + (r.value - r.from) * p + kv));
    }

    // ---- geometry ---------------------------------------------------------------------------------------------------
    private float boxTop() { return headerH; }
    private float boxBottom() { return getHeight() - footerH; }
    /** row i's top on screen as drawn: its place, the list's scroll, and its spring after a move */
    private float rowTop(List<Row> rs, int i) { return boxTop() + inset + rowY(rs, i) - sc + shift(rs.get(i), now, true); }
    /** row i's place in its list (px from the list's top): the rows before it, and every group heading down to its own */
    private float rowY(List<Row> rs, int i) {
        float y = i * (rowH + gap);
        for (int j = 0; j <= i && j < rs.size(); j++) if (!rs.get(j).section.isEmpty()) y += secH;
        return y;
    }
    private float rowLeft() { return pad + inset + (layoutArt == ART_SIDE ? paneW() : 0); }
    /** the drawing's share of the page beside the rows */
    private float paneW() { return (getWidth() - 2 * pad - 2 * inset) * 0.4f; }
    private float rowRight() { return getWidth() - pad - inset; }
    private float btnW() { return (getWidth() - pad * (footer.length + 1)) / footer.length; }
    private float btnLeft(int i) { return pad + i * (btnW() + pad); }
    private float btnTop() { return getHeight() - footerH + 10 * dp; }
    /** how far the focus highlight may reach along the bar: the end buttons' focused size */
    private float hlBarL() { return btnLeft(0) - btnH / 2 * (Theme17.FOCUS_SCALE - 1); }
    private float hlBarR() { return btnLeft(footer.length - 1) + btnW() + btnH / 2 * (Theme17.FOCUS_SCALE - 1); }
    private float tabLeft(float i) { return pad + keyW + keyGap + i * segW; }
    /** where the header's free part starts: past the tabs and the R1 badge */
    private float tabsRight() { return tabs.length == 0 ? 0 : tabLeft(tabs.length) + keyGap + keyW; }
    /** where a page's slider tracks start: past its longest slider label, and half way across at least (no drawing) */
    private float trackLeft(List<Row> rs, int w) {
        float lw = 0;
        for (int i = 0; i < rs.size(); i++) if (rs.get(i).kind == Row.SLIDER) lw = Math.max(lw, label.measureText(rs.get(i).label));
        final float past = rowLeft() + 16 * dp + lw + 24 * dp;
        return layoutArt == ART_SIDE ? past : Math.max(w * 0.5f, past);
    }
    /** where a slider's track ends: before its value column, as wide as its widest value (the track never changes) */
    private float trackRight(Row r) {
        return rowRight() - 16 * dp - Math.max(value.measureText(r.widest), value.measureText(r.valueText)) - 16 * dp;
    }

    /** the focused item's rest rectangle and corner, into rect; returns the corner */
    private float focusRect() {
        final int n = nRows();
        if (sel < n) {
            float y = rowTop(cur(), sel);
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
        now = SystemClock.uptimeMillis();
        moving = false;
        if (openAt < 0) { openAt = now; rowsAt = now + ROWS_AT; rowsDir = 0; } // (the entrance starts with its first frame)
        layoutArt = artMode;

        // in: the scrim fades in (effects default); the panel rises from the bottom edge and grows (spatial default)
        // out: everything fades (effects default) while the panel sinks and shrinks a little (standard spatial fast)
        final float ot = since(openAt, now);
        final float scrimIn = spring(Theme17.EFFECTS_DEFAULT, ot);
        final float rise = spring(Theme17.SPATIAL_DEFAULT, ot);
        float drop = 0, shrink = 0;
        out = 1;
        if (closeAt >= 0) {
            final float ct = since(closeAt, now);
            out = 1 - Theme17.EFFECTS_DEFAULT.value(ct);
            final float q = Theme17.STANDARD_SPATIAL_FAST.value(ct);
            drop = q * 24 * dp;
            shrink = q * 0.04f;
            if (Theme17.EFFECTS_DEFAULT.settled(ct)) finishClose(); else moving = true;
        }
        fill.setColor(Theme17.alpha(k[Theme17.SURFACE_DIM], 0.96f * scrimIn * out));
        c.drawRect(0, 0, w, h, fill);
        if (rows == null) { if (moving) postInvalidateOnAnimation(); return; }
        // the list's scroll as drawn: springing to where it rests
        if (scrollAt >= 0) {
            final float st = since(scrollAt, now);
            sc = scrollFrom + (scroll - scrollFrom) * spring(Theme17.STANDARD_SPATIAL_DEFAULT, st)
                + scrollV * Theme17.STANDARD_SPATIAL_DEFAULT.kick(st);
            if (Theme17.STANDARD_SPATIAL_DEFAULT.settled(st)) { scrollAt = -1; scrollV = 0; }
        } else sc = scroll;
        c.save();
        final float scale = 0.92f + 0.08f * rise - shrink;
        c.translate(0, (1 - rise) * 64 * dp + drop);
        c.scale(scale, scale, w / 2f, h);

        drawHeader(c, k, w);

        // the rows' container (28 dp): the panel itself, fading in with the scrim
        a = out * scrimIn;
        final float top = boxTop(), bottom = boxBottom();
        rect.set(pad, top, w - pad, bottom);
        fill.setColor(ink(k[Theme17.SURFACE_CONTAINER]));
        c.drawRoundRect(rect, Theme17.CONTAINER * dp, Theme17.CONTAINER * dp, fill);
        // (rows scrolled part-way out are cut by the container's own rounded shape)
        corners(Theme17.CONTAINER * dp, Theme17.CONTAINER * dp, Theme17.CONTAINER * dp, Theme17.CONTAINER * dp);
        box.reset();
        box.addRoundRect(rect, radii, Path.Direction.CW);
        final float boxCx = (rect.left + rect.right) / 2, boxCy = (rect.top + rect.bottom) / 2;
        final float boxL = rect.left, boxT = rect.top, boxR = rect.right, boxB = rect.bottom;

        // the page leaving (a tab or page change): it fades out (effects fast) and slides away while the new one comes
        if (outAt >= 0) drawLeavingPage(c, k, w, top, bottom, true);

        // the pad's drawing: beside the rows with the focused row's controls lit (a color fade and a small pop), or
        // the page itself with its labels (Help); it comes in with the page
        final float lt = since(litAt, now);
        final float lf = spring(Theme17.EFFECTS_DEFAULT, lt), lpop = spring(Theme17.SPATIAL_FAST, lt);
        if (artMode != ART_NONE && art != null) {
            final float pt = since(rowsAt, now);
            final float pa = out * spring(Theme17.EFFECTS_DEFAULT, pt);
            final float px = rowsDir * (1 - spring(Theme17.STANDARD_SPATIAL_DEFAULT, pt)) * 32 * dp;
            drawArt(c, k, artMode, guide, px, pa, lf, lpop, w, top, bottom);
        }

        final List<Row> rs = cur();
        final int n = rs.size();
        trackX0 = trackLeft(rs, w);

        // the focus highlight: from where it was to the focused item, on spatial fast, always at full opacity (only the
        // text's colors fade); it grows as much on every side (never past the container), its corner morphs 16 -> 28
        final float rest = focusRect();
        final float ft = since(focusAt, now);
        final float fp = hlValid ? spring(Theme17.SPATIAL_FAST, ft) : 1;
        final boolean onRow = sel < n;
        final float morph = onRow ? Theme17.CARD_FOCUSED * dp - rest : 0; // (a pill stays a pill)
        final float cx = (rect.left + rect.right) / 2, cy = (rect.top + rect.bottom) / 2;
        final float grow = (rect.bottom - rect.top) / 2 * (Theme17.FOCUS_SCALE - 1);
        final float hw = (rect.right - rect.left) / 2 + grow, hh = (rect.bottom - rect.top) / 2 + grow;
        final float toRadius = rest + morph + (onRow ? 0 : grow);
        hlTo.set(cx - hw, cy - hh, cx + hw, cy + hh);
        hlToRadius = toRadius;
        if (hlValid && fp != 1) {
            final float dy = hlFromRow ? hlFromScroll - sc : 0; // (from a row: from where that row is drawn now)
            // (with the speed it had when the key came: k is the spring's answer to that speed)
            final float kv = Theme17.SPATIAL_FAST.kick(ft);
            hl.set(lerp(hlFrom.left, hlTo.left, fp) + hlV[0] * kv, lerp(hlFrom.top + dy, hlTo.top, fp) + hlV[1] * kv,
                lerp(hlFrom.right, hlTo.right, fp) + hlV[2] * kv, lerp(hlFrom.bottom + dy, hlTo.bottom, fp) + hlV[3] * kv);
            hlRadius = Math.max(0, lerp(hlFromRadius, toRadius, fp) + hlV[4] * kv);
            hlDy = dy;
        } else {
            hl.set(hlTo.left, hlTo.top, hlTo.right, hlTo.bottom);
            hlRadius = toRadius;
            hlDy = 0;
            for (int i = 0; i < hlV.length; i++) hlV[i] = 0;
            if (!hlValid) { hlFrom.set(hl.left, hl.top, hl.right, hl.bottom); hlFromRadius = hlRadius; } // (placed: no move)
        }
        if (onRow) {
            // (the spring's overshoot, a long move such as round from the last row to the first, or a page change from
            // a row beside the pad's drawing: the outline is held inside the container, never cut by its edge)
            final float ring = (Theme17.FOCUS_GAP + Theme17.FOCUS_OUTLINE) * dp;
            final float l = boxL + ring, t = boxT + ring, r = boxR - ring, b = boxB - ring;
            if (hl.left < l) hl.left = l;
            if (hl.right > r) hl.right = r;
            if (hl.top < t) { hl.bottom = Math.max(hl.bottom, t + 2 * hlRadius); hl.top = t; }
            if (hl.bottom > b) { hl.top = Math.min(hl.top, b - 2 * hlRadius); hl.bottom = b; }
            if (hl.right - hl.left < 2 * hlRadius) hl.right = hl.left + 2 * hlRadius;
            // (nor through a group heading by the row it lands on: the overshoot of a move up onto a heading's first
            // row stops at the row, and so does one down onto the last row before a heading; passing one on the way
            // is fine, the headings are drawn over it)
            if (fp != 1) {
                final float dy = hlFromRow ? hlFromScroll - sc : 0;
                final float up = hlTo.top - 1 * dp, fall = hlTo.bottom + 1 * dp;
                if (hlFrom.top + dy > hlTo.top && !rs.get(sel).section.isEmpty() && hl.top < up) {
                    hl.bottom = Math.max(hl.bottom, up + 2 * hlRadius); hl.top = up;
                }
                if (hlFrom.bottom + dy < hlTo.bottom && sel + 1 < n && !rs.get(sel + 1).section.isEmpty() && hl.bottom > fall) {
                    hl.top = Math.min(hl.top, fall - 2 * hlRadius); hl.bottom = fall;
                }
            }
        } else if (hl.left < hlBarL() || hl.right > hlBarR()) {
            // (a bar button: the spring's overshoot along the bar is held at the end buttons, inside the screen)
            final float l = hlBarL(), r = hlBarR();
            if (hl.left < l) { hl.right = Math.max(hl.right, l + 2 * hlRadius); hl.left = l; }
            if (hl.right > r) { hl.left = Math.min(hl.left, r - 2 * hlRadius); hl.right = r; }
        }
        if (!onRow && hl.bottom > cy + hh) {
            // (a bar button: the spring's overshoot on the way down is held at the button, off the foot's line and the
            // screen's edge)
            hl.top = Math.min(hl.top, cy + hh - 2 * hlRadius);
            hl.bottom = cy + hh;
        }
        hlValid = true;
        hlOnRow = onRow;

        // the rows: cards (and the rows going away), the highlight, then their content and the group headings (over
        // the highlight as it passes); each row on its own entrance (or page) spring, and squeezed while pressed
        final float rowCx = (rowLeft() + rowRight()) / 2;
        c.save();
        c.clipPath(box);
        drawLeavingRows(c, k, top);
        for (int i = 0; i < n; i++) {
            final Row r = rs.get(i);
            final float y = rowTop(rs, i);
            if (i < MAX_ROWS) { drawn[i] = r; r.lastY = y - top - inset + sc; }
            if (y + rowH < top || y > bottom) continue;
            rowMotion(r, i);
            float sq = squeeze(i);
            c.save();
            c.translate(ox, oy);
            c.scale(sq, sq, rowCx, y + rowH / 2);
            rect.set(rowLeft(), y, rowRight(), y + rowH);
            fill.setColor(ink(k[Theme17.SURFACE_CONTAINER_HIGH]));
            c.drawRoundRect(rect, Theme17.CARD_REST * dp, Theme17.CARD_REST * dp, fill);
            c.restore();
        }
        for (int i = n; i < nDrawn; i++) drawn[i] = null;
        nDrawn = Math.min(n, MAX_ROWS);
        drawnTab = tab;
        focusRow = sel < n ? rs.get(sel) : null;
        c.restore();
        if (onRow) {
            rowMotion(rs.get(sel), sel);
            if (rowsDir != 0) { a = out; ox = 0; oy = 0; } // (a page change: the highlight moves on its own spring)
            float sq = squeeze(sel);
            c.save();
            c.translate(ox, oy);
            c.scale(sq, sq, (hl.left + hl.right) / 2, (hl.top + hl.bottom) / 2);
            drawHighlight(c, k);
            c.restore();
        }
        // (the leaving page's words over the highlight, which has already moved onto the new page's first row)
        if (outAt >= 0) drawLeavingPage(c, k, w, top, bottom, false);
        c.save();
        c.clipPath(box);
        final float iconIn = icons != null && iconsTab == tab ? fade(true, iconsAt) : 0;
        for (int i = 0; i < n; i++) {
            final Row r = rs.get(i);
            final float y = rowTop(rs, i);
            if (y + rowH < top || y - secH > bottom) continue;
            rowMotion(r, i);
            // the group this row opens: its heading above it, with the row (not squeezed with it); it shows only with
            // its row (fading as the row goes under the container's edge: no heading alone at the bottom)
            if (!r.section.isEmpty()) {
                final float with = Math.max(0f, Math.min(1f, (bottom - inset - (y + rowH / 3)) / (rowH / 2)));
                value.setColor(ink(k[Theme17.PRIMARY], with));
                c.drawText(r.section, rowLeft() + 16 * dp + ox, y - secH / 2 + value.getTextSize() / 3 + oy, value);
            }
            if (y > bottom) continue;
            float sq = squeeze(i);
            c.save();
            c.translate(ox, oy);
            c.scale(sq, sq, rowCx, y + rowH / 2);
            final Drawable icon = icons != null && iconsTab == tab && i < icons.length ? icons[i] : null;
            drawRow(c, k, r, icon, iconIn, y, focusInk(i), emphasis(i));
            c.restore();
        }
        c.restore();
        lastCount = n;
        // an empty page is one still loading (the switcher's list): the loading indicator in its middle
        if (n == 0 && artMode != ART_FULL) drawLoading(c, boxCx, boxCy, 19 * dp, rowsAt, k[Theme17.PRIMARY], out * waitAlpha(rowsAt, -1));

        drawBar(c, k, n);
        drawFoot(c, k, w, h, rs, n);
        c.restore();
        layoutArt = drawnArt = artMode;
        drawnGuide = guide;
        if (moving) postInvalidateOnAnimation();
    }

    /** the title at y (the menu's game at the right, past the tabs; a page of HypnOS settings' name at the left) */
    private void drawTitle(Canvas c, int[] k, String s, boolean head, float y, int w) {
        if (s.isEmpty()) return;
        titleP.setColor(ink(k[Theme17.ON_SURFACE]));
        if (head) {
            headP.setColor(ink(k[Theme17.ON_SURFACE]));
            c.drawText(s, pad + 8 * dp, y + (headP.getTextSize() - titleP.getTextSize()) / 3, headP);
        } else {
            final float x = Math.max(tabsRight() + pad, w - pad - titleP.measureText(s));
            c.save();
            c.clipRect(tabsRight() + pad, 0, w - pad, headerH);
            c.drawText(s, x, y, titleP);
            c.restore();
        }
    }

    /** the header: the segmented tabs (the selection slides on spatial default, the labels' colors fade), the game,
     *  the statistics chip (its width springs, its text fades; a loading indicator in it while they are on their way) */
    private void drawHeader(Canvas c, int[] k, int w) {
        float dy = enter(openAt + TABS_AT, 12 * dp);
        c.save();
        c.translate(0, dy);
        final float tt = since(tabAt, now);
        final float tp = spring(Theme17.SPATIAL_DEFAULT, tt);
        final float te = spring(Theme17.EFFECTS_DEFAULT, tt);
        final float segX = tabLeft(segFrom + (tab - segFrom) * tp + segV * Theme17.SPATIAL_DEFAULT.kick(tt));
        if (tabs.length > 0) {
            rect.set(segX + 4 * dp, tabTop + 4 * dp, segX + segW - 4 * dp, tabTop + tabH - 4 * dp);
            fill.setColor(ink(k[Theme17.SECONDARY_CONTAINER]));
            c.drawRoundRect(rect, rect.height() / 2, rect.height() / 2, fill);
            rect.set(tabLeft(0), tabTop, tabLeft(tabs.length), tabTop + tabH);
            stroke.setColor(ink(k[Theme17.OUTLINE]));
            stroke.setStrokeWidth(dp);
            c.drawRoundRect(rect, tabH / 2, tabH / 2, stroke);
            for (int i = 0; i < tabs.length; i++) {
                if (i > 0) { stroke.setColor(ink(k[Theme17.OUTLINE_VARIANT])); c.drawLine(tabLeft(i), tabTop + 10 * dp, tabLeft(i), tabTop + tabH - 10 * dp, stroke); }
                float on = i == tab ? te : i == tabFrom ? 1 - te : 0;
                tabP.setColor(ink(Theme17.blend(k[Theme17.ON_SURFACE], k[Theme17.ON_SECONDARY_CONTAINER], on)));
                c.drawText(tabs[i], tabLeft(i) + (segW - tabP.measureText(tabs[i])) / 2, tabTop + tabH / 2 + tabP.getTextSize() / 3, tabP);
            }
            // the shoulder buttons that change the tab, beside the tabs (as on the launcher's bottom screen)
            badge(c, "L1", pad + keyW / 2, tabTop + tabH / 2, ink(k[Theme17.SURFACE_CONTAINER_HIGH]), ink(k[Theme17.ON_SURFACE_VARIANT]));
            badge(c, "R1", tabLeft(tabs.length) + keyGap + keyW / 2, tabTop + tabH / 2, ink(k[Theme17.SURFACE_CONTAINER_HIGH]), ink(k[Theme17.ON_SURFACE_VARIANT]));
        }
        c.restore();

        dy = enter(openAt + HEADER_AT, 12 * dp);
        final float ha = a;
        // (a new title fades through: the old one goes on effects fast, then the new one fades and rises in)
        final float nt = since(titleAt, now);
        final float baseY = tabTop + tabH / 2 + titleP.getTextSize() / 3 + dy;
        if (!titleOld.isEmpty()) {
            if (Theme17.EFFECTS_FAST.settled(nt)) titleOld = "";
            else {
                a = ha * (1 - spring(Theme17.EFFECTS_FAST, nt));
                drawTitle(c, k, titleOld, titleOldHead, baseY, w);
            }
        }
        final float it = since(titleInAt, now);
        a = ha * spring(Theme17.EFFECTS_DEFAULT, it);
        drawTitle(c, k, title, tabs.length == 0, baseY + (1 - spring(Theme17.STANDARD_SPATIAL_DEFAULT, it)) * 8 * dp, w);
        c.save();
        c.translate(0, dy);
        // the chip: a pill as wide as its text; while the statistics are awaited, a round one with the indicator in it
        final float wait = waitAlpha(statsWaitAt, stats.isEmpty() ? -1 : statsAt);
        final float ct = since(chipAt, now);
        // (a new line fades through: the old one goes on effects fast, the new one comes a little after)
        final float here = stats.isEmpty() ? 0 : spring(Theme17.EFFECTS_DEFAULT, since(statsAt, now));
        final float textIn = here * (statsOld.isEmpty() ? 1 : spring(Theme17.EFFECTS_DEFAULT, ct - WORDS_THROUGH_MS));
        final float oldOut = statsOld.isEmpty() ? 0
            : (1 - spring(Theme17.EFFECTS_FAST, ct)) * (1 - spring(Theme17.EFFECTS_DEFAULT, ct - WORDS_THROUGH_MS));
        if (oldOut <= 0 && !statsOld.isEmpty() && Theme17.EFFECTS_DEFAULT.settled(ct - WORDS_THROUGH_MS)) statsOld = "";
        final float target = stats.isEmpty() ? chipH : Math.min(w - 2 * pad, value.measureText(stats) + 24 * dp);
        chipW = chipAt < 0 ? target : lerp(chipFrom, target, spring(Theme17.STANDARD_SPATIAL_DEFAULT, ct));
        final float pill = Math.max(Math.max(here, oldOut), wait);
        if (pill > 0.004f) {
            a = ha * pill;
            rect.set(pad, chipTop, pad + chipW, chipTop + chipH);
            fill.setColor(ink(k[Theme17.SURFACE_CONTAINER_HIGH]));
            c.drawRoundRect(rect, chipH / 2, chipH / 2, fill);
            c.save();
            c.clipRect(rect.left, rect.top, Math.max(rect.left, rect.right - 12 * dp), rect.bottom);
            value.setColor(k[Theme17.ON_SURFACE_VARIANT]);
            if (oldOut > 0) {
                a = ha * oldOut;
                value.setColor(ink(k[Theme17.ON_SURFACE_VARIANT]));
                c.drawText(statsOld, pad + 12 * dp, chipTop + chipH / 2 + value.getTextSize() / 3, value);
            }
            if (textIn > 0) {
                // (the new text comes in once the old one has mostly gone, and past the indicator going)
                a = ha * textIn * (1 - wait);
                value.setColor(ink(k[Theme17.ON_SURFACE_VARIANT]));
                c.drawText(stats, pad + 12 * dp, chipTop + chipH / 2 + value.getTextSize() / 3, value);
            }
            c.restore();
        }
        drawLoading(c, pad + chipH / 2, chipTop + chipH / 2, 9 * dp, statsWaitAt, k[Theme17.PRIMARY], ha * wait);
        c.restore();
    }

    /** the pad's drawing in the container: mode ART_SIDE beside the rows, ART_FULL the page (with its labels) */
    private void drawArt(Canvas c, int[] k, int mode, Guide.Label[] labels, float px, float alpha, float lf, float lpop, int w,
            float top, float bottom) {
        c.save();
        c.clipPath(box);
        c.translate(px, 0);
        if (mode == ART_SIDE) art.draw(c, k, pad + inset, top + inset, pad + inset + paneW() - 2 * gap, bottom - inset, lit, litFrom, lf, lpop, alpha, null);
        else art.draw(c, k, pad + inset, top + inset, w - pad - inset, bottom - inset, lit, litFrom, lf, lpop, alpha, labels);
        c.restore();
    }

    /** the page that was shown before a tab or page change: fading out and sliding the other way, under the new one;
     *  cards: its drawing and its rows' cards, else its rows' words */
    private void drawLeavingPage(Canvas c, int[] k, int w, float top, float bottom, boolean cards) {
        final float t = since(outAt, now);
        if (!cards && Theme17.EFFECTS_DEFAULT.settled(t)) {
            outAt = -1;
            for (int i = 0; i < nOut; i++) { outRows[i] = null; outIcons[i] = null; }
            nOut = 0;
            return;
        }
        // (the words and the drawing go fast, before the new page's come: no words over words; the cards, shapes
        // under the new page's own, linger on effects default: the panel doesn't flash empty between the two pages)
        if (!cards && Theme17.EFFECTS_FAST.settled(t)) { spring(Theme17.EFFECTS_DEFAULT, t); return; }
        final float oa = out * (1 - spring(cards ? Theme17.EFFECTS_DEFAULT : Theme17.EFFECTS_FAST, t));
        final float dx = -outDir * spring(Theme17.STANDARD_SPATIAL_FAST, t) * 24 * dp;
        layoutArt = outArt;
        if (cards && outArt != ART_NONE && art != null && !Theme17.EFFECTS_FAST.settled(t))
            drawArt(c, k, outArt, outGuide, dx, out * (1 - spring(Theme17.EFFECTS_FAST, t)), 1, 1, w, top, bottom);
        final float keep = trackX0;
        trackX0 = outTrackX0;
        c.save();
        c.clipPath(box);
        c.translate(dx, 0);
        for (int i = 0; i < nOut; i++) {
            final Row r = outRows[i];
            final float y = outY[i] + top + inset;
            if (y + rowH < top || y - secH > bottom) continue;
            a = oa;
            if (cards) {
                rect.set(rowLeft(), y, rowRight(), y + rowH);
                fill.setColor(ink(k[Theme17.SURFACE_CONTAINER_HIGH]));
                c.drawRoundRect(rect, Theme17.CARD_REST * dp, Theme17.CARD_REST * dp, fill);
                continue;
            }
            if (!r.section.isEmpty()) {
                value.setColor(ink(k[Theme17.PRIMARY]));
                c.drawText(r.section, rowLeft() + 16 * dp, y - secH / 2 + value.getTextSize() / 3, value);
            }
            drawRow(c, k, r, outIcons[i], outIcons[i] != null ? 1 : 0, y, 0, 0);
        }
        c.restore();
        trackX0 = keep;
        layoutArt = artMode;
    }

    /** rows taken out of the list (an app closed): where they were, fading out (effects fast) and shrinking a little */
    private void drawLeavingRows(Canvas c, int[] k, float top) {
        for (int i = 0; i < nLeaving; i++) {
            final float t = since(leavingAt[i], now);
            if (Theme17.EFFECTS_FAST.settled(t)) {
                nLeaving--;
                leaving[i] = leaving[nLeaving]; leavingY[i] = leavingY[nLeaving]; leavingAt[i] = leavingAt[nLeaving];
                leavingIcon[i] = leavingIcon[nLeaving];
                leaving[nLeaving] = null; leavingIcon[nLeaving] = null;
                i--;
                continue;
            }
            a = out * (1 - spring(Theme17.EFFECTS_FAST, t));
            final float s = 1 - 0.06f * spring(Theme17.STANDARD_SPATIAL_FAST, t);
            final float y = leavingY[i] + top + inset - sc;
            c.save();
            c.scale(s, s, (rowLeft() + rowRight()) / 2, y + rowH / 2);
            rect.set(rowLeft(), y, rowRight(), y + rowH);
            fill.setColor(ink(k[Theme17.SURFACE_CONTAINER_HIGH]));
            c.drawRoundRect(rect, Theme17.CARD_REST * dp, Theme17.CARD_REST * dp, fill);
            drawRow(c, k, leaving[i], leavingIcon[i], leavingIcon[i] != null ? 1 : 0, y, 0, 0);
            c.restore();
        }
    }

    /** the bar: full pills; the way back filled (primary), the rest tonal; each in on its own spring. Each shows the
     *  button that does the same from anywhere in the menu (B, Y, X). Close game asking fades to the error color. */
    private void drawBar(Canvas c, int[] k, int n) {
        for (int i = 0; i < footer.length; i++) {
            final int item = n + i;
            final float by = enter(openAt + FOOTER_AT + i * Theme17.STAGGER_MS, 16 * dp);
            final float sq = squeeze(item);
            final boolean closeBtn = !hub && i == CLOSE_GAME, off = closeBtn && !hasGame;
            final float ask = closeBtn ? fade(confirm, confirmAt) : 0;
            if (off) a *= 0.38f;
            final float base = a;
            c.save();
            c.translate(0, by);
            c.scale(sq, sq, btnLeft(i) + btnW() / 2, btnTop() + btnH / 2);
            rect.set(btnLeft(i), btnTop(), btnLeft(i) + btnW(), btnTop() + btnH);
            final int rest = k[i == RESUME ? Theme17.PRIMARY : Theme17.SURFACE_CONTAINER_HIGH];
            fill.setColor(ink(Theme17.blend(rest, k[Theme17.ERROR], ask)));
            c.drawRoundRect(rect, btnH / 2, btnH / 2, fill);
            final float f = focusInk(item);
            if (sel == item) {
                drawHighlight(c, k);
                // (asking, the focused button's fill is the error color too, the outline stays the focus's)
                if (ask > 0) { fill.setColor(ink(k[Theme17.ERROR], ask)); c.drawRoundRect(hl, hlRadius, hlRadius, fill); }
            }
            final int on = Theme17.blend(Theme17.blend(k[i == RESUME ? Theme17.ON_PRIMARY : Theme17.ON_SURFACE], k[Theme17.ON_SECONDARY_CONTAINER], f),
                k[Theme17.SURFACE_DIM], ask);
            final int under = Theme17.blend(Theme17.blend(rest, k[Theme17.SECONDARY_CONTAINER], f), k[Theme17.ERROR], ask);
            // the label: Close game and its question fade through (the old one goes quickly, the new one comes after)
            float asking = confirm ? 1 : 0, plain = 1 - asking;
            if (closeBtn && confirmAt >= 0) {
                final float t = since(confirmAt, now);
                final float coming = spring(Theme17.EFFECTS_DEFAULT, t - WORDS_THROUGH_MS);
                final float going = (1 - spring(Theme17.EFFECTS_FAST, t)) * (1 - coming);
                asking = confirm ? coming : going;
                plain = confirm ? going : coming;
            }
            if (plain > 0) { a = base * plain; barLabel(c, i, footerLabel(i, false), on, under); }
            if (asking > 0) { a = base * asking; barLabel(c, i, footerLabel(i, true), on, under); }
            c.restore();
        }
    }

    private void barLabel(Canvas c, int i, String text, int on, int under) {
        final String key = footerKey[i];
        final float tw = tabP.measureText(text), kw = key.isEmpty() ? 0 : 20 * dp + 6 * dp;
        final float tx = btnLeft(i) + (btnW() - tw - kw) / 2, bcy = btnTop() + btnH / 2;
        if (kw > 0) badge(c, key, tx + 10 * dp, bcy, ink(on), ink(under));
        tabP.setColor(ink(on));
        c.drawText(text, tx + kw, bcy + tabP.getTextSize() / 3, tabP);
    }

    private String footerLabel(int i, boolean asking) {
        return hub ? footer[i] : i == RESUME && !hasGame ? NO_GAME : i == CLOSE_GAME && asking ? CONFIRM : FOOTER[i];
    }

    // the foot line's hints, as bits: what the pad offers on the focused item
    private static final int H_USABLE = 1, H_ARROWS = 2, H_BAR = 4, H_CLOSE = 8, H_ASKS = 16,
        H_SLIDER = 32, H_CHOICE = 64, H_TOGGLE = 128;

    /** the line at the foot: what the focused item is (its help) and what the pad does to it; a change crossfades */
    private void drawFoot(Canvas c, int[] k, int w, int h, List<Row> rs, int n) {
        final float ly = h - hintH / 2 - 6 * dp + enter(openAt + FOOTER_AT + footer.length * Theme17.STAGGER_MS, 8 * dp);
        final float base = a;
        final Row fr = sel < n ? rs.get(sel) : null;
        final String line = fr != null ? fr.footLine() : hub ? footerHelp[sel - n] : sel - n == CLOSE_GAME && confirm ? CONFIRM_HELP
            : sel - n == CLOSE_GAME && !hasGame ? Options.OFF_NO_GAME
            : sel - n == RESUME && !hasGame ? NO_GAME_HELP : FOOTER_HELP[sel - n];
        // (a row that only shows a fact, and one waiting for a button of the pad, offer nothing)
        final boolean usable = fr == null ? hub || sel - n != CLOSE_GAME || hasGame
            : fr.enabled && !fr.info && !(fr.prompt && !fr.asking.isEmpty());
        int bits = (usable ? H_USABLE : 0) | (fr == null ? H_BAR : 0);
        if (fr != null) {
            if (fr.kind == Row.SLIDER) bits |= H_SLIDER | H_ARROWS;
            else if (fr.kind == Row.CHOICE) bits |= H_CHOICE | H_ARROWS;
            else if (fr.kind == Row.TOGGLE) bits |= H_TOGGLE;
            if (fr.closable) bits |= H_CLOSE | (fr.asking.isEmpty() ? 0 : H_ASKS);
        }
        if (!line.equals(help) || bits != hints) {
            if (hints >= 0 && hlValid) { helpOld = help; hintsOld = hints; helpAt = now; }
            help = line; hints = bits;
        }
        // (fade through: the old line goes on effects fast, the new one comes on effects default a little after)
        final float ht = since(helpAt, now);
        final float gone = helpAt < 0 ? 1 : spring(Theme17.EFFECTS_FAST, ht);
        final float e = helpAt < 0 ? 1 : spring(Theme17.EFFECTS_DEFAULT, ht - WORDS_THROUGH_MS);
        if (e >= 1) { helpOld = ""; hintsOld = -1; }
        // (only what changed fades: the same buttons' hints under a new sentence, or the same sentence with new hints,
        // stay as they are)
        final boolean sameText = help.equals(helpOld), sameHints = hints == hintsOld;
        final float old = base * (1 - gone) * (1 - e);
        if (hintsOld >= 0 && gone < 1) footLine(c, k, w, ly, helpOld, hintsOld, sameText ? 0 : old, sameHints ? 0 : old);
        footLine(c, k, w, ly, help, hints, sameText ? base : base * e, sameHints ? base : base * e);
        a = base;
    }

    /** the foot's line: the sentence at opacity words, the buttons' hints at the right at opacity keys */
    private void footLine(Canvas c, int[] k, int w, float ly, String text, int bits, float words, float keys) {
        float hx = w - pad - 8 * dp;
        a = keys;
        helpP.setColor(ink(k[Theme17.ON_SURFACE_VARIANT]));
        if ((bits & H_CLOSE) != 0) {
            // a row X closes (an app on the Apps tab): X and its word first, at the right end, then A's
            hx -= helpP.measureText(HINT_CLOSE);
            c.drawText(HINT_CLOSE, hx, ly + helpP.getTextSize() / 3, helpP);
            hx -= 6 * dp + 10 * dp;
            final boolean asks = (bits & H_ASKS) != 0;
            badge(c, "X", hx, ly, ink(k[asks ? Theme17.ERROR : Theme17.SURFACE_CONTAINER_HIGHEST]), ink(k[asks ? Theme17.SURFACE_DIM : Theme17.ON_SURFACE]));
            hx -= 10 * dp + 16 * dp;
        }
        if ((bits & H_USABLE) != 0) {
            // right to left: the word, then the button (A for a row that A acts on; the d-pad's sides for the others)
            helpP.setColor(ink(k[Theme17.ON_SURFACE_VARIANT]));
            final boolean bar = (bits & H_BAR) != 0; // (the bar: the sides move along it, A presses)
            final String word = bar ? HINT_SELECT : (bits & H_SLIDER) != 0 ? HINT_ADJUST : (bits & H_CHOICE) != 0 ? HINT_CHANGE
                : (bits & H_TOGGLE) != 0 ? HINT_SWITCH : HINT_SELECT;
            hx -= helpP.measureText(word);
            c.drawText(word, hx, ly + helpP.getTextSize() / 3, helpP);
            hx -= 6 * dp + 10 * dp;
            if ((bits & H_ARROWS) != 0 && !bar) sides(c, hx, ly, ink(k[Theme17.ON_SURFACE]));
            else badge(c, "A", hx, ly, ink(k[Theme17.SURFACE_CONTAINER_HIGHEST]), ink(k[Theme17.ON_SURFACE]));
            hx -= 10 * dp + 12 * dp;
        }
        if (words <= 0) return;
        a = words;
        helpP.setColor(ink(k[Theme17.ON_SURFACE_VARIANT]));
        // a sentence longer than its room: a size a little smaller, and if that is not enough, cut at a word with "..."
        // (never cut mid-word under the buttons' words)
        final float x0 = pad + 8 * dp, room = hx - x0, size = helpP.getTextSize();
        float tw = helpP.measureText(text);
        if (tw > room) {
            helpP.setTextSize(size * Math.max(MIN_HELP_SIZE, room / tw));
            tw = helpP.measureText(text);
        }
        if (tw <= room) c.drawText(text, x0, ly + size / 3, helpP);
        else {
            final float dots = helpP.measureText(ELLIPSIS);
            int end = text.length() - 1;
            while (end > 0 && (text.charAt(end) != ' ' || helpP.measureText(text, 0, end) + dots > room)) end--;
            if (end <= 0) end = text.length();
            c.drawText(text, 0, end, x0, ly + size / 3, helpP);
            c.drawText(ELLIPSIS, x0 + helpP.measureText(text, 0, end), ly + size / 3, helpP);
        }
        helpP.setTextSize(size);
    }

    /** the foot's sentence shrinks to this much of its size before it is cut */
    private static final float MIN_HELP_SIZE = 0.85f;
    private static final String ELLIPSIS = "\u2026";

    /** a pad button's badge centred on (cx, cy): its name on a disc (A, B, X, Y) or a short pill (L1, R1) */
    private void badge(Canvas c, String name, float cx, float cy, int bg, int fg) {
        final float hh = 10 * dp, hw = name.length() > 1 ? keyW / 2 : hh;
        rect.set(cx - hw, cy - hh, cx + hw, cy + hh);
        fill.setColor(bg);
        c.drawRoundRect(rect, hh, hh, fill);
        hintP.setColor(fg);
        c.drawText(name, cx - hintP.measureText(name) / 2, cy + hintP.getTextSize() * 0.36f, hintP);
    }

    /** the d-pad's left and right, as two small triangles centred on (cx, cy) */
    private void sides(Canvas c, float cx, float cy, int color) {
        final float r = 5 * dp, g = 2 * dp;
        fill.setColor(color);
        path.rewind();
        path.moveTo(cx - g - 1.6f * r, cy); path.lineTo(cx - g, cy - r); path.lineTo(cx - g, cy + r); path.close();
        path.moveTo(cx + g + 1.6f * r, cy); path.lineTo(cx + g, cy - r); path.lineTo(cx + g, cy + r); path.close();
        c.drawPath(path, fill);
    }

    /** the focus: secondaryContainer and a primary outline FOCUS_GAP outside it, at the item's opacity (never faded) */
    private void drawHighlight(Canvas c, int[] k) {
        fill.setColor(ink(k[Theme17.SECONDARY_CONTAINER]));
        c.drawRoundRect(hl, hlRadius, hlRadius, fill);
        final float off = (Theme17.FOCUS_GAP + Theme17.FOCUS_OUTLINE / 2) * dp;
        rect.set(hl.left - off, hl.top - off, hl.right + off, hl.bottom + off);
        stroke.setColor(ink(k[Theme17.PRIMARY]));
        stroke.setStrokeWidth(Theme17.FOCUS_OUTLINE * dp);
        c.drawRoundRect(rect, hlRadius + off, hlRadius + off, stroke);
    }

    /**
     * Material 3's loading indicator (Shapes.loading) centred on (x, y), radius px, running since start; alpha 0:
     * nothing. With animations off it is the HypnOS cookie, still.
     */
    private void drawLoading(Canvas c, float x, float y, float radius, long start, int color, float alpha) {
        if (alpha <= 0.004f) return;
        final float s = ValueAnimator.getDurationScale();
        if (s <= 0) Shapes.outline(shape, Shapes.COOKIE9, Shapes.COOKIE9, 1, x, y, radius, 0);
        else {
            Shapes.loading(shape, Math.max(0, now - start) / s, x, y, radius);
            moving = true;
        }
        fill.setColor(Theme17.alpha(color, alpha));
        c.drawPath(shape, fill);
    }

    /**
     * A row's content (its card is drawn already): its icon (an app's: a placeholder disc until it comes; iconIn its
     * fade), label, the reason it is dimmed, its value or control. f: how focused (the text's color fade); em: the
     * focus's spatial emphasis (a switch's thumb).
     */
    private void drawRow(Canvas c, int[] k, Row r, Drawable icon, float iconIn, float y, float f, float em) {
        final float cy = y + rowH / 2;
        final float alpha = r.enabled ? 1f : 0.38f;
        final int on = Theme17.blend(k[Theme17.ON_SURFACE], k[Theme17.ON_SECONDARY_CONTAINER], f);
        final int onVar = Theme17.blend(k[Theme17.ON_SURFACE_VARIANT], k[Theme17.ON_SECONDARY_CONTAINER], f);
        float lx = rowLeft() + 16 * dp;
        if (r.app || icon != null) {
            // (the slot is kept whether the icon is here yet or not: the label never jumps)
            final float s = 36 * dp;
            final float in = icon == null ? 0 : iconIn;
            if (in < 1) {
                fill.setColor(ink(k[Theme17.SURFACE_CONTAINER_HIGHEST], 1 - in));
                c.drawCircle(lx + s / 2, cy, s / 2 - 2 * dp, fill);
            }
            if (icon != null && in > 0) {
                icon.setBounds((int) lx, (int) (cy - s / 2f), (int) lx + (int) s, (int) (cy - s / 2f) + (int) s);
                icon.setAlpha(Math.round(255 * Math.max(0f, Math.min(1f, a * in))));
                icon.draw(c);
            }
            lx += s + 16 * dp;
        }
        // a dimmed row says why on a second line under its label (short; the whole sentence is at the foot)
        final String sub = r.subLine();
        final float by = sub.isEmpty() ? cy + label.getTextSize() / 3 : cy - 2 * dp;
        label.setColor(ink(on, alpha));
        c.drawText(r.label, lx, by, label);
        if (!sub.isEmpty()) {
            subP.setColor(ink(onVar, 0.8f));
            c.drawText(sub, lx, cy + 16 * dp, subP);
        }
        if (!r.hint.isEmpty()) { // (the profiled game)
            value.setColor(ink(onVar, alpha));
            c.drawText(r.hint, lx + label.measureText(r.label) + 12 * dp, by, value);
        }
        final float right = rowRight() - 16 * dp;
        // waiting on the backend (applying, cleaning): the loading indicator left of the value, once it lasts
        final float wait = a * waitAlpha(r.busyAt, r.idleAt);
        if (r.kind == Row.TOGGLE && r.enabled) {
            drawSwitch(c, k, r, right, cy, em);
            drawLoading(c, right - 52 * dp - 20 * dp, cy, 10 * dp, r.busyAt, k[Theme17.PRIMARY], wait);
            return;
        }
        // X asking on this row (an app to close): the question on a pill in the error color, faded in over the value
        final boolean asks = !r.asking.isEmpty();
        if (asks != r.askWas) { r.askAt = hlValid ? now : -1; r.askWas = asks; }
        if (asks) r.askShown = r.asking;
        final float ask = fade(asks, r.askAt);
        // a dimmed row whose reason is under its label shows no value (it has none to give); a slider keeps its track
        final boolean quiet = !r.enabled && !sub.isEmpty();
        final String shown = r.valueText;
        final float vw = value.measureText(shown);
        // a choice stepped: its new value fades in and slides in from the side it came from
        float va = 1, vx = 0;
        if (r.kind == Row.CHOICE && r.movedAt >= 0) {
            float t = since(r.movedAt, now);
            va = spring(Theme17.EFFECTS_FAST, t);
            vx = r.dir * (1 - spring(Theme17.STANDARD_SPATIAL_FAST, t)) * 12 * dp;
        }
        final float row = a;
        if (ask > 0 && !r.askShown.isEmpty()) {
            a = row * ask;
            final float aw = value.measureText(r.askShown);
            rect.set(right - aw - 12 * dp, cy - 14 * dp, right + 4 * dp, cy + 14 * dp);
            fill.setColor(ink(k[r.prompt ? Theme17.PRIMARY : Theme17.ERROR]));
            c.drawRoundRect(rect, 14 * dp, 14 * dp, fill);
            value.setColor(ink(k[r.prompt ? Theme17.ON_PRIMARY : Theme17.SURFACE_DIM]));
            c.drawText(r.askShown, right - aw - 4 * dp, cy + value.getTextSize() / 3, value);
            a = row;
            if (ask >= 1) return;
        }
        a = row * (1 - ask);
        if (!quiet) {
            value.setColor(ink(onVar, alpha * va));
            c.drawText(shown, right - vw + vx, cy + value.getTextSize() / 3, value);
        }
        drawLoading(c, right - vw - 20 * dp, cy, 10 * dp, r.busyAt, k[Theme17.PRIMARY], wait * (1 - ask));
        if (r.kind == Row.SLIDER) drawSlider(c, k, shownValue(r, now), trackX0, trackRight(r), cy, alpha, f);
        a = row;
    }

    /** a switch as drawn at t (into swQ, swX, swE, swT, swM): from where its last flip started to its state now */
    private void switchState(Row r, long t, boolean frame) {
        final float to = r.on ? 1 : 0;
        if (r.flipAt < 0) { swQ = swX = swE = swT = swM = to; return; }
        final float ft = since(r.flipAt, t);
        swQ = r.flipQ + (to - r.flipQ) * value(Theme17.SPATIAL_FAST, ft, frame);
        swX = r.flipQ + (to - r.flipQ) * value(Theme17.STANDARD_SPATIAL_FAST, ft, frame);
        swE = r.flipE + (to - r.flipE) * value(Theme17.EFFECTS_DEFAULT, ft, frame);
        swT = r.flipE + (to - r.flipE) * value(Theme17.EFFECTS_FAST, ft, frame);
        swM = r.flipM + (to - r.flipM) * value(Theme17.MORPH, ft, frame);
    }

    private float value(Theme17.Spring s, float t, boolean frame) { return frame ? spring(s, t) : s.value(t); }

    /**
     * The Material 3 switch, 52x32: on, a primary track and an onPrimary thumb of 24 dp; off, an outlined
     * surfaceContainerHighest track and an outline thumb of 16 dp. Flipped, the thumb moves (standard spatial: it stays
     * in its track) and grows (spatial fast); the track's color fades on effects default and the thumb's on effects
     * fast, kept apart from the track's (it never melts into it); the thumb's shape morphs from a circle to the HypnOS
     * cookie (on) or back (off) on the morph spring, turning a quarter turn as it does. Flipped again mid-motion,
     * every part turns round where it is. Focused (emphasis), the thumb grows 2 dp.
     */
    private void drawSwitch(Canvas c, int[] k, Row r, float right, float cy, float emphasis) {
        switchState(r, now, true);
        final float e = Math.max(0f, Math.min(1f, swE)), te = Math.max(0f, Math.min(1f, swT));
        rect.set(right - 52 * dp, cy - 16 * dp, right, cy + 16 * dp);
        final int track = Theme17.blend(k[Theme17.SURFACE_CONTAINER_HIGHEST], k[Theme17.PRIMARY], e);
        fill.setColor(ink(track));
        c.drawRoundRect(rect, 16 * dp, 16 * dp, fill);
        if (e < 1) {
            stroke.setColor(ink(k[Theme17.OUTLINE], 1 - e));
            stroke.setStrokeWidth(2 * dp);
            rect.set(rect.left + dp, rect.top + dp, rect.right - dp, rect.bottom - dp);
            c.drawRoundRect(rect, 15 * dp, 15 * dp, stroke);
        }
        final float x = lerp(right - 36 * dp, right - 16 * dp, Math.max(0f, Math.min(1f, swX)));
        final float radius = (lerp(8, 12, Math.max(0f, Math.min(1.05f, swQ))) + 2 * emphasis) * dp;
        final float m = Math.max(0f, swM);
        Shapes.outline(shape, Shapes.CIRCLE, Shapes.COOKIE9, m, x, cy, radius, 90 * m);
        int thumb = Theme17.blend(k[Theme17.OUTLINE], k[Theme17.ON_PRIMARY], te);
        // (mid-flip the thumb's color and the track's would cross: the thumb is pushed the way it is going until the
        // two stand apart)
        final float apart = Math.abs(luma(thumb) - luma(track)), need = 64;
        if (apart < need) thumb = Theme17.blend(thumb, r.on ? k[Theme17.ON_PRIMARY] : k[Theme17.ON_SURFACE], (need - apart) / need);
        fill.setColor(ink(thumb));
        c.drawPath(shape, fill);
    }

    private static float luma(int c) {
        return 0.2126f * ((c >> 16) & 0xFF) + 0.7152f * ((c >> 8) & 0xFF) + 0.0722f * (c & 0xFF);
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
            fill.setColor(ink(k[Theme17.PRIMARY], alpha));
            drawCorners(c);
        }
        float ix0 = v < 0 ? x0 : hx + g;
        if (ix0 < x1) {
            rect.set(ix0, cy - half, x1, cy + half);
            corners(v < 0 ? half : 2 * dp, half, half, v < 0 ? half : 2 * dp);
            // (on a focused row, itself secondaryContainer, the inactive part darkens to stay visible)
            fill.setColor(ink(Theme17.blend(k[Theme17.SECONDARY_CONTAINER], k[Theme17.SURFACE_CONTAINER_HIGHEST], f), alpha));
            drawCorners(c);
            fill.setColor(ink(k[Theme17.PRIMARY], alpha));
            c.drawCircle(x1 - half, cy, 2 * dp, fill);
        }
        if (v >= 0) {
            rect.set(hx - hw, cy - 18 * dp, hx + hw, cy + 18 * dp);
            fill.setColor(ink(k[Theme17.PRIMARY], alpha));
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

    /**
     * The list scrolls (on a spring) so the focused row, with its group's heading, is in view. Scrolled down, it rests
     * on a row's edge (or its heading's) at the top: the first row in view is a whole one, never cut through its text.
     */
    private void keepVisible() {
        if (sel >= nRows()) return;
        final List<Row> rs = cur();
        final float area = boxBottom() - boxTop() - 2 * inset;
        // (a group's first row brings its heading into view with it)
        final float y = rowY(rs, sel), head = rs.get(sel).section.isEmpty() ? 0 : secH;
        float to = scroll;
        if (y - head < scroll) to = y - head;
        else if (y + rowH > scroll + area) {
            final float need = y + rowH - area;
            to = y - head;
            for (int i = 0; i <= sel; i++) {
                final float top = rowY(rs, i) - (rs.get(i).section.isEmpty() ? 0 : secH);
                if (top >= need) { to = top; break; }
            }
        }
        scrollTo(Math.max(0, to), true);
    }

    // ---- presses and steps: what the springs start from ------------------------------------------------------------
    private void press(int item) {
        pressed = item;
        pressAt = SystemClock.uptimeMillis();
        releaseAt = -1;
    }

    private void release() {
        if (pressed >= 0 && releaseAt < 0) { releaseAt = SystemClock.uptimeMillis(); invalidate(); }
    }

    /** r is about to be stepped: note where its motion starts (a slider's handle, a switch's thumb as drawn) */
    private void stepping(Row r) {
        long t = SystemClock.uptimeMillis();
        if (r.kind == Row.SLIDER) {
            // (a step mid-spring, as a held button's repeats: on from where the handle is, at its speed, no pause)
            final float shown = r.value < 0 ? 0.5f : shownValue(r, t);
            r.fromV = r.value < 0 || r.movedAt < 0 ? 0 : Theme17.STANDARD_SPATIAL_FAST.speed(since(r.movedAt, t), r.from, r.value, r.fromV);
            r.from = shown;
        }
        if (r.kind == Row.TOGGLE) {
            switchState(r, t, false);
            r.flipQ = Math.max(0f, Math.min(1f, swX));
            r.flipE = Math.max(0f, Math.min(1f, swE));
            r.flipM = Math.max(0f, Math.min(1f, swM));
        }
    }

    /** r was stepped (by the pad or a tap): its motion starts now */
    private static void stepped(Row r, int dir) {
        long t = SystemClock.uptimeMillis();
        if (r.kind == Row.TOGGLE) r.flipAt = t;
        else { r.movedAt = t; r.dir = dir; }
    }

    // ---- the pad ----------------------------------------------------------------------------------------------------
    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (rows == null || closing()) return super.dispatchKeyEvent(e);
        final int code = e.getKeyCode();
        if (e.getAction() == KeyEvent.ACTION_UP) {
            if (isPress(code)) release();
            return isOurs(code) || super.dispatchKeyEvent(e);
        }
        // a held button repeats: only the d-pad's repeats move (rows, a slider); A, B, X, Y, L1 and R1 act once per
        // press, or a held X would answer Close game's question itself, a held A flip a switch back and forth
        if (e.getRepeatCount() > 0 && !isDirection(code)) return isOurs(code) || super.dispatchKeyEvent(e);
        final int n = nRows();
        final int was = sel, tabWas = tab;
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_UP:
                // (up from the first row is the bar: one press from where the menu opens)
                if (sel >= n) sel = Math.max(0, n - 1); else if (sel > 0) sel--; else sel = n;
                break;
            case KeyEvent.KEYCODE_DPAD_DOWN:
                if (sel < n - 1) sel++; else if (sel < n) sel = n; else sel = 0;
                break;
            case KeyEvent.KEYCODE_DPAD_LEFT:
            case KeyEvent.KEYCODE_DPAD_RIGHT: {
                int dir = code == KeyEvent.KEYCODE_DPAD_LEFT ? -1 : 1;
                if (sel >= n) { sel = n + Math.max(0, Math.min(footer.length - 1, sel - n + dir)); break; }
                Row r = cur().get(sel);
                if (r.kind == Row.ACTION) break;
                stepping(r);
                if (r.nudge(dir)) { stepped(r, dir); cb.changed(r); }
                break;
            }
            case KeyEvent.KEYCODE_BUTTON_A:
            case KeyEvent.KEYCODE_DPAD_CENTER:
            case KeyEvent.KEYCODE_ENTER:
                press(sel);
                activate();
                break;
            case KeyEvent.KEYCODE_BUTTON_B:
            case KeyEvent.KEYCODE_BACK:
            case KeyEvent.KEYCODE_ESCAPE:
                cb.close();
                return true;
            case KeyEvent.KEYCODE_BUTTON_X: // Close game, from anywhere (it asks once: the button says so)
                // (on an app's row of the Apps tab, X closes that app: the focused thing's second action)
                if (hub) break;
                if (sel < n && cb.closeRow(cur().get(sel))) { press(sel); break; }
                if (hasGame) { press(n + CLOSE_GAME); cb.footer(CLOSE_GAME); }
                break;
            case KeyEvent.KEYCODE_BUTTON_Y: // Screenshot, from anywhere
                if (hub) break;
                press(n + SCREENSHOT);
                cb.footer(SCREENSHOT);
                break;
            case KeyEvent.KEYCODE_BUTTON_L1:
                switchTab(-1);
                break;
            case KeyEvent.KEYCODE_BUTTON_R1:
                switchTab(1);
                break;
            default:
                return super.dispatchKeyEvent(e);
        }
        if (sel != was && tab == tabWas && n == nRows()) { selFrom = was; focusMoved(true); }
        selN = nRows();
        keepVisible();
        relight();
        invalidate();
        return true;
    }

    private static boolean isPress(int code) {
        return code == KeyEvent.KEYCODE_BUTTON_A || code == KeyEvent.KEYCODE_DPAD_CENTER || code == KeyEvent.KEYCODE_ENTER
            || code == KeyEvent.KEYCODE_BUTTON_X || code == KeyEvent.KEYCODE_BUTTON_Y;
    }

    private static boolean isDirection(int code) {
        return code == KeyEvent.KEYCODE_DPAD_UP || code == KeyEvent.KEYCODE_DPAD_DOWN || code == KeyEvent.KEYCODE_DPAD_LEFT
            || code == KeyEvent.KEYCODE_DPAD_RIGHT;
    }

    private static boolean isOurs(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_UP: case KeyEvent.KEYCODE_DPAD_DOWN: case KeyEvent.KEYCODE_DPAD_LEFT:
            case KeyEvent.KEYCODE_DPAD_RIGHT: case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_DPAD_CENTER:
            case KeyEvent.KEYCODE_ENTER: case KeyEvent.KEYCODE_BUTTON_B: case KeyEvent.KEYCODE_BACK:
            case KeyEvent.KEYCODE_ESCAPE: case KeyEvent.KEYCODE_BUTTON_L1: case KeyEvent.KEYCODE_BUTTON_R1:
            case KeyEvent.KEYCODE_BUTTON_X: case KeyEvent.KEYCODE_BUTTON_Y:
                return true;
            default:
                return false;
        }
    }

    private void switchTab(int dir) {
        if (tabs.length < 2) return;
        setTab(Options.step(tab, dir, tabs.length));
        cb.tab(tab);
    }

    private void activate() {
        final int n = nRows();
        if (sel >= n) { if (hub || sel - n != CLOSE_GAME || hasGame) cb.footer(sel - n); return; }
        Row r = cur().get(sel);
        if (!r.enabled || r.info) return;
        if (r.kind == Row.ACTION) { cb.action(r); return; }
        stepping(r);
        if (r.press()) { stepped(r, 1); cb.changed(r); }
    }

    // ---- touch ------------------------------------------------------------------------------------------------------
    private int dragRow = -1;

    /** the row under y as drawn (the list's scroll where it is now) */
    private int rowAt(float y) {
        final float rel = y - boxTop() - inset + shownScroll(SystemClock.uptimeMillis());
        final List<Row> rs = cur();
        for (int i = 0; i < rs.size(); i++) {
            final float t = rowY(rs, i);
            if (rel >= t && rel < t + rowH + gap) return i;
        }
        return -1;
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (rows == null || closing()) return false;
        final float x = e.getX(), y = e.getY();
        final int h = getHeight();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: {
                dragRow = -1;
                downRow = -1;
                downY = y;
                if (y < headerH) {
                    if (tabs.length > 0 && y >= tabTop && y <= tabTop + tabH && x >= tabLeft(0) && x < tabLeft(tabs.length)) {
                        int i = (int) ((x - tabLeft(0)) / segW);
                        if (i != tab) { setTab(i); cb.tab(i); }
                    }
                    return true;
                }
                if (y > h - footerH) {
                    int i = (int) ((x - pad / 2) / (btnW() + pad));
                    if (y < h - hintH && i >= 0 && i < footer.length && (hub || i != CLOSE_GAME || hasGame)) { moveFocus(nRows() + i); press(nRows() + i); cb.footer(i); }
                    return true;
                }
                int i = rowAt(y);
                if (i < 0) return true;
                downRow = i;
                moveFocus(i);
                Row r = cur().get(i);
                if (r.kind == Row.SLIDER) { dragRow = i; r.movedAt = -1; slide(r, x); } else press(i);
                return true;
            }
            case MotionEvent.ACTION_MOVE:
                if (dragRow >= 0 && dragRow < nRows()) slide(cur().get(dragRow), x);
                return true;
            case MotionEvent.ACTION_UP: {
                release();
                // a tap: the row touched, the finger still where it went down (the row may have scrolled under it
                // into view meanwhile)
                if (dragRow < 0 && downRow >= 0 && downRow == sel && Math.abs(y - downY) < 12 * dp) activate();
                dragRow = -1;
                downRow = -1;
                invalidate();
                return true;
            }
            default:
                return true;
        }
    }

    /** the row a touch went down on (-1: none) and where */
    private int downRow = -1;
    private float downY;

    private void moveFocus(int i) {
        if (i != sel) { selFrom = sel; sel = i; focusMoved(true); relight(); }
        selN = nRows();
        keepVisible();
        invalidate();
    }

    /** a slider dragged: the handle follows the finger itself (no spring between them), on the track as drawn */
    private void slide(Row r, float x) {
        final float tx0 = trackX0 > 0 ? trackX0 : trackLeft(cur(), getWidth()), tx1 = trackRight(r);
        if (r.setFraction((x - tx0) / Math.max(1f, tx1 - tx0))) { cb.changed(r); invalidate(); }
    }
}
