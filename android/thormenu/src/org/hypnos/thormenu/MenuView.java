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
 * Gamepad focus is one highlight that moves between rows and buttons on a spring: the focused item grows to 1.06,
 * its card morphs from 16 to 28 dp, it fills with secondaryContainer (a color fade) and gets a 3 dp primary outline
 * 3 dp outside it.
 *
 * Motion (Material 3 Expressive: springs only, Theme17): the view draws its own way in and out, so the window has no
 * animation of its own. In: the scrim fades in (effects); the panel rises from the bottom edge (the Thor key's
 * edge) and grows from 0.92 (spatial default); then the tabs, the title and chip, each visible row and each bar
 * button fade in and rise, one after another (Theme17.STAGGER_MS apart, each on its own spring). Out (about 215 ms,
 * effects-led): everything fades on effects default while the panel sinks and shrinks a little (standard spatial
 * fast); the host's window goes when the fade is at rest. A tab change brings the new page's rows in from the side,
 * staggered. A press squeezes the item to 0.94 and back (spatial fast); a switch's thumb moves and morphs from a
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

    private final Callbacks cb;
    private final float dp, sp;
    private Theme17 theme;
    private String[] tabs = new String[0];
    private List<Row>[] rows;
    private int tab, sel;           // sel: a row index, or rows.size() + i for bar button i
    private float scroll;
    private String stats = "", title = "";
    private boolean hasGame = true, confirm;
    private Drawable[] icons;       // per row of the current tab, or null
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

    // motion (uptime ms; -1: not yet / none)
    private long openAt = -1, closeAt = -1, tabAt = -1, focusAt = -1, rowsAt = -1, titleAt = -1, statsAt = -1,
        statsWaitAt = -1, pressAt = -1, releaseAt = -1;
    private Runnable onClosed;
    private final Runnable closeFallback = this::finishClose;
    private int tabFrom, selFrom = -1, rowsDir, pressed = -1, lastCount = -1;
    private final RectF hl = new RectF(), hlFrom = new RectF();
    private float hlRadius, hlFromRadius;
    private boolean hlValid;
    // per frame: the time, whether anything still moves, the menu's opacity (the exit), and the item being drawn's
    // opacity and offset
    private long now;
    private boolean moving;
    private float out = 1, a = 1, ox, oy;

    MenuView(Context c, Callbacks cb, Theme17 theme) {
        super(c);
        this.cb = cb;
        this.theme = theme;
        dp = c.getResources().getDisplayMetrics().density;
        sp = dp * c.getResources().getConfiguration().fontScale;
        pad = 16 * dp;
        tabTop = 12 * dp; tabH = 44 * dp; segW = 96 * dp;
        chipTop = 64 * dp; chipH = 28 * dp; headerH = 100 * dp;
        hintH = 24 * dp; secH = 28 * dp; keyW = 28 * dp; keyGap = 6 * dp;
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
     * the way its rows come in (dir +1: a page opened, from the right; -1: back, from the left; 0: in place).
     */
    void setPage(String[] tabs, List<Row>[] rows, int tab, int sel, int dir) {
        this.tabs = tabs;
        this.rows = rows;
        this.tab = tabFrom = Math.max(0, Math.min(tab, rows.length - 1));
        this.sel = sel;
        icons = null; pressed = -1;
        if (dir != 0) scroll = 0;
        float widest = 0;
        for (String t : tabs) widest = Math.max(widest, tabP.measureText(t));
        segW = Math.max(96 * dp, widest + 28 * dp);
        clampSel();
        if (hlValid && dir != 0) { rowsAt = titleAt = SystemClock.uptimeMillis(); rowsDir = dir; }
        selFrom = -1;
        focusMoved();
        if (getHeight() > 0) keepVisible();
        relight();
        invalidate();
    }

    /** the pad's drawing on this page (ART_*), and the labels around it when it is the page (Help) */
    void setArt(int mode, Guide.Label[] guide) { artMode = mode; this.guide = guide; relight(); invalidate(); }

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
        clampSel();
        // a page that was empty (loading) and now has rows: they come in, staggered
        if (lastCount == 0 && nRows() > 0 && closeAt < 0) { rowsAt = SystemClock.uptimeMillis(); rowsDir = 0; }
        invalidate();
    }

    void setTab(int t) {
        if (t != tab && hlValid) {
            tabFrom = tab;
            tabAt = SystemClock.uptimeMillis();
            rowsAt = tabAt;
            rowsDir = t > tab ? 1 : -1;
        } else tabFrom = t;
        tab = t; sel = 0; scroll = 0; icons = null; focusMoved();
        invalidate();
    }
    int tab() { return tab; }

    void setStats(String s) {
        if (s.isEmpty()) { if (!stats.isEmpty() || statsWaitAt < 0) statsWaitAt = SystemClock.uptimeMillis(); }
        else if (stats.isEmpty()) statsAt = SystemClock.uptimeMillis();
        stats = s;
        invalidate();
    }

    void setTitle(String s) {
        s = s == null ? "" : s;
        if (hlValid && !s.equals(title)) titleAt = SystemClock.uptimeMillis();
        title = s;
        invalidate();
    }
    void setIcons(Drawable[] d) { icons = d; invalidate(); }

    /** is a game behind the menu: without one the first button closes the menu and Close game is off */
    void setGame(boolean has) { hasGame = has; if (!has) confirm = false; invalidate(); }

    /** Close game asks ("Press again", in the error color) or no longer does */
    void setConfirm(boolean on) { confirm = on && hasGame; invalidate(); }
    void reset() { sel = 0; scroll = 0; }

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

    /** a spring at t: notes whether it still moves (another frame), returns its value */
    private float spring(Theme17.Spring s, float t) {
        if (!s.settled(t)) moving = true;
        return s.value(t);
    }

    /** an item coming in at start: its opacity into a (with the exit's), its rise (px, rise at most) returned */
    private float enter(long start, float rise) {
        final float t = since(start, now);
        a = out * spring(Theme17.EFFECTS_DEFAULT, t);
        return (1 - spring(Theme17.STANDARD_SPATIAL_DEFAULT, t)) * rise;
    }

    /** row i's opacity and offset (a, ox, oy): the entrance (rising) or a tab change (from the side), staggered */
    private void rowMotion(int i) {
        final int j = Math.max(0, Math.min(STAGGERED, i - (int) (scroll / (rowH + gap))));
        final float off = enter(rowsAt + j * (rowsDir == 0 ? Theme17.STAGGER_MS : 25), 1);
        ox = rowsDir * off * 32 * dp;
        oy = rowsDir == 0 ? off * 16 * dp : 0;
    }

    /** item's press squeeze: down at pressAt, up at releaseAt (at least 80 ms later), on spatial fast */
    private float squeeze(int item) {
        if (item != pressed) return 1;
        float in = spring(Theme17.SPATIAL_FAST, since(pressAt, now)), back = 0;
        if (releaseAt >= 0) back = spring(Theme17.SPATIAL_FAST, since(Math.max(releaseAt, pressAt + 80), now));
        return 1 - (1 - Theme17.PRESS_SCALE) * (in - back);
    }

    /** how much row i has the focus, on spatial fast (for its round control's emphasis) */
    private float emphasis(int i) {
        if (i != sel && i != selFrom) return 0;
        float f = hlValid ? spring(Theme17.SPATIAL_FAST, since(focusAt, now)) : 1;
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

    /** a color at the current item's opacity (a), times its own */
    private int ink(int color) { return Theme17.alpha(color, a); }
    private int ink(int color, float own) { return Theme17.alpha(color, a * own); }

    /** a slider's handle where it is drawn: springing from where it was to its value after a step */
    private float shownValue(Row r, long at) {
        if (r.movedAt < 0 || r.value < 0) return r.value;
        float t = since(r.movedAt, at);
        if (at == now) return r.from + (r.value - r.from) * spring(Theme17.STANDARD_SPATIAL_FAST, t);
        return r.from + (r.value - r.from) * Theme17.STANDARD_SPATIAL_FAST.value(t);
    }

    // ---- geometry ---------------------------------------------------------------------------------------------------
    private float boxTop() { return headerH; }
    private float boxBottom() { return getHeight() - footerH; }
    private float rowTop(int i) { return boxTop() + inset + rowY(i) - scroll; }
    /** row i's place in its list (px from the list's top): the rows before it, and every group heading down to its own */
    private float rowY(int i) {
        float y = i * (rowH + gap);
        final List<Row> rs = cur();
        for (int j = 0; j <= i && j < rs.size(); j++) if (!rs.get(j).section.isEmpty()) y += secH;
        return y;
    }
    private float rowLeft() { return pad + inset + (artMode == ART_SIDE ? paneW() : 0); }
    /** the drawing's share of the page beside the rows */
    private float paneW() { return (getWidth() - 2 * pad - 2 * inset) * 0.36f; }
    private float rowRight() { return getWidth() - pad - inset; }
    private float btnW() { return (getWidth() - pad * (footer.length + 1)) / footer.length; }
    private float btnLeft(int i) { return pad + i * (btnW() + pad); }
    private float btnTop() { return getHeight() - footerH + 10 * dp; }
    private float tabLeft(float i) { return pad + keyW + keyGap + i * segW; }
    /** where the header's free part starts: past the tabs and the R1 badge */
    private float tabsRight() { return tabs.length == 0 ? 0 : tabLeft(tabs.length) + keyGap + keyW; }
    /** where a slider's track starts: past the longest label ("Bottom screen brightness") on a 620 dp panel */
    private float trackLeft(int w) { return artMode == ART_SIDE ? rowLeft() + (rowRight() - rowLeft()) * 0.56f : w * 0.5f; }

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
        now = SystemClock.uptimeMillis();
        moving = false;
        if (openAt < 0) { openAt = now; rowsAt = now + ROWS_AT; rowsDir = 0; } // (the entrance starts with its first frame)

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
        c.save();
        final float scale = 0.92f + 0.08f * rise - shrink;
        c.translate(0, (1 - rise) * 64 * dp + drop);
        c.scale(scale, scale, w / 2f, h);

        // header: the segmented tabs (the selection slides on spatial default, the labels' colors fade), the game,
        // the statistics chip (a loading indicator while the first statistics are on their way)
        float dy = enter(openAt + TABS_AT, 12 * dp);
        c.save();
        c.translate(0, dy);
        final float tt = since(tabAt, now);
        final float tp = spring(Theme17.SPATIAL_DEFAULT, tt);
        final float te = spring(Theme17.EFFECTS_DEFAULT, tt);
        final float segX = tabLeft(tabFrom + (tab - tabFrom) * tp);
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
        final float nt = since(titleAt, now); // (a new title fades and rises in)
        a = ha * spring(Theme17.EFFECTS_DEFAULT, nt);
        final float titleY = tabTop + tabH / 2 + titleP.getTextSize() / 3 + dy + (1 - spring(Theme17.STANDARD_SPATIAL_DEFAULT, nt)) * 8 * dp;
        titleP.setColor(ink(k[Theme17.ON_SURFACE]));
        if (tabs.length == 0) { // (a page of HypnOS settings: its name is the heading, at the left)
            headP.setColor(ink(k[Theme17.ON_SURFACE]));
            c.drawText(title, pad + 8 * dp, titleY + (headP.getTextSize() - titleP.getTextSize()) / 3, headP);
        } else {
            final float titleX = Math.max(tabsRight() + pad, w - pad - titleP.measureText(title));
            c.save();
            c.clipRect(tabsRight() + pad, 0, w - pad, headerH);
            c.drawText(title, titleX, titleY, titleP);
            c.restore();
        }
        c.save();
        c.translate(0, dy);
        if (!stats.isEmpty()) {
            a = ha * spring(Theme17.EFFECTS_DEFAULT, since(statsAt, now));
            float cw = Math.min(w - 2 * pad, value.measureText(stats) + 24 * dp);
            rect.set(pad, chipTop, pad + cw, chipTop + chipH);
            fill.setColor(ink(k[Theme17.SURFACE_CONTAINER_HIGH]));
            c.drawRoundRect(rect, chipH / 2, chipH / 2, fill);
            value.setColor(ink(k[Theme17.ON_SURFACE_VARIANT]));
            c.save();
            c.clipRect(rect.left, rect.top, rect.right - 12 * dp, rect.bottom);
            c.drawText(stats, pad + 12 * dp, chipTop + chipH / 2 + value.getTextSize() / 3, value);
            c.restore();
        }
        drawLoading(c, pad + chipH / 2, chipTop + chipH / 2, 11 * dp, statsWaitAt, k[Theme17.PRIMARY],
            ha * waitAlpha(statsWaitAt, stats.isEmpty() ? -1 : statsAt));
        c.restore();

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
        // the pad's drawing: beside the rows with the focused row's controls lit (a color fade and a small pop), or
        // the page itself with its labels (Help); it comes in with the page
        if (artMode != ART_NONE && art != null) {
            final float lt = since(litAt, now);
            final float lf = spring(Theme17.EFFECTS_DEFAULT, lt), lpop = spring(Theme17.SPATIAL_FAST, lt);
            final float pt = since(rowsAt, now);
            final float pa = out * spring(Theme17.EFFECTS_DEFAULT, pt);
            final float px = rowsDir * (1 - spring(Theme17.STANDARD_SPATIAL_DEFAULT, pt)) * 32 * dp;
            c.save();
            c.clipPath(box);
            c.translate(px, 0);
            if (artMode == ART_SIDE) art.draw(c, k, pad + inset, top + inset, pad + inset + paneW() - 2 * gap, bottom - inset, lit, litFrom, lf, lpop, pa, null);
            else art.draw(c, k, pad + inset, top + inset, w - pad - inset, bottom - inset, lit, litFrom, lf, lpop, pa, guide);
            c.restore();
        }

        // the focus highlight: from where it was to the focused item, on spatial fast; its fill a color fade
        final float rest = focusRect();
        final float ft = since(focusAt, now);
        final float fp = hlValid ? spring(Theme17.SPATIAL_FAST, ft) : 1;
        final float fe = spring(Theme17.EFFECTS_DEFAULT, ft);
        final boolean onRow = sel < nRows();
        final float morph = onRow ? Theme17.CARD_FOCUSED * dp - rest : 0; // (a pill stays a pill)
        final float cx = (rect.left + rect.right) / 2, cy = (rect.top + rect.bottom) / 2;
        final float hw = (rect.right - rect.left) / 2 * Theme17.FOCUS_SCALE, hh = (rect.bottom - rect.top) / 2 * Theme17.FOCUS_SCALE;
        final float toRadius = (rest + morph) * (onRow ? 1 : Theme17.FOCUS_SCALE);
        if (hlValid && fp != 1) {
            hl.set(lerp(hlFrom.left, cx - hw, fp), lerp(hlFrom.top, cy - hh, fp), lerp(hlFrom.right, cx + hw, fp), lerp(hlFrom.bottom, cy + hh, fp));
            hlRadius = Math.max(0, lerp(hlFromRadius, toRadius, fp));
        } else {
            hl.set(cx - hw, cy - hh, cx + hw, cy + hh);
            hlRadius = toRadius;
            if (!hlValid) { hlFrom.set(hl.left, hl.top, hl.right, hl.bottom); hlFromRadius = hlRadius; } // (placed: no move)
        }
        hlValid = true;

        // the rows: cards, the highlight, then their content; each row on its own entrance (or page) spring, and
        // squeezed while pressed
        final List<Row> rs = cur();
        final float rowCx = (rowLeft() + rowRight()) / 2;
        c.save();
        c.clipPath(box);
        for (int i = 0; i < rs.size(); i++) {
            float y = rowTop(i);
            if (y + rowH < top || y - secH > bottom) continue;
            rowMotion(i);
            float sq = squeeze(i);
            c.save();
            c.translate(ox, oy);
            c.scale(sq, sq, rowCx, y + rowH / 2);
            rect.set(rowLeft(), y, rowRight(), y + rowH);
            fill.setColor(ink(k[Theme17.SURFACE_CONTAINER_HIGH]));
            c.drawRoundRect(rect, Theme17.CARD_REST * dp, Theme17.CARD_REST * dp, fill);
            c.restore();
            // the group this row opens: its heading above it, with the row (not squeezed with it)
            final String sec = rs.get(i).section;
            if (!sec.isEmpty()) {
                value.setColor(ink(k[Theme17.PRIMARY]));
                c.drawText(sec, rowLeft() + 16 * dp + ox, y - secH / 2 + value.getTextSize() / 3 + oy, value);
            }
        }
        c.restore();
        if (onRow) {
            rowMotion(sel);
            float sq = squeeze(sel);
            c.save();
            c.translate(ox, oy);
            c.scale(sq, sq, (hl.left + hl.right) / 2, (hl.top + hl.bottom) / 2);
            drawHighlight(c, k, fe);
            c.restore();
        }
        c.save();
        c.clipPath(box);
        for (int i = 0; i < rs.size(); i++) {
            float y = rowTop(i);
            if (y + rowH < top || y > bottom) continue;
            rowMotion(i);
            float sq = squeeze(i);
            c.save();
            c.translate(ox, oy);
            c.scale(sq, sq, rowCx, y + rowH / 2);
            drawRow(c, k, rs.get(i), i, y, w, i == sel ? fe : 0);
            c.restore();
        }
        c.restore();
        lastCount = rs.size();
        // an empty page is one still loading (the switcher's list): the loading indicator in its middle
        if (rs.isEmpty() && artMode != ART_FULL) drawLoading(c, boxCx, boxCy, 19 * dp, rowsAt, k[Theme17.PRIMARY], out * waitAlpha(rowsAt, -1));

        // the bar: full pills; the way back filled (primary), the rest tonal; each in on its own spring. Each shows
        // the button that does the same from anywhere in the menu (B, Y, X). Close game asking is the error color.
        for (int i = 0; i < footer.length; i++) {
            final int item = rs.size() + i;
            final float by = enter(openAt + FOOTER_AT + i * Theme17.STAGGER_MS, 16 * dp);
            final float sq = squeeze(item);
            final boolean asks = !hub && i == CLOSE_GAME && confirm, off = !hub && i == CLOSE_GAME && !hasGame;
            final String text = footerLabel(i), key = footerKey[i];
            if (off) a *= 0.38f;
            c.save();
            c.translate(0, by);
            c.scale(sq, sq, btnLeft(i) + btnW() / 2, btnTop() + btnH / 2);
            rect.set(btnLeft(i), btnTop(), btnLeft(i) + btnW(), btnTop() + btnH);
            fill.setColor(ink(k[asks ? Theme17.ERROR : i == RESUME ? Theme17.PRIMARY : Theme17.SURFACE_CONTAINER_HIGH]));
            c.drawRoundRect(rect, btnH / 2, btnH / 2, fill);
            if (sel == item) drawHighlight(c, k, fe);
            if (sel == item && asks) { fill.setColor(ink(k[Theme17.ERROR], fe)); c.drawRoundRect(hl, hlRadius, hlRadius, fill); }
            final float f = sel == item && !asks ? fe : 0;
            final int on = asks ? k[Theme17.SURFACE_DIM] : Theme17.blend(k[i == RESUME ? Theme17.ON_PRIMARY : Theme17.ON_SURFACE], k[Theme17.ON_SECONDARY_CONTAINER], f);
            final int under = asks ? k[Theme17.ERROR] : Theme17.blend(k[i == RESUME ? Theme17.PRIMARY : Theme17.SURFACE_CONTAINER_HIGH], k[Theme17.SECONDARY_CONTAINER], f);
            final float tw = tabP.measureText(text), kw = key.isEmpty() ? 0 : 20 * dp + 6 * dp;
            final float tx = btnLeft(i) + (btnW() - tw - kw) / 2, bcy = btnTop() + btnH / 2;
            if (kw > 0) badge(c, key, tx + 10 * dp, bcy, ink(on), ink(under));
            tabP.setColor(ink(on));
            c.drawText(text, tx + kw, bcy + tabP.getTextSize() / 3, tabP);
            c.restore();
        }

        // the line at the foot: what the focused item is (its help), and what the pad does to it
        final float ly = h - hintH / 2 - 6 * dp + enter(openAt + FOOTER_AT + footer.length * Theme17.STAGGER_MS, 8 * dp);
        final int n = rs.size();
        final Row fr = sel < n ? rs.get(sel) : null;
        final String help = fr != null ? fr.footLine() : hub ? footerHelp[sel - n] : sel - n == CLOSE_GAME && confirm ? CONFIRM_HELP
            : sel - n == CLOSE_GAME && !hasGame ? Options.OFF_NO_GAME
            : sel - n == RESUME && !hasGame ? NO_GAME_HELP : FOOTER_HELP[sel - n];
        final boolean arrows = fr == null || fr.kind == Row.SLIDER || fr.kind == Row.CHOICE;
        // (a row that only shows a fact, and one waiting for a button of the pad, offer nothing)
        final boolean usable = fr == null ? hub || sel - n != CLOSE_GAME || hasGame
            : fr.enabled && !fr.info && !(fr.prompt && !fr.asking.isEmpty());
        final String does = fr == null ? HINT_SELECT : fr.kind == Row.SLIDER ? HINT_ADJUST : fr.kind == Row.CHOICE ? HINT_CHANGE
            : fr.kind == Row.TOGGLE ? HINT_SWITCH : HINT_SELECT;
        float hx = w - pad - 8 * dp;
        if (fr != null && fr.closable) {
            // a row X closes (an app on the Apps tab): X and its word first, at the right end, then A's
            helpP.setColor(ink(k[Theme17.ON_SURFACE_VARIANT]));
            hx -= helpP.measureText(HINT_CLOSE);
            c.drawText(HINT_CLOSE, hx, ly + helpP.getTextSize() / 3, helpP);
            hx -= 6 * dp + 10 * dp;
            final boolean asks = !fr.asking.isEmpty();
            badge(c, "X", hx, ly, ink(k[asks ? Theme17.ERROR : Theme17.SURFACE_CONTAINER_HIGHEST]), ink(k[asks ? Theme17.SURFACE_DIM : Theme17.ON_SURFACE]));
            hx -= 10 * dp + 16 * dp;
        }
        if (usable) {
            // right to left: the word, then the button (A for a row that A acts on; the d-pad's sides for the others)
            helpP.setColor(ink(k[Theme17.ON_SURFACE_VARIANT]));
            final boolean both = fr == null; // (the bar: the sides move along it, A presses)
            final String word = both ? HINT_SELECT : does;
            hx -= helpP.measureText(word);
            c.drawText(word, hx, ly + helpP.getTextSize() / 3, helpP);
            hx -= 6 * dp + 10 * dp;
            if (arrows && !both) sides(c, hx, ly, ink(k[Theme17.ON_SURFACE]));
            else badge(c, "A", hx, ly, ink(k[Theme17.SURFACE_CONTAINER_HIGHEST]), ink(k[Theme17.ON_SURFACE]));
            hx -= 10 * dp + 12 * dp;
        }
        helpP.setColor(ink(k[Theme17.ON_SURFACE_VARIANT]));
        c.save();
        c.clipRect(pad + 8 * dp, ly - hintH / 2, hx, ly + hintH / 2);
        c.drawText(help, pad + 8 * dp, ly + helpP.getTextSize() / 3, helpP);
        c.restore();
        c.restore();
        if (moving) postInvalidateOnAnimation();
    }

    private String footerLabel(int i) {
        return hub ? footer[i] : i == RESUME && !hasGame ? NO_GAME : i == CLOSE_GAME && confirm ? CONFIRM : FOOTER[i];
    }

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

    private void drawHighlight(Canvas c, int[] k, float fe) {
        fill.setColor(ink(k[Theme17.SECONDARY_CONTAINER], fe));
        c.drawRoundRect(hl, hlRadius, hlRadius, fill);
        final float off = (Theme17.FOCUS_GAP + Theme17.FOCUS_OUTLINE / 2) * dp;
        rect.set(hl.left - off, hl.top - off, hl.right + off, hl.bottom + off);
        stroke.setColor(ink(k[Theme17.PRIMARY], fe));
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
            icon.setAlpha(Math.round(255 * Math.max(0f, Math.min(1f, a))));
            icon.draw(c);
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
            drawSwitch(c, k, r, right, cy, emphasis(i));
            drawLoading(c, right - 52 * dp - 20 * dp, cy, 10 * dp, r.busyAt, k[Theme17.PRIMARY], wait);
            return;
        }
        // X asking on this row (an app to close): the question in the error color, in place of the value
        final boolean asks = !r.asking.isEmpty();
        final String shown = asks ? r.asking : r.valueText;
        final float vw = value.measureText(shown);
        // a choice stepped: its new value fades in and slides in from the side it came from
        float va = 1, vx = 0;
        if (r.kind == Row.CHOICE && r.movedAt >= 0) {
            float t = since(r.movedAt, now);
            va = spring(Theme17.EFFECTS_FAST, t);
            vx = r.dir * (1 - spring(Theme17.STANDARD_SPATIAL_FAST, t)) * 12 * dp;
        }
        if (asks) {
            rect.set(right - vw - 12 * dp, cy - 14 * dp, right + 4 * dp, cy + 14 * dp);
            fill.setColor(ink(k[r.prompt ? Theme17.PRIMARY : Theme17.ERROR]));
            c.drawRoundRect(rect, 14 * dp, 14 * dp, fill);
            value.setColor(ink(k[r.prompt ? Theme17.ON_PRIMARY : Theme17.SURFACE_DIM]));
            c.drawText(shown, right - vw - 4 * dp, cy + value.getTextSize() / 3, value);
            return;
        }
        value.setColor(ink(onVar, alpha * va));
        c.drawText(shown, right - vw + vx, cy + value.getTextSize() / 3, value);
        drawLoading(c, right - vw - 20 * dp, cy, 10 * dp, r.busyAt, k[Theme17.PRIMARY], wait);
        if (r.kind == Row.SLIDER) drawSlider(c, k, shownValue(r, now), trackLeft(w), right - vw - 16 * dp, cy, alpha, f);
    }

    /**
     * The Material 3 switch, 52x32: on, a primary track and an onPrimary thumb of 24 dp; off, an outlined
     * surfaceContainerHighest track and an outline thumb of 16 dp. Flipped, the thumb moves and grows on spatial
     * fast, the colors fade on effects default, and the thumb's shape morphs from a circle to the HypnOS cookie (on)
     * or back (off) on the morph spring, turning a quarter turn as it does. Focused (emphasis), the thumb grows 2 dp.
     */
    private void drawSwitch(Canvas c, int[] k, Row r, float right, float cy, float emphasis) {
        final float t = since(r.flipAt, now);
        float q = spring(Theme17.SPATIAL_FAST, t), e = spring(Theme17.EFFECTS_DEFAULT, t), m = spring(Theme17.MORPH, t);
        if (!r.on) { q = 1 - q; e = 1 - e; m = 1 - m; }
        rect.set(right - 52 * dp, cy - 16 * dp, right, cy + 16 * dp);
        fill.setColor(ink(Theme17.blend(k[Theme17.SURFACE_CONTAINER_HIGHEST], k[Theme17.PRIMARY], e)));
        c.drawRoundRect(rect, 16 * dp, 16 * dp, fill);
        if (e < 1) {
            stroke.setColor(ink(k[Theme17.OUTLINE], 1 - e));
            stroke.setStrokeWidth(2 * dp);
            rect.set(rect.left + dp, rect.top + dp, rect.right - dp, rect.bottom - dp);
            c.drawRoundRect(rect, 15 * dp, 15 * dp, stroke);
        }
        final float x = lerp(right - 36 * dp, right - 16 * dp, q);
        final float radius = (lerp(8, 12, q) + 2 * emphasis) * dp;
        Shapes.outline(shape, Shapes.CIRCLE, Shapes.COOKIE9, m, x, cy, radius, 90 * m);
        fill.setColor(ink(Theme17.blend(k[Theme17.OUTLINE], k[Theme17.ON_PRIMARY], e)));
        c.drawPath(shape, fill);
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

    private void keepVisible() {
        if (sel >= nRows()) return;
        float area = boxBottom() - boxTop() - 2 * inset;
        // (a group's first row brings its heading into view with it)
        float y = rowY(sel), head = cur().get(sel).section.isEmpty() ? 0 : secH;
        if (y - head < scroll) scroll = y - head;
        else if (y + rowH > scroll + area) scroll = y + rowH - area;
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

    /** r is about to be stepped: note where its motion starts */
    private void stepping(Row r) {
        long t = SystemClock.uptimeMillis();
        if (r.kind == Row.SLIDER) r.from = r.value < 0 ? 0.5f : shownValue(r, t);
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
        final int was = sel;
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
        if (sel != was) { selFrom = was; focusMoved(); }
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

    private int rowAt(float y) {
        final float rel = y - boxTop() - inset + scroll;
        for (int i = 0; i < nRows(); i++) {
            final float t = rowY(i);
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
        if (i != sel) { selFrom = sel; sel = i; focusMoved(); relight(); }
        invalidate();
    }

    /** a slider dragged: the handle follows the finger itself (no spring between them) */
    private void slide(Row r, float x) {
        float tx0 = trackLeft(getWidth()), tx1 = rowRight() - 16 * dp - value.measureText("100%") - 16 * dp;
        if (r.setFraction((x - tx0) / Math.max(1f, tx1 - tx0))) { cb.changed(r); invalidate(); }
    }
}
