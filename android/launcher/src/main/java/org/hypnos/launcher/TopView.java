package org.hypnos.launcher;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.os.SystemClock;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;

/**
 * The top screen (display 0, 1920x1080 at 120 Hz; also the TV when docked): the spotlight carousel. The focused
 * game's picture is the whole scene, under scrims that keep the words readable. Over it:
 *   the bar     the HypnOS mark, a strip of tabs (Jump back in, Favourites when there are some, one tab per system
 *               with games, the dock's pinned apps; L1 and R1 move between them), the clock, Wi-Fi, the battery and
 *               the player;
 *   the hero    the focused game's system and name, what A does, its place in the row, its play time;
 *   the row     the shown tab's games as one row of box art, the focused tile much bigger, ringed and glowing;
 *   the foot    what the buttons do here.
 * X opens the focused game's details and Start the options, both as a sheet at the right; Y marks a favourite.
 *
 * One custom View, drawn in onDraw: no child views to measure or lay out. Everything that moves is a spring
 * (Tokens: Material 3 Expressive), never a duration and a curve. The row is laid out from one spring, the focus's
 * place along it: as it goes from one tile to the next, the tile left gives its size to the next one, so the row's
 * length never changes and the row scrolls with it; the focused tile itself grows on a second, bouncier spring, so
 * it pops. The scene crossfades, the hero's words fade and rise, a tab's pill opens as the one before closes and
 * its row slides in. A pressed tile squeezes and springs back; while what it starts is coming up, Material 3's
 * loading indicator morphs on it. In the dock's tab an icon morphs from a circle into the 9-sided cookie (the
 * HypnOS mark) when focused. The first appearance after the process starts is an entrance: the scene out of
 * black, the hero, the tiles one by one, then the bar and the hints (Entrance). A frame is asked for only while
 * something moves; a settled screen draws nothing, and no frame allocates.
 */
public class TopView extends View {
    public interface Listener {
        /** A on a tile; row: the tab's index, -1 for an app of the dock */
        void open(Tile t, int row);
        /** the focused tile changed (the scene's picture; the stick lights' colour in mode "screen") */
        void focused(Tile t);
        /** Y on a game: it becomes a favourite, or stops being one (the listener flips Tile.favourite and keeps it) */
        default void favourite(Tile t) { }
        /** A on a row of the options sheet (setOptions); true: the sheet stays open (the row changed its label) */
        default boolean option(int index) { return false; }
        /**
         * Cards first..last of a row are on screen or about to be (the focus or the tab moved, the data changed): the
         * pictures to have ready. Cards far from the view are not reported, so a library of thousands of games never
         * has thousands of covers decoded. Not called from onDraw.
         */
        default void showing(Row row, int first, int last) { }
        /** A on the empty panel's "Rescan" (no games yet): the library read again */
        default void rescan() { }
        /** A on "Set up" after a failed start (failed(chip, true)): the way to set the emulator up */
        default void setup() { }
        /** the game page's facts for a game (X on it); null: no page, the view makes do with the tile's own */
        default Page page(Tile t) { return null; }
        /**
         * A on a pill of the game page: PILL_PERF and PILL_EMU change the value (the listener gives the new Page with
         * setPage), PILL_HIDE hides the game (the listener stores it and gives the rows again without it)
         */
        default void pageAction(Tile t, int pill) { }
    }

    /** the game page's pills, in their order; Play and Favourite are the view's own */
    public static final int PILL_PLAY = 0, PILL_FAV = 1, PILL_PERF = 2, PILL_EMU = 3, PILL_HIDE = 4;

    /**
     * What the game page shows besides the tile: when it was played last, the per-game performance profile's value
     * (null: hypnos-hwd isn't there, the pill is left out) and the emulator it starts with (null: its system has one
     * way to start, the pill is left out). Made by the listener when the page opens or a value changes.
     */
    public static final class Page {
        public String last = "", perf, emulator;
    }

    /** a tab: its name and its tiles. big: a tab of games from several systems (each tile says which) */
    public static final class Row {
        public final String title;
        public final boolean big;
        public final List<Tile> tiles;
        final int kind, accent;	// (its glyph and accent, from its name: Systems)
        boolean apps;	// (the dock's tab: round icons)
        float labelW = -1, aspect;	// (the title's width, measured once; the covers' proportion, 0 until one has come)
        public Row(String title, boolean big, List<Tile> tiles) {
            this.title = title; this.big = big; this.tiles = tiles;
            kind = Systems.kind(title);
            accent = Systems.accent(title);
        }
    }

    private final Draw d;
    private Listener listener;
    private final List<Row> rows = new ArrayList<>();
    private final HashMap<String, Integer> cols = new HashMap<>();	// each tab's last focused tile, by the tab's name
    private int tab, col;
    // the focus's place along the row (the layout and the scroll follow it) and the focused tile's own growth
    private final Spring pos = new Spring(0, Tokens.SPATIAL_DEFAULT), grow = new Spring(1, Tokens.SPATIAL_FAST),
            ringAlpha = new Spring(1, Tokens.EFFECTS_DEFAULT);
    private Tile litTile;
    // a touch hid the ring: it stays hidden (a reload, a backdrop, a refill do not bring it back) until a key comes
    private boolean touchHid;
    // a press: the focused tile squeezes to Tokens.PRESS_SCALE and springs back (press goes to 1, then back to 0)
    private final Spring press = new Spring(0, Tokens.SPATIAL_FAST);
    // the tabs: the shown tab's pill opens (tabOn) as the one before closes; the strip scrolls when it is too long
    private final Spring tabOn = new Spring(1, Tokens.SPATIAL_FAST), strip = new Spring(0, Tokens.SPATIAL_DEFAULT);
    private int tabBefore = -1;
    // changing tabs: the new row fades in (effects) and slides in from its side (standard spatial), the one before fades out
    private final Spring rowIn = new Spring(1, Tokens.EFFECTS_DEFAULT), rowSlide = new Spring(0, Tokens.STANDARD_DEFAULT);
    private Row rowOut;
    private float rowOutPos;
    // the hero's words fade in (effects) and rise into place (standard spatial); the name they replace fades out
    private final Spring heroIn = new Spring(1, Tokens.EFFECTS_DEFAULT), heroRise = new Spring(0, Tokens.STANDARD_DEFAULT),
            tint = new Spring(1, Tokens.EFFECTS_SLOW);
    private Tile heroTile, heroPrev;
    private int tintFrom, tintTo;
    private float actionRight;	// (the action pill's right edge, for a tap)
    private String place = "", action = "";	// ("3 / 12", "Play": made when the focus moves, not per frame)
    // the scene: the focused game's picture and the one it replaces, crossfading (never more than two). own: a
    // screenshot given to the view, recycled when it is out; soft: a cover stretched (a game without a screenshot)
    private Bitmap backNow, backPrev;
    private boolean ownNow, ownPrev, softNow, softPrev;
    private final Spring backIn = new Spring(1, Tokens.EFFECTS_SLOW);
    private final Paint scrimLeft, scrimTop, scrimFoot;
    // the loading indicator on the tile being started, from the press until the launcher is hidden (or LOAD_TIMEOUT)
    private Tile loadTile;
    private long loadStart;
    private final Spring loadIn = new Spring(0, Tokens.EFFECTS_DEFAULT), loadPop = new Spring(0, Tokens.SPATIAL_DEFAULT);
    /** how long the indicator waits for what it starts before it gives up and fades out */
    static final long LOAD_TIMEOUT_MS = 10_000;
    private final Entrance in = new Entrance();
    private boolean other;	// (there is a bottom screen: Select goes to it, and the foot says so)
    private long lastFrame;
    // the sheet at the right: a game's details (X) or the options (Start); its rows, the one chosen, its words
    private static final int NONE = 0, OPTIONS = 2;
    private int sheet = NONE, sheetShown = NONE, sheetSel, sheetCount;
    private final Spring sheetIn = new Spring(0, Tokens.EFFECTS_DEFAULT), sheetSlide = new Spring(0, Tokens.SPATIAL_DEFAULT),
            sheetSelY = new Spring(0, Tokens.SPATIAL_FAST);
    private final String[] sheetRows = new String[8];
    private String[] options = new String[0];
    // the game page (X on a game): the details sheet grown to the whole screen. Its cover flies from the tile to its
    // place and back on a spatial spring (pageIn, which may overshoot a little; it runs from 0 to PAGE_SPAN, so the
    // spring settles on the cover's pixels rather than snapping at a hundredth of the way), the panel fades in
    // (effects) and rises (standard spatial); the chosen pill's plate glides between pills (spatial fast). B: back to
    // the row, the focus where it was
    private boolean page;
    private Tile pageTile;
    private Page pageFacts;
    private final Spring pageIn = new Spring(0, Tokens.SPATIAL_DEFAULT), pageFade = new Spring(0, Tokens.EFFECTS_DEFAULT),
            pageRise = new Spring(0, Tokens.STANDARD_DEFAULT), pillSel = new Spring(0, Tokens.SPATIAL_FAST);
    private final int[] pills = new int[5];
    private final String[] pillLabel = new String[5], pageName = new String[2];
    private final float[] pillX = new float[5], pillW = new float[5];
    private int pillCount, pill;
    private float pageNameSize;
    private String pageFacts1 = "";
    // the focused tile's rectangle as last drawn (where the page's cover flies from and back to)
    private float focL, focT, focR, focB;
    // a failed start (failed()): one error chip in the hero for ERROR_MS instead of its chips, "Set up" on the action
    // pill where there is a way; it fades in and out (effects), and goes when the focus moves
    private String error;
    private boolean errorSetup;
    private final Spring errorIn = new Spring(0, Tokens.EFFECTS_DEFAULT);
    private final int errorInk;
    private final Runnable errorEnd = () -> clearError();
    /** how long the hero says why a game did not start */
    static final long ERROR_MS = 5000;
    // no games yet: the games folder really used ("Games folder: SD card/roms"; "" not known)
    private String folder = "";
    private float rescanL, rescanT, rescanR, rescanB;	// (the empty panel's Rescan pill, for a tap)
    // the foot: what the buttons do here, as pairs of a button and a word (made when the focus moves)
    private final String[] hintButton = new String[4], hintWord = new String[4];
    private int hintCount;

    // status, set by the activity (once a minute, and on battery or Wi-Fi changes)
    private String time = "", day = "", date = "", player = "";
    private int battery = -1, wifi = -1;
    private boolean charging;
    private String pct = "";	// (made when the status changes, not per frame)

    public TopView(Context c, Tokens t, float density) {
        super(c);
        d = new Draw(t, density, 1f);
        tintFrom = tintTo = t.surface;
        // the scene's scrims (Tokens.SCENE_*): the surface under the hero's words at the left, under the bar at the
        // top, and rising to solid at the foot, under the row and the hints
        int clear = Draw.withAlpha(t.surface, 0f), under = Draw.withAlpha(t.surface, Tokens.SCENE_SCRIM);
        scrimLeft = Draw.gradient(1, 0, new int[] { under, under, clear, clear }, new float[] { 0f, Tokens.SCENE_SCRIM_HOLD, Tokens.SCENE_SCRIM_END, 1f });
        scrimTop = Draw.gradient(0, 1, new int[] { Draw.withAlpha(t.surface, Tokens.SCENE_TOP), clear }, new float[] { 0f, 1f });
        scrimFoot = Draw.gradient(0, 1, new int[] { clear, Draw.withAlpha(t.surface, Tokens.SCENE_FOOT), t.surface }, new float[] { 0f, 0.62f, 1f });
        errorInk = errorInk(t);
        setFocusable(true);
        setFocusableInTouchMode(true);
    }

    /** how opaque the scrim under the hero's words is at x, a part of the width (the contrast check asks) */
    static float scrimAt(float x) {
        if (x <= Tokens.SCENE_SCRIM_HOLD) return Tokens.SCENE_SCRIM;
        if (x >= Tokens.SCENE_SCRIM_END) return 0f;
        return Tokens.SCENE_SCRIM * (1f - (x - Tokens.SCENE_SCRIM_HOLD) / (Tokens.SCENE_SCRIM_END - Tokens.SCENE_SCRIM_HOLD));
    }

    public void setListener(Listener l) { listener = l; }

    /** is there another screen of the launcher (the bottom one, with the apps) for Select to go to */
    public void setOther(boolean has) { if (has != other) { other = has; hints(); invalidate(); } }

    /** the player's name: its first letter is in the bar's avatar; none (null or blank): the HypnOS glyph instead */
    public void setPlayer(String name) {
        String p = name == null || name.trim().isEmpty() ? "" : name.trim().substring(0, name.trim().offsetByCodePoints(0, 1)).toUpperCase(java.util.Locale.ROOT);
        if (p.equals(player)) return;
        player = p;
        stripTarget(false);
        invalidate();
    }

    /** the rows of the options sheet (Start); none: Start does nothing and the foot does not name it */
    public void setOptions(String[] labels) {
        options = labels == null ? new String[0] : labels;
        if (sheet == OPTIONS) sheetRows();
        hints();
        invalidate();
    }

    /**
     * The tabs: each row that has tiles, in order, then the dock's pinned apps as the last one. With no game at all
     * the first row is kept, empty: its tab is where "No games yet" is said. The shown tab and each tab's focused
     * tile are kept by the tab's name, so a refill (a favourite marked, a game's play time recorded) moves nothing.
     */
    public void setData(List<Row> newRows, List<Tile> newDock) {
        String shown = tab < rows.size() ? rows.get(tab).title : null;
        Tile was = focusedTile();
        rows.clear();
        for (Row r : newRows) if (!r.tiles.isEmpty()) rows.add(r);
        if (rows.isEmpty() && !newRows.isEmpty()) rows.add(newRows.get(0));
        if (!newDock.isEmpty()) {
            Row dock = new Row(Systems.DOCK, false, new ArrayList<>(newDock));
            dock.apps = true;
            rows.add(dock);
        }
        for (Row r : rows) {
            r.labelW = d.width(r.title, Tokens.LABEL_LARGE, d.medium);
            // (each tile's system badge and glyph, worked out here and kept in the tile: never while drawing)
            for (Tile t : r.tiles) d.system(t);
        }
        for (int i = 0; shown != null && i < rows.size(); i++) if (rows.get(i).title.equals(shown)) tab = i;
        tab = Math.max(0, Math.min(tab, rows.size() - 1));
        Row r = row();
        Integer kept = r == null ? null : cols.get(r.title);
        if (kept != null) col = kept;
        if (was != null && r != null && (col >= r.tiles.size() || !same(r.tiles.get(col), was)))
            for (int i = 0; i < r.tiles.size(); i++) if (same(r.tiles.get(i), was)) { col = i; break; }
        tabBefore = -1;
        tabOn.snap(1);
        rowOut = null;
        clampFocus();
        // (the same game under the focus as before: its tile is a new object, but nothing on screen changes)
        Tile now = focusedTile();
        if (was != null && now != null && same(was, now)) {
            if (heroTile == was) heroTile = now;
            if (litTile == was) litTile = now;
            if (loadTile == was) loadTile = now;
        }
        focusChanged(false);
        stripTarget(false);
        if (pageTile != null) {
            // the page's game after a refill (a favourite marked: a new tile, the same game); gone (hidden): closed
            Tile still = null;
            for (int i = 0; r != null && i < r.tiles.size(); i++) if (same(r.tiles.get(i), pageTile)) { still = r.tiles.get(i); break; }
            if (still != null) { pageTile = still; if (page) pageRows(); }
            else if (page) { pageGone = true; closePage(); }
        }
        hints();
        invalidate();
    }

    /** the games folder really used ("SD card/roms"), said on the empty panel */
    public void setFolder(String f) {
        String s = f == null || f.isEmpty() ? "" : "Games folder: " + f;
        if (s.equals(folder)) return;
        folder = s;
        invalidate();
    }

    /** the error chip's ink: the error color darkened to an "on error" (the palette has no such role here) */
    static int errorInk(Tokens t) { return Draw.mix(t.error, 0xFF000000, 0.78f); }

    /**
     * A start failed: the hero's chips give way for ERROR_MS to one chip in the error color saying why in a few words
     * ("No emulator for Dreamcast"); setup: there is a way to set it up, and the action pill reads "Set up" meanwhile
     * (A then asks the listener's setup). Moving the focus takes it away.
     */
    public void failed(String chip, boolean setup) {
        if (chip == null || chip.isEmpty()) return;
        error = chip;
        errorSetup = setup;
        errorIn.snap(0);
        errorIn.to(1);
        removeCallbacks(errorEnd);
        postDelayed(errorEnd, ERROR_MS);
        hints();
        invalidate();
    }

    private void clearError() {
        if (error == null || errorIn.target == 0) return;
        errorIn.to(0);
        errorSetup = false;
        removeCallbacks(errorEnd);
        hints();
        invalidate();
    }

    /** the error chip shows (or is on its way in) */
    private boolean erring() { return error != null && errorIn.target > 0; }

    /** what the action pill says: what A does, or "Set up" after a failed start that can be set up */
    private String actionShown() { return erring() && errorSetup ? "Set up" : action; }

    // ---- the game page -----------------------------------------------------------------------------------------------

    private boolean pageGone;	// (its game was hidden: the cover fades where it is instead of flying back)

    private void openPage() {
        Tile f = focusedTile();
        if (!isGame(f)) return;
        clearError();
        page = true;
        pageGone = false;
        pageTile = f;
        pill = 0;
        pillSel.snap(0);
        pageFacts = listener != null ? listener.page(f) : null;
        pageRows();
        pageIn.to(PAGE_SPAN);
        pageFade.to(1);
        pageRise.snap(1);
        pageRise.to(0);
        hints();
        invalidate();
    }

    private void closePage() {
        if (!page) return;
        page = false;
        pageIn.to(0);
        pageFade.to(0);
        pageRise.to(1);
        hints();
        invalidate();
    }

    /** the game page's facts changed (a value chosen, an answer from hypnos-hwd): its pills again */
    public void setPage(Page p) {
        if (!page) return;
        pageFacts = p;
        pageRows();
        hints();
        invalidate();
    }

    // the page's geometry (dp): the panel above the foot, the cover standing out of its top, the pills along its foot
    private static final float PAGE_PANEL_H = 232, PAGE_PANEL_FOOT = 72, PAGE_COVER_H = 260, PAGE_COVER_OUT = 116,
            PAGE_PILL_H = 48, PAGE_PILL_GAP = 8, PAGE_ALPHA = 0.62f, PAGE_DIM = 0.9f, PAGE_SPAN = 100;

    private float panelB() { return getHeight() - PAGE_PANEL_FOOT * d.dp; }
    private float panelT() { return panelB() - PAGE_PANEL_H * d.dp; }
    private float coverAspect(Tile f) {
        Bitmap b = f == null ? null : f.image;
        return b == null ? 0.75f : Math.max(0.66f, Math.min(1.4f, b.getWidth() / (float) b.getHeight()));
    }
    private float pageTextX() { return (SIDE + 24) * d.dp + PAGE_COVER_H * d.dp * coverAspect(pageTile) + 32 * d.dp; }

    /** the page's words and pills, made when it opens or what it shows changes (never while drawing) */
    private void pageRows() {
        Tile f = pageTile;
        if (f == null) return;
        Page p = pageFacts;
        pillCount = 0;
        pills[pillCount++] = PILL_PLAY;
        pills[pillCount++] = PILL_FAV;
        if (p != null && p.perf != null) pills[pillCount++] = PILL_PERF;
        if (p != null && p.emulator != null) pills[pillCount++] = PILL_EMU;
        pills[pillCount++] = PILL_HIDE;
        float x = 0, dp = d.dp;
        for (int i = 0; i < pillCount; i++) {
            int id = pills[i];
            pillLabel[i] = id == PILL_PLAY ? action : id == PILL_FAV ? (f.favourite ? "Unfavourite" : "Favourite")
                    : id == PILL_PERF ? "Performance · " + p.perf : id == PILL_EMU ? "Emulator · " + p.emulator : "Hide";
            pillW[i] = d.width(pillLabel[i], Tokens.TITLE_MEDIUM, d.medium) + 48 * dp + (id == PILL_FAV ? 26 * dp : 0);
            pillX[i] = x;
            x += pillW[i] + PAGE_PILL_GAP * dp;
        }
        pill = Math.max(0, Math.min(pill, pillCount - 1));
        // the name: one line in the display size, or two of the headline size
        float avail = getWidth() - (SIDE + 24) * dp - pageTextX();
        d.text.setTypeface(d.medium);
        d.text.setTextSize(Tokens.DISPLAY_SMALL * d.sp);
        String s = f.title == null ? "" : f.title;
        if (d.text.measureText(s) <= avail) { pageName[0] = s; pageName[1] = null; pageNameSize = Tokens.DISPLAY_SMALL; }
        else {
            pageNameSize = Tokens.HEADLINE_SMALL;
            d.text.setTextSize(pageNameSize * d.sp);
            d.split(s, avail, pageName);
        }
        String last = p == null || p.last == null ? "" : p.last;
        pageFacts1 = f.meta == null ? last : last.isEmpty() ? f.meta : f.meta + "  ·  " + last;
    }

    /** what A does on the chosen pill (the foot) */
    private String pillWord() {
        int id = pillCount == 0 ? PILL_PLAY : pills[pill];
        return id == PILL_PLAY ? action : id == PILL_FAV ? pillLabel[pill] : id == PILL_PERF ? "Performance" : id == PILL_EMU ? "Emulator" : "Hide";
    }

    private void pillMove(int to) {
        pill = to;
        pillSel.to(to);
        hints();
        invalidate();
    }

    private void pagePress() {
        Tile t = pageTile;
        if (t == null || pillCount == 0) return;
        int id = pills[pill];
        if (id == PILL_PLAY) { closePage(); open(); }
        else if (id == PILL_FAV) { if (listener != null) listener.favourite(t); if (page) { pageRows(); hints(); } }
        else if (id == PILL_HIDE) { pageGone = true; closePage(); if (listener != null) listener.pageAction(t, PILL_HIDE); }
        else if (listener != null) listener.pageAction(t, id);
        invalidate();
    }

    private static boolean same(Tile a, Tile b) {
        return a.title != null && a.title.equals(b.title) && (a.subtitle == null ? b.subtitle == null : a.subtitle.equals(b.subtitle));
    }

    /**
     * The scene's picture: the focused game's screenshot, decoded by the activity once the focus has rested (null:
     * it has none; its cover is then stretched over the scene instead, which costs no memory). It fades in over
     * the one before. The view owns the screenshots it is given and recycles each once it is out: at most two at a
     * time, each no larger than the view's width by BACKDROP_H dp.
     */
    public void setBackdrop(Bitmap b) {
        boolean own = b != null, soft = false;
        Row r = row();
        if (b == null && heroTile != null && heroTile.image != null && r != null && !r.apps) { b = heroTile.image; soft = true; }
        if (b == backNow) return;
        if (backPrev != null && ownPrev) backPrev.recycle();
        backPrev = backNow; ownPrev = ownNow; softPrev = softNow;
        backNow = b; ownNow = own; softNow = soft;
        backIn.snap(0);
        backIn.to(1);
        invalidate();
    }

    /**
     * The entrance (the first appearance after the process starts): drawn black until enterPlay(), which the activity
     * calls once the boot animation is gone (or at once when there was none).
     */
    public void enterWait() { in.await(); invalidate(); }

    /** the scene out of black (effects), the hero (its words rising), the tiles one by one, then the bar and the hints */
    public void enterPlay() { in.play(ENTER_CHROME + ENTER_SETTLE); invalidate(); }

    /** the tile just opened is starting: the loading indicator morphs on it until loaded() */
    public void launching(Tile t) {
        loadTile = t;
        loadStart = 0;	// (the next frame's time)
        loadIn.to(1);
        loadPop.snap(0.5f);
        loadPop.to(1);
        invalidate();
    }

    /** what was starting is up (animate false: the launcher is hidden, gone at once) or failed (it fades out) */
    public void loaded(boolean animate) {
        if (loadTile == null) return;
        loadIn.to(0);
        loadPop.to(0.5f);
        if (!animate) { loadIn.snap(0); loadPop.snap(0.5f); loadTile = null; }
        invalidate();
    }

    /** day: the short date beside the clock ("Mon, Dec 7"; empty: none); date: the long one, in the options sheet */
    public void setStatus(String time, String day, String date, int battery, boolean charging, int wifi) {
        this.time = time; this.day = day == null ? "" : day; this.date = date; this.battery = battery; this.charging = charging; this.wifi = wifi;
        pct = battery >= 0 ? battery + "%" : "";
        stripTarget(false);
        invalidate();
    }

    // ---- geometry (dp, on the 8dp grid) ----------------------------------------------------------------------------
    /**
     * The most a screenshot for the scene is decoded to, in dp of height (the view's width at most across): half
     * the panel's height, 2 bytes a pixel, so one is about 1 MB on the Thor (two while they crossfade). It is drawn
     * over the whole screen under scrims, where a soft picture is what is wanted.
     */
    public static final float BACKDROP_H = 270;
    /** the size the dock's icons are made at (dp): the focused icon's */
    public static final float DOCK_ICON = Tokens.APP_TILE_FOCUSED;
    // the entrance (s): when each group's springs are released, how far things rise (dp), and how long the last
    // springs take to settle (the effects and standard spatial springs are within a hundredth of a pixel by then)
    private static final float ENTER_HERO = 0.06f, ENTER_ROWS = 0.14f, ENTER_CARD_STEP = 0.04f, ENTER_CHROME = 0.42f,
            ENTER_SETTLE = 0.45f, ENTER_HERO_RISE = 16, ENTER_ROW_RISE = 32, ENTER_CHROME_RISE = 8;
    private static final int ENTER_CARDS = 8;	// (tiles after the eighth come in with it)
    // the bar's centre line and its tabs; the hero's system line, name and action row; the row's base line above the
    // foot; the gaps between tiles (wider beside the focused one); the hint bar; the sheet
    private static final float SIDE = 48, BAR_CY = 36, TAB_TOP = 16, TAB_H = 40, TAB_GAP = 8, BADGE_TOP = 124, SYS_BASE = 139,
            TITLE_BASE = 206, ACTION_TOP = 226, ACTION_H = 40, CHIP_H = 32, ROW_FOOT = 56, GAP = 16, GAP_FOCUS = 12,
            HINT_H = 40, SHEET_W = 380, SHEET_ROW = 48;

    private Row row() { return tab < rows.size() ? rows.get(tab) : null; }
    private float small(Row r) { return (r.apps ? Tokens.APP_TILE : Tokens.TILE) * d.dp; }
    private float big(Row r) { return (r.apps ? Tokens.APP_TILE_FOCUSED : Tokens.TILE_FOCUSED) * d.dp; }
    private float rowBase() { return getHeight() - ROW_FOOT * d.dp; }

    /**
     * A row's tiles all have one proportion: a system's take its covers' (the first cover that has come: between
     * 3:4 and square), a tab of several systems' games and the dock's icons are square.
     */
    private float aspect(Row r) {
        if (r.apps || r.big) return 1f;
        if (r.aspect == 0) {
            for (int i = 0; i < r.tiles.size() && i < 8; i++) {
                Bitmap b = r.tiles.get(i).image;
                if (b == null) continue;
                r.aspect = Math.max(0.72f, Math.min(1f, b.getWidth() / (float) b.getHeight()));
                break;
            }
        }
        return r.aspect != 0 ? r.aspect : 0.75f;
    }

    /** from one tile's left edge to the next one's, at rest */
    private float step(Row r) { return small(r) * aspect(r) + GAP * d.dp; }

    /**
     * How far the row is scrolled with the focus at p: the focused tile is the third from the left once the row is
     * longer than the screen, until the row's end comes into view.
     */
    private float scroll(Row r, float p) {
        float st = step(r), view = getWidth() - 2 * SIDE * d.dp;
        float total = r.tiles.size() * st - GAP * d.dp + (big(r) - small(r)) * aspect(r) + 2 * GAP_FOCUS * d.dp;
        return Math.max(0f, Math.min(Math.max(0f, total - view), (p - 2) * st));
    }

    private void clampFocus() {
        tab = Math.max(0, Math.min(tab, rows.size() - 1));
        Row r = row();
        col = Math.max(0, Math.min(col, (r == null ? 0 : r.tiles.size()) - 1));
    }

    public Tile focusedTile() {
        Row r = row();
        return r != null && col >= 0 && col < r.tiles.size() ? r.tiles.get(col) : null;
    }

    private boolean isGame(Tile t) { Row r = row(); return t != null && r != null && !r.apps; }

    /** focus moved: its place along the row and the tile's growth on their springs, the hero's words, the foot */
    private void focusChanged(boolean animate) {
        clampFocus();
        Row r = row();
        if (animate) pos.to(col); else pos.snap(col);
        Tile now = focusedTile();
        if (now != litTile) {
            // the newly focused tile pops, from the size its place in the row has at this moment
            if (animate) { grow.snap(Math.max(0f, 1f - Math.abs(pos.value - col))); grow.to(1); } else grow.snap(1);
            press.snap(0);
            litTile = now;
        }
        ringAlpha.to(touchHid ? 0 : 1);
        if (r != null) cols.put(r.title, col);
        int count = r == null ? 0 : r.tiles.size();
        place = now == null || count < 2 ? "" : (col + 1) + " / " + count;
        // (a long row in A to Z order: its letter too, where up and down jump from)
        if (now != null && lettered(r)) place = letter(now) + "  \u00b7  " + place;
        action = r == null ? "" : r.apps ? "Open" : Systems.RECENTS.equals(r.title) ? "Resume" : "Play";
        if (now != heroTile) {
            clearError();	// (the error was about the game the focus left)
            // the hero: its words fade in and rise again (the name before fades out), and the scene's colour goes
            // from the one it shows to the new picture's
            heroPrev = animate && heroIn.value > 0.5f ? heroTile : null;
            heroTile = now;
            tintFrom = Draw.mix(tintFrom, tintTo, tint.value);
            tintTo = now == null ? d.t.surface : Draw.tint(d.t.surface, now.average != 0 ? now.average : d.container(now));
            tint.snap(0);
            tint.to(1);
            heroIn.snap(animate ? 0 : 1);
            heroIn.to(1);
            heroRise.snap(animate ? 1 : 0);
            heroRise.to(0);
        }
        if (now != null && getWidth() > 0) heroLayout(now);
        hints();
        if (listener != null && now != null) listener.focused(now);
        showing();
        invalidate();
    }

    /** the tiles of the shown row in view around the focus, and a screen's width more on each side, told to the listener */
    private void showing() {
        Row r = row();
        if (listener == null || r == null || r.tiles.isEmpty() || getWidth() == 0) return;
        int per = (int) Math.ceil(getWidth() / step(r));
        listener.showing(r, Math.max(0, col - 2 * per), Math.min(r.tiles.size() - 1, col + 2 * per));
    }

    /**
     * The hero's name for a tile (kept in the tile): in the largest display size it fits in on one line, or, too
     * long for the smallest, on two lines of the headline size, the second cut.
     */
    private void heroLayout(Tile f) {
        float avail = getWidth() * Tokens.SCENE_TEXT - SIDE * d.dp;
        if (f.heroFor == avail && f.hero != null) return;
        String s = f.title == null ? "" : f.title;
        f.heroFor = avail;
        f.hero2 = null;
        d.text.setTypeface(d.medium);
        for (float size : HERO_SIZES) {
            d.text.setTextSize(size * d.sp);
            if (d.text.measureText(s) > avail) continue;
            f.hero = s;
            f.heroSize = size;
            return;
        }
        f.heroSize = Tokens.HEADLINE_LARGE;
        d.text.setTextSize(f.heroSize * d.sp);
        d.split(s, avail, two);
        f.hero = two[0];
        f.hero2 = two[1];
    }

    private final String[] two = new String[2];
    private static final float[] HERO_SIZES = { Tokens.DISPLAY_LARGE, Tokens.DISPLAY_MEDIUM, Tokens.DISPLAY_SMALL };

    /** what the buttons do where the focus is, for the foot (and for the checks) */
    private void hints() {
        hintCount = 0;
        pageHint = letterHint = false;
        Tile f = focusedTile();
        if (sheet != NONE) { hint("A", "Select"); hint("B", "Back"); return; }
        if (page) { hint("A", pillWord()); hint("Y", pageTile != null && pageTile.favourite ? "Unfavourite" : "Favourite"); hint("B", "Back"); return; }
        Row er = row();
        if (f == null && er != null && er.tiles.isEmpty()) hint("A", "Rescan");
        if (f != null) hint("A", actionShown());
        if (isGame(f)) { hint("X", "Details"); hint("Y", f.favourite ? "Unfavourite" : "Favourite"); }
        if (options.length > 0) hint("START", "Options");
        // a row longer than the screen: L2 and R2 page through it, and (A to Z) up and down jump a letter, when the
        // foot has room for them between what is at its left and at its right
        Row r = row();
        if (r == null || getWidth() == 0 || r.tiles.size() <= perScreen(r)) return;
        float dp = d.dp, gap = 28 * dp, room = getWidth() - 2 * SIDE * dp;
        for (int i = 0; i < hintCount; i++) room -= d.hintWidth(hintButton[i], hintWord[i]) + gap;
        if (other) room -= d.hintWidth("SELECT", "Apps") + gap;
        if (rows.size() > 1) room -= d.hintWidth("L1", "") + 6 * dp + d.hintWidth("R1", "System") + gap;
        float page = d.hintWidth("L2", "") + 6 * dp + d.hintWidth("R2", "Page") + gap, letters = d.updownWidth("Letter") + gap;
        pageHint = room >= page;
        letterHint = pageHint && lettered(r) && room >= page + letters;
    }

    private boolean pageHint, letterHint;

    /** how many tiles at rest a screen holds (a page: what L2 and R2 move by) */
    private int perScreen(Row r) {
        return Math.max(1, (int) ((getWidth() - 2 * SIDE * d.dp) / step(r)));
    }

    /**
     * a system's row of more than two screens: in A to Z order (Library sorts it), so up and down jump by letter and
     * the place chip names the letter (a shorter row is quicker to page through)
     */
    private boolean lettered(Row r) { return r != null && !r.apps && !r.big && getWidth() > 0 && r.tiles.size() > 2 * perScreen(r); }

    /** a tile's letter for the jump: its initial, or "#" for a name that starts with a digit or a sign */
    private static String letter(Tile t) { return Character.isLetter(t.initial.charAt(0)) ? t.initial : "#"; }

    /** the first tile of the next letter (dir 1); dir -1: the first of its own letter, or of the one before if there already */
    private static int letterJump(Row r, int from, int dir) {
        List<Tile> l = r.tiles;
        String at = letter(l.get(from));
        if (dir > 0) {
            for (int k = from + 1; k < l.size(); k++) if (!letter(l.get(k)).equals(at)) return k;
            return l.size() - 1;
        }
        int k = from;
        while (k > 0 && letter(l.get(k - 1)).equals(at)) k--;
        if (k < from || k == 0) return k;
        String prev = letter(l.get(k - 1));
        while (k > 0 && letter(l.get(k - 1)).equals(prev)) k--;
        return k;
    }

    /** the tiles a held left or right moves by: one, then two after about half a second of repeats, then four */
    private static int stride(KeyEvent e) {
        int n = e == null ? 0 : e.getRepeatCount();
        return n >= 24 ? 4 : n >= 8 ? 2 : 1;
    }

    /** the focus to tile to of the shown row (clamped), on the row's springs; false: it was there already */
    private boolean moveTo(int to) {
        Row r = row();
        if (r == null || r.tiles.isEmpty()) return false;
        to = Math.max(0, Math.min(r.tiles.size() - 1, to));
        if (to == col) return false;
        col = to;
        focusChanged(true);
        return true;
    }

    private void hint(String button, String word) { hintButton[hintCount] = button; hintWord[hintCount++] = word; }

    // ---- the tabs --------------------------------------------------------------------------------------------------

    /** a tab's pill, opened to its name */
    private float tabFull(Row r) { return (14 + 22 + 8 + 18) * d.dp + r.labelW; }

    private float statusW() {
        float dp = d.dp;
        return (16 + 14 + 22 + 12 + 26 + 8 + 16) * dp + dayW() + d.width(time, Tokens.TITLE_MEDIUM, d.medium) + d.width(pct, Tokens.LABEL_LARGE, d.medium);
    }

    /** the short date before the clock, and its gap (0: none) */
    private float dayW() { return day.isEmpty() ? 0f : d.width(day, Tokens.LABEL_LARGE, d.medium) + 10 * d.dp; }

    /** where the strip of tabs starts, and how wide it may be (to the status, less R1's place) */
    private float stripLeft() { return (SIDE + 48) * d.dp + (rows.size() > 1 ? d.width("L1", Tokens.LABEL_MEDIUM, d.medium) + 24 * d.dp : 0); }
    private float stripAvail() {
        float r1 = rows.size() > 1 ? d.width("R1", Tokens.LABEL_MEDIUM, d.medium) + 24 * d.dp : 0;
        return getWidth() - (SIDE + 52 + 16) * d.dp - statusW() - r1 - stripLeft();
    }

    /** the strip scrolled so the shown tab, and a neighbour each side, are in it */
    private void stripTarget(boolean animate) {
        Row r = row();
        if (r == null || getWidth() == 0) return;
        float dp = d.dp, one = (TAB_H + TAB_GAP) * dp, avail = stripAvail(), left = tab * one, w = tabFull(r);
        float content = (rows.size() - 1) * one + w, want = strip.target;
        if (left - one < want) want = left - one;
        if (left + w + one - avail > want) want = left + w + one - avail;
        want = Math.max(0f, Math.min(Math.max(0f, content - avail), want));
        if (animate) strip.to(want); else strip.snap(want);
    }

    /** another tab (dir: the side its row comes in from, 1 the right): its pill opens, its row slides in, the hero changes */
    private void setTab(int to, int dir) {
        if (to == tab || to < 0 || to >= rows.size()) return;
        rowOut = row();
        rowOutPos = pos.value;
        tabBefore = tab;
        tab = to;
        tabOn.snap(0);
        tabOn.to(1);
        rowIn.snap(0);
        rowIn.to(1);
        rowSlide.snap(dir);
        rowSlide.to(0);
        Integer kept = cols.get(rows.get(to).title);
        col = kept == null ? 0 : kept;
        clampFocus();
        pos.snap(col);
        litTile = null;
        focusChanged(true);
        grow.snap(0.7f);	// (the row comes in with its focused tile still growing)
        grow.to(1);
        stripTarget(true);
    }

    // ---- the sheet -------------------------------------------------------------------------------------------------

    private void openSheet(int kind) {
        Tile f = focusedTile();
        if (kind == OPTIONS && options.length == 0) return;
        sheet = sheetShown = kind;
        sheetSel = 0;
        sheetRows();
        sheetSelY.snap(0);
        sheetIn.to(1);
        sheetSlide.to(1);
        hints();
        invalidate();
    }

    private void closeSheet() {
        if (sheet == NONE) return;
        sheet = NONE;
        sheetIn.to(0);
        sheetSlide.to(0);
        hints();
        invalidate();
    }

    /** the sheet's rows and words, made when it opens or what it shows changes (never while drawing) */
    private void sheetRows() {
        sheetCount = Math.min(options.length, sheetRows.length);
        System.arraycopy(options, 0, sheetRows, 0, sheetCount);
        sheetSel = Math.max(0, Math.min(sheetSel, sheetCount - 1));
    }

    private void sheetPress() {
        if (sheet == OPTIONS && (listener == null || !listener.option(sheetSel))) closeSheet();
        invalidate();
    }

    private float sheetRowsTop() { return 108 * d.dp; }

    // ---- input -------------------------------------------------------------------------------------------------
    /** Start and the menu key (no constant for them in every SDK the sources build against) */
    private static final int KEY_START = 108, KEY_MENU = 82, KEY_L2 = 104, KEY_R2 = 105;

    @Override
    public boolean onKeyDown(int code, KeyEvent e) {
        // (a key: the ring a touch hid comes back)
        if (touchHid) { touchHid = false; ringAlpha.to(1); invalidate(); }
        if (page) {
            switch (code) {
                case KeyEvent.KEYCODE_DPAD_LEFT: if (pill > 0) pillMove(pill - 1); return true;
                case KeyEvent.KEYCODE_DPAD_RIGHT: if (pill < pillCount - 1) pillMove(pill + 1); return true;
                case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_ENTER: case KeyEvent.KEYCODE_DPAD_CENTER: pagePress(); return true;
                case KeyEvent.KEYCODE_BUTTON_Y:
                    if (listener != null && pageTile != null) { listener.favourite(pageTile); if (page) { pageRows(); hints(); } invalidate(); }
                    return true;
                case KeyEvent.KEYCODE_BUTTON_B: case KeyEvent.KEYCODE_BACK: case KeyEvent.KEYCODE_ESCAPE: case KeyEvent.KEYCODE_BUTTON_X:
                    closePage();
                    return true;
                case KeyEvent.KEYCODE_DPAD_UP: case KeyEvent.KEYCODE_DPAD_DOWN: case KeyEvent.KEYCODE_BUTTON_L1: case KeyEvent.KEYCODE_BUTTON_R1:
                case KeyEvent.KEYCODE_PAGE_UP: case KeyEvent.KEYCODE_PAGE_DOWN: case KEY_L2: case KEY_R2: case KEY_START: case KEY_MENU:
                    return true;
            }
            return super.onKeyDown(code, e);
        }
        if (sheet != NONE) {
            switch (code) {
                case KeyEvent.KEYCODE_DPAD_UP: if (sheetSel > 0) sheetMove(sheetSel - 1); return true;
                case KeyEvent.KEYCODE_DPAD_DOWN: if (sheetSel < sheetCount - 1) sheetMove(sheetSel + 1); return true;
                case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_ENTER: case KeyEvent.KEYCODE_DPAD_CENTER: sheetPress(); return true;
                case KeyEvent.KEYCODE_BUTTON_Y: return true;
                case KeyEvent.KEYCODE_BUTTON_B: case KeyEvent.KEYCODE_BACK: case KeyEvent.KEYCODE_ESCAPE: case KeyEvent.KEYCODE_BUTTON_X:
                case KEY_START: case KEY_MENU:
                    closeSheet();
                    return true;
                case KeyEvent.KEYCODE_DPAD_LEFT: case KeyEvent.KEYCODE_DPAD_RIGHT: case KeyEvent.KEYCODE_BUTTON_L1: case KeyEvent.KEYCODE_BUTTON_R1:
                case KeyEvent.KEYCODE_PAGE_UP: case KeyEvent.KEYCODE_PAGE_DOWN: case KEY_L2: case KEY_R2:
                    return true;
            }
            return super.onKeyDown(code, e);
        }
        int n = rows.size();
        Row r = row();
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_LEFT: moveTo(col - stride(e)); return true;
            case KeyEvent.KEYCODE_DPAD_RIGHT: moveTo(col + stride(e)); return true;
            // L2 and R2: a screen of tiles back or on (a system of hundreds of games is one long row)
            case KEY_L2: if (r != null) moveTo(col - perScreen(r)); return true;
            case KEY_R2: if (r != null) moveTo(col + perScreen(r)); return true;
            // up and down: in a long A to Z row, the letter before and the next one; elsewhere nowhere to go (one
            // row), and they must not leave the view
            case KeyEvent.KEYCODE_DPAD_UP: case KeyEvent.KEYCODE_DPAD_DOWN:
                if (lettered(r) && col >= 0 && col < r.tiles.size()) moveTo(letterJump(r, col, code == KeyEvent.KEYCODE_DPAD_DOWN ? 1 : -1));
                return true;
            case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_ENTER: case KeyEvent.KEYCODE_DPAD_CENTER: open(); return true;
            // L1 and R1: the tab before and the next one, round from the last to the first
            case KeyEvent.KEYCODE_BUTTON_L1: case KeyEvent.KEYCODE_PAGE_UP: if (n > 1) setTab((tab + n - 1) % n, -1); return true;
            case KeyEvent.KEYCODE_BUTTON_R1: case KeyEvent.KEYCODE_PAGE_DOWN: if (n > 1) setTab((tab + 1) % n, 1); return true;
            case KeyEvent.KEYCODE_BUTTON_X: openPage(); return true;
            case KeyEvent.KEYCODE_BUTTON_Y: favourite(); return true;
            case KEY_START: case KEY_MENU: openSheet(OPTIONS); return true;
        }
        return super.onKeyDown(code, e);
    }

    private void sheetMove(int to) {
        sheetSel = to;
        sheetSelY.to(to);
        invalidate();
    }

    private void open() {
        Tile t = focusedTile();
        Row r = row();
        if (t == null && r != null && r.tiles.isEmpty()) {
            // no games yet: A is the empty panel's Rescan (its pill squeezes)
            squeeze();
            if (listener != null) listener.rescan();
            return;
        }
        if (t == null || r == null) return;
        squeeze();
        if (erring() && errorSetup) {
            // after a failed start that can be set up: A is "Set up"
            clearError();
            if (listener != null) listener.setup();
            return;
        }
        if (listener != null) listener.open(t, r.apps ? -1 : tab);
    }

    private void favourite() {
        Tile t = focusedTile();
        if (!isGame(t) || listener == null) return;
        listener.favourite(t);
        hints();
        invalidate();
    }

    /** the focused item squeezes (press goes to 1; onDraw sends it back to 0 once it is nearly there) */
    private void squeeze() {
        press.to(1);
        invalidate();
    }

    private float downX, downY;

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        float dp = d.dp;
        if (e.getActionMasked() == MotionEvent.ACTION_DOWN) { downX = e.getX(); downY = e.getY(); return true; }
        if (e.getActionMasked() != MotionEvent.ACTION_UP) return true;
        float x = e.getX(), y = e.getY(), dx = x - downX, dy = y - downY;
        // touch: no focus ring until a key comes (kept hidden through reloads and refills: focusChanged asks touchHid)
        touchHid = true;
        ringAlpha.to(0);
        if (page) {
            // the page: a pill, or above the panel (the picture) to go back
            float pl = 0, pt = panelB() - (24 + PAGE_PILL_H) * dp;
            if (y >= pt && y <= pt + PAGE_PILL_H * dp) {
                for (int i = 0; i < pillCount; i++)
                    if (x >= (SIDE + 24) * dp + pillX[i] && x <= (SIDE + 24) * dp + pillX[i] + pillW[i]) { pillMove(i); pagePress(); break; }
            } else if (y < panelT() - PAGE_COVER_OUT * dp || x < pl - 2 * getWidth()) closePage();
            return true;
        }
        if (sheet != NONE) {
            // the sheet: a row of it, or anywhere beside it to close it
            float l = getWidth() - (SHEET_W + 16) * dp, top = sheetRowsTop();
            int i = (int) Math.floor((y - top) / (SHEET_ROW * dp));
            if (x >= l && i >= 0 && i < sheetCount) { sheetMove(i); sheetPress(); }
            else if (x < l) closeSheet();
            return true;
        }
        Row r = row();
        if (Math.abs(dx) > 16 * dp && Math.abs(dx) > Math.abs(dy)) {
            // a swipe: along the row it moves the focus by the tiles it crossed; above the row, to the next tab
            int n = rows.size();
            if (r != null && downY > rowBase() - big(r) - 16 * dp) {
                int by = Math.round(-dx / step(r));
                col = Math.max(0, Math.min(r.tiles.size() - 1, col + (by != 0 ? by : dx < 0 ? 1 : -1)));
                focusChanged(true);
            } else if (n > 1) setTab(dx < 0 ? (tab + 1) % n : (tab + n - 1) % n, dx < 0 ? 1 : -1);
            return true;
        }
        if (y >= TAB_TOP * dp && y <= (TAB_TOP + TAB_H) * dp) {
            // a tab of the strip
            float tx = stripLeft() - strip.value;
            for (int i = 0; i < rows.size(); i++) {
                float w = i == tab ? tabFull(rows.get(i)) : TAB_H * dp;
                if (x >= tx && x < tx + w + TAB_GAP * dp) { setTab(i, i > tab ? 1 : -1); break; }
                tx += w + TAB_GAP * dp;
            }
            return true;
        }
        if (r != null && r.tiles.isEmpty() && x >= rescanL && x <= rescanR && y >= rescanT && y <= rescanB) {
            open();	// (the empty panel's Rescan)
            return true;
        }
        if (y >= ACTION_TOP * dp && y <= (ACTION_TOP + ACTION_H) * dp && x >= SIDE * dp && x <= actionRight) {
            open();	// (the hero's action pill: what A does)
            return true;
        }
        if (r == null || y > rowBase() || y < rowBase() - big(r)) return true;
        // a tile: the focus goes to it, and it opens (the row as it is laid out now)
        float p = pos.value, ar = aspect(r), sm = small(r), bg = big(r), i0 = (float) Math.floor(p), f = p - i0;
        float tx = SIDE * dp - scroll(r, p);
        for (int k = 0; k < r.tiles.size() && tx < getWidth(); k++) {
            float g = k == i0 ? 1 - f : k == i0 + 1 ? f : 0f, gn = k + 1 == i0 ? 1 - f : k == i0 ? f : 0f;
            float w = (sm + (bg - sm) * g) * ar;
            if (x >= tx && x <= tx + w) {
                col = k;
                focusChanged(true);
                open();
                break;
            }
            tx += w + (GAP + GAP_FOCUS * (g + gn)) * dp;
        }
        return true;
    }

    // ---- what the checks ask (tests/preview) -------------------------------------------------------------------------
    int tab() { return tab; }
    int tabCount() { return rows.size(); }
    String tabTitle(int i) { return rows.get(i).title; }
    int column() { return col; }
    boolean sheetOpen() { return sheet != NONE; }
    boolean pageOpen() { return page; }
    /** the game the page is open on, or null */
    Tile pageTile() { return page ? pageTile : null; }
    /** the page's pills as "Play, Favourite, Performance · Balanced, Hide", and the chosen one */
    String pillLine() {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < pillCount; i++) b.append(i > 0 ? ", " : "").append(pillLabel[i]);
        return b.toString();
    }
    int pill() { return pill; }
    /** the error chip's words while it shows, else null; and what the action pill says */
    String errorShown() { return erring() ? error : null; }
    String actionLine() { return actionShown(); }
    /** the page's cover as last drawn: its height (px) */
    float drawnPageCover;
    /** the ring is shown (or on its way in), not hidden by a touch */
    boolean ringShown() { return ringAlpha.target > 0; }
    String player() { return player; }
    String place() { return place; }
    /** the heights of the focused tile and of a tile at rest, as last drawn (px) */
    float drawnFocused, drawnRest;
    /** the tabs the strip drew last, and the pills among them that were open to their names */
    int drawnTabs, drawnOpenTabs;
    /** the foot's words, as "A Resume, X Details, ..., L1 R1 System" */
    String hintLine() {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < hintCount; i++) b.append(i > 0 ? ", " : "").append(hintButton[i]).append(' ').append(hintWord[i]);
        if (letterHint) b.append(b.length() > 0 ? ", " : "").append("UP DOWN Letter");
        if (pageHint) b.append(b.length() > 0 ? ", " : "").append("L2 R2 Page");
        if (!overlay() && other) b.append(b.length() > 0 ? ", " : "").append("SELECT Apps");
        if (!overlay() && rows.size() > 1) b.append(b.length() > 0 ? ", " : "").append("L1 R1 System");
        return b.toString();
    }

    /** a sheet or the game page is over the row: the foot names only their buttons */
    private boolean overlay() { return sheet != NONE || page; }

    // ---- drawing -----------------------------------------------------------------------------------------------
    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) { focusChanged(false); stripTarget(false); if (page) pageRows(); }

    private float loadT;	// (seconds the loading indicator has been showing, for this frame)

    /** the focused item's scale for a press: 1, down to Tokens.PRESS_SCALE at the squeeze's bottom */
    private float pressScale() { return 1f - (1f - Tokens.PRESS_SCALE) * press.value; }

    /** the entrance: when tile k's springs are released (s): one after another from the first in view */
    private float cardDelay(Row r, float sc, int k) {
        int first = (int) (sc / step(r));
        return ENTER_ROWS + ENTER_CARD_STEP * Math.min(Math.max(0, k - first), ENTER_CARDS);
    }

    @Override
    protected void onDraw(Canvas c) {
        long now = SystemClock.elapsedRealtimeNanos();
        if (in.waiting()) {
            // the entrance waits for the boot animation to be gone: black, as it ended, and no frame asked for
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
        moving |= pos.step(dt) | grow.step(dt) | ringAlpha.step(dt) | tabOn.step(dt) | strip.step(dt) | rowIn.step(dt)
                | rowSlide.step(dt) | heroIn.step(dt) | heroRise.step(dt) | tint.step(dt) | backIn.step(dt) | loadIn.step(dt)
                | loadPop.step(dt) | sheetIn.step(dt) | sheetSlide.step(dt) | sheetSelY.step(dt) | pageIn.step(dt)
                | pageFade.step(dt) | pageRise.step(dt) | pillSel.step(dt) | errorIn.step(dt);
        if (error != null && errorIn.target == 0 && !errorIn.moving()) error = null;
        if (!page && pageTile != null && !pageIn.moving() && !pageFade.moving()) { pageTile = null; pageGone = false; }
        if (loadTile != null) {
            // the loading indicator: a function of the time since it came (it moves for as long as it shows)
            if (loadStart == 0) loadStart = now;
            loadT = Spring.durationScale <= 0f ? 0f : (now - loadStart) / 1e9f / Spring.durationScale;
            if (now - loadStart > LOAD_TIMEOUT_MS * 1_000_000L && loadIn.target > 0) loaded(true);
            if (loadIn.target == 0 && !loadIn.moving()) loadTile = null;
            else if (Spring.durationScale > 0f) moving = true;
        }

        Tokens t = d.t;
        float W = getWidth(), H = getHeight(), dp = d.dp;
        // the scene: the focused picture's colour, the picture over it (the one before fading out under it), then
        // the scrims: the surface under the hero's words, under the bar, and rising to solid under the row
        c.drawColor(t.surface);
        int glow = Draw.mix(tintFrom, tintTo, tint.value);
        if (glow != t.surface) {
            d.fill.setColor(glow);
            c.drawRect(0, 0, W, H, d.fill);
        }
        float v = backIn.value;
        if (backPrev != null) d.picture(c, backPrev, 0, 0, W, H, (1 - v) * (softPrev ? Tokens.SCENE_SOFT_ALPHA : Tokens.SCENE_ALPHA), 0f);
        if (backNow != null) d.picture(c, backNow, 0, 0, W, H, v * (softNow ? Tokens.SCENE_SOFT_ALPHA : Tokens.SCENE_ALPHA), 0f);
        if (backPrev != null && !backIn.moving()) {
            if (ownPrev) backPrev.recycle();
            backPrev = null;
        }
        d.unit(c, scrimLeft, 0, 0, W, H);
        d.unit(c, scrimTop, 0, 0, W, 96 * dp);
        d.unit(c, scrimFoot, 0, H * 0.5f, W, H - HINT_H * dp);
        d.fill.setColor(t.surface);
        c.drawRect(0, H - HINT_H * dp, W, H, d.fill);
        if (in.playing()) {
            // the entrance: the scene comes out of black first (the slow effects spring), the rest over it
            d.fill.setColor(Draw.withAlpha(0xFF000000, 1f - in.background()));
            c.drawRect(0, 0, W, H, d.fill);
        }

        // the row: the one shown, fading and sliding in after a change of tab, over the one before fading out
        // (twice as fast: they barely overlap)
        Row r = row();
        float a = rowIn.value;
        if (rowOut != null && a < 0.5f) drawRow(c, rowOut, rowOutPos, 1f - 2f * a, 0f, false);
        else rowOut = null;
        if (r != null && !r.tiles.isEmpty()) drawRow(c, r, pos.value, a, rowSlide.value * 48 * dp, true);
        d.fade = 1f;

        if (r == null || r.tiles.isEmpty()) {
            d.fade = in.alpha(ENTER_ROWS);
            drawEmpty(c);
            d.fade = 1f;
        }
        drawHero(c);
        drawPage(c);
        drawBar(c);
        drawFoot(c);
        drawSheet(c);

        if (moving) postInvalidateOnAnimation();
        else lastFrame = 0;
    }

    /**
     * A tab's row with the focus at p along it: tile k's share of the focus is 1 at p == k and none a tile away, so
     * between two tiles one shrinks as the other grows and the row keeps its length. The tiles at rest first, then
     * the two the focus is between, then the focused one over them (it grows on its own spring, and may overlap).
     */
    private void drawRow(Canvas c, Row r, float p, float alpha, float slide, boolean current) {
        int n = r.tiles.size();
        float dp = d.dp, W = getWidth(), ar = aspect(r), sm = small(r), bg = big(r), st = sm * ar + GAP * dp;
        float i0f = (float) Math.floor(p), f = p - i0f, sc = scroll(r, p);
        int i0 = (int) i0f, k0 = Math.max(0, Math.min(i0 - 1, (int) (sc / st) - 1)), focus = current ? col : -1;
        float x = SIDE * dp - sc + slide + k0 * st;
        int ka = -1, kb = -1, kf = -1;
        float xa = 0, xb = 0, xf = 0, ga = 0, gb = 0;
        for (int k = k0; k < n && x < W; k++) {
            float g = k == i0 ? 1 - f : k == i0 + 1 ? f : 0f, gn = k + 1 == i0 ? 1 - f : k == i0 ? f : 0f;
            float h = sm + (bg - sm) * g, w = h * ar;
            if (k == focus) { kf = k; xf = x + w / 2; }
            else if (g > 0f) {
                if (ka < 0) { ka = k; xa = x; ga = g; } else { kb = k; xb = x; gb = g; }
            } else if (x + w > 0) {
                drawTile(c, r, k, x, rowBase() - h, x + w, rowBase(), 0f, alpha, sc, false);
                drawnRest = h;
            }
            x += w + (GAP + GAP_FOCUS * (g + gn)) * dp;
        }
        if (ka >= 0 && kb >= 0 && ga > gb) {
            float h = sm + (bg - sm) * gb;
            drawTile(c, r, kb, xb, rowBase() - h, xb + h * ar, rowBase(), gb, alpha, sc, false);
            kb = -1;
        }
        if (ka >= 0) {
            float h = sm + (bg - sm) * ga;
            drawTile(c, r, ka, xa, rowBase() - h, xa + h * ar, rowBase(), ga, alpha, sc, false);
        }
        if (kb >= 0) {
            float h = sm + (bg - sm) * gb;
            drawTile(c, r, kb, xb, rowBase() - h, xb + h * ar, rowBase(), gb, alpha, sc, false);
        }
        if (kf >= 0) {
            // the focused tile: its own growth (it overshoots a little: the pop), squeezed by a press about its middle
            float g = Math.max(0f, grow.value), h0 = sm + (bg - sm) * g, h = h0 * pressScale(), w = h * ar;
            float b = rowBase() - (h0 - h) / 2;
            focL = xf - w / 2; focT = b - h; focR = xf + w / 2; focB = b;
            // (while the game page shows its game, its cover is the page's: it flew there from here)
            if (pageTile == null || pageTile != r.tiles.get(kf) || pageGone) drawTile(c, r, kf, xf - w / 2, b - h, xf + w / 2, b, g, alpha, sc, true);
            drawnFocused = h;
        }
    }

    /** one tile in its rectangle; g: its share of the focus (its corners, lift and dimming follow it) */
    private void drawTile(Canvas c, Row r, int k, float l, float tp, float rt, float b, float g, float alpha, float sc, boolean focused) {
        Tokens t = d.t;
        Tile tile = r.tiles.get(k);
        float dp = d.dp, delay = cardDelay(r, sc, k), rise = in.rise(delay) * ENTER_ROW_RISE * dp;
        tp += rise;
        b += rise;
        d.fade = alpha * in.alpha(delay);
        float on = Math.max(0f, Math.min(1f, g)), ring = focused ? ringAlpha.value * on : 0f;
        boolean loading = tile == loadTile && loadIn.value > 0.01f;
        if (r.apps) {
            // the dock's icons: a circle that morphs into the 9-sided cookie as it is focused, a lobe's turn with it
            float cx = (l + rt) / 2, cy = (tp + b) / 2, rad = (b - tp) / 2;
            d.shaped(c, tile, cx, cy, rad, Shapes.CIRCLE, Shapes.COOKIE9, g, 40f * g);
            if (on < 0.99f) d.fillShape(c, Draw.withAlpha(t.surface, Tokens.TILE_DIM * (1 - on)));
            if (loading) {
                float keep = d.fade;
                d.fade = keep * loadIn.value;
                d.fillShape(c, 0x99000000);
                d.loading(c, loadT, cx, cy, rad * 0.62f * loadPop.value, t.primary);
                d.fade = keep;
            }
            d.shapeGlow(c, cx, cy, rad, Shapes.CIRCLE, Shapes.COOKIE9, g, 40f * g, ring);
            d.shapeRing(c, cx, cy, rad, Shapes.CIRCLE, Shapes.COOKIE9, g, 40f * g, ring);
            return;
        }
        float rad = (Tokens.CARD + (Tokens.CARD_FOCUSED - Tokens.CARD) * on) * dp;
        d.lift(c, l, tp, rt, b, rad, on);
        // box art, or for a game without any a plate with its system's glyph and its name
        if (tile.image != null) d.cover(c, tile, l, tp, rt, b, rad);
        else d.namePlate(c, tile, l, tp, rt, b, rad, small(r) * aspect(r) - 16 * dp);
        if (on < 0.99f) d.round(c, l, tp, rt, b, rad, Draw.withAlpha(t.surface, Tokens.TILE_DIM * (1 - on)));
        float keep = d.fade;
        if (r.big && on < 0.99f) {
            // a tab of several systems' games: each tile says which, until it is the focused one (the hero says it then)
            d.system(tile);
            d.fade = keep * (1 - on);
            d.badge(c, tile.code, l + 8 * dp, tp + 8 * dp, tile.accent);
            d.fade = keep;
        }
        if (tile.favourite) {
            d.fill.setColor(d.f(t.primary));
            c.drawCircle(rt - 18 * dp, tp + 18 * dp, 10 * dp, d.fill);
            d.star(c, rt - 18 * dp, tp + 18.5f * dp, 6.5f * dp, t.onPrimary);
        }
        if (loading) {
            // a scrim over the tile, and the indicator in primary on it (both fading in and out on an effects spring)
            d.fade = keep * loadIn.value;
            d.round(c, l, tp, rt, b, rad, 0x99000000);
            d.loading(c, loadT, (l + rt) / 2, (tp + b) / 2, Math.min(rt - l, b - tp) * 0.2f * loadPop.value, t.primary);
            d.fade = keep;
        }
        d.glow(c, l, tp, rt, b, rad, ring);
        d.focusRing(c, l, tp, rt, b, rad, ring);
    }

    /** the status pill ending at right: the time, Wi-Fi, the battery and its percent; returns its left edge */
    private float drawStatus(Canvas c, float right, float top) {
        Tokens t = d.t;
        float dp = d.dp, tw = d.width(time, Tokens.TITLE_MEDIUM, d.medium), x = right - statusW(), h = TAB_H * dp;
        d.round(c, x, top, right, top + h, Tokens.PILL, t.surfaceContainerHigh);
        // the day, quieter, then the time
        float dw = dayW();
        if (dw > 0) d.label(c, day, x + 16 * dp, top + 25 * dp, Tokens.LABEL_LARGE, d.medium, t.onSurfaceVariant);
        d.label(c, time, x + 16 * dp + dw, top + 25.5f * dp, Tokens.TITLE_MEDIUM, d.medium, t.onSurface);
        float sx = x + 16 * dp + dw + tw + 14 * dp;
        d.wifi(c, sx + 11 * dp, top + 29 * dp, 18 * dp, wifi, t.onSurface);
        d.battery(c, sx + 34 * dp, top + h / 2, 13 * dp, Math.max(battery, 0), charging, t.onSurface);
        d.label(c, pct, sx + 68 * dp, top + 25 * dp, Tokens.LABEL_LARGE, d.medium, t.onSurface);
        return x;
    }

    /** the bar: the mark, the tabs between L1 and R1 (the shown one's pill open to its name), the status, the player */
    private void drawBar(Canvas c) {
        Tokens t = d.t;
        float dp = d.dp, W = getWidth(), cy = BAR_CY * dp, top = TAB_TOP * dp, h = TAB_H * dp;
        // (the entrance: the bar comes last, fading in as it settles a few dp down into place)
        d.fade = in.alpha(ENTER_CHROME);
        int save = c.save();
        c.translate(0, in.rise(ENTER_CHROME) * ENTER_CHROME_RISE * dp);
        d.mark(c, (SIDE + 15) * dp, cy, 16 * dp);
        boolean many = rows.size() > 1;
        if (many) d.button(c, "L1", (SIDE + 48) * dp, cy, 24 * dp, t.surfaceContainerHigh, t.onSurfaceVariant);
        d.avatar(c, W - (SIDE + 20) * dp, cy, 17 * dp, player);
        drawStatus(c, W - (SIDE + 52) * dp, top);
        float x0 = stripLeft(), avail = stripAvail(), x = x0 - strip.value;
        int clip = c.save();
        c.clipRect(x0 - 2 * dp, 0, x0 + avail + 2 * dp, top + h + 16 * dp);
        drawnTabs = drawnOpenTabs = 0;
        for (int i = 0; i < rows.size(); i++) {
            Row s = rows.get(i);
            float open = i == tab ? tabOn.value : i == tabBefore ? 1f - tabOn.value : 0f, on = Math.max(0f, Math.min(1f, open));
            float w = h + (tabFull(s) - h) * Math.max(0f, open);
            // (a tab part past the strip's end fades with what is left of it: gone when half is, never a cut pill)
            float vis = (Math.min(x + w, x0 + avail) - Math.max(x, x0)) / w, bar = d.fade;
            if (vis > 0.5f) {
                d.fade = bar * Math.min(1f, (vis - 0.5f) * 2f);
                d.round(c, x, top, x + w, top + h, Tokens.PILL, Draw.mix(t.surfaceContainerHigh, t.secondaryContainer, on));
                d.sys(c, s.kind, x + (20 + 5 * on) * dp, cy, 20 * dp, s.accent != 0 ? s.accent : t.primary);
                drawnTabs++;
                if (on > 0.02f) {
                    // its name, shown as the pill opens (cut by the pill's end while it does)
                    int sv = c.save();
                    c.clipRect(x, top, x + w - 10 * dp, top + h);
                    float keep = d.fade;
                    d.fade = keep * on;
                    d.label(c, s.title, x + 44 * dp, cy + 5 * dp, Tokens.LABEL_LARGE, d.medium, t.onSecondaryContainer);
                    d.fade = keep;
                    c.restoreToCount(sv);
                    if (on > 0.98f) drawnOpenTabs++;
                }
                d.fade = bar;
            }
            x += w + TAB_GAP * dp;
        }
        c.restoreToCount(clip);
        if (many) d.button(c, "R1", Math.min(x + 2 * dp, x0 + avail + 10 * dp), cy, 24 * dp, t.surfaceContainerHigh, t.onSurfaceVariant);
        c.restoreToCount(save);
        d.fade = 1f;
    }

    /** the hero's name at its place: one line in its size, or two lines of the headline size */
    private void heroName(Canvas c, Tile f, float x) {
        float dp = d.dp;
        if (f.hero2 == null) { d.label(c, f.hero, x, TITLE_BASE * dp, f.heroSize, d.medium, d.t.onSurface); return; }
        d.label(c, f.hero, x, (TITLE_BASE - 40) * dp, f.heroSize, d.medium, d.t.onSurface);
        d.label(c, f.hero2, x, TITLE_BASE * dp, f.heroSize, d.medium, d.t.onSurface);
    }

    /** the hero: the focused tile's system and name, then what A does, its place in the row and its facts as chips */
    private void drawHero(Canvas c) {
        Tokens t = d.t;
        float dp = d.dp, enter = in.alpha(ENTER_HERO), x = SIDE * dp;
        // the name it replaces fades out where it was (quickly: the new one is already rising)
        Tile p = heroPrev;
        float gone = 1f - 3f * heroIn.value;
        if (p != null && p.hero != null && gone > 0.01f) {
            d.fade = gone * enter;
            heroName(c, p, x);
        }
        Tile f = heroTile;
        Row r = row();
        if (f == null || r == null) { d.fade = 1f; return; }
        if (f.hero == null) heroLayout(f);	// (a tile that came while the view had no size yet)
        float lift = in.rise(ENTER_HERO) * ENTER_HERO_RISE * dp;
        // the words fade in (effects) and rise into place (standard spatial); at the entrance they come in as well
        int save = c.save();
        c.translate(0, heroRise.value * 12 * dp + lift);
        d.fade = heroIn.value * enter;
        d.system(f);
        float bw = r.apps ? 0 : d.badge(c, f.code, x, BADGE_TOP * dp, f.accent);
        d.label(c, f.subtitle != null ? f.subtitle : r.apps ? "App" : "", x + (bw > 0 ? bw + 10 * dp : 0), SYS_BASE * dp,
                Tokens.TITLE_MEDIUM, d.medium, t.onSurfaceVariant);
        heroName(c, f, x);
        c.restoreToCount(save);

        // the action: a filled pill with the button that does it (a tap on it does the same), then the place in the
        // row. They are the same from tile to tile, so they do not fade with the words (they would blink)
        save = c.save();
        c.translate(0, lift);
        d.fade = enter;
        String action = actionShown();
        float y = ACTION_TOP * dp, h = ACTION_H * dp, lw = d.width(action, Tokens.TITLE_MEDIUM, d.medium);
        float pw = 8 * dp + 24 * dp + 8 * dp + lw + 20 * dp;
        d.round(c, x, y, x + pw, y + h, Tokens.PILL, t.primary);
        d.button(c, "A", x + 8 * dp, y + h / 2, 24 * dp, t.onPrimary, t.primary);
        d.label(c, action, x + 40 * dp, y + h / 2 + 5.5f * dp, Tokens.TITLE_MEDIUM, d.medium, t.onPrimary);
        actionRight = x + pw;
        float cx = x + pw + 12 * dp, cy = y + (ACTION_H - CHIP_H) / 2 * dp;
        int chip = Draw.withAlpha(t.onSurface, 0.12f);
        float er = error != null ? errorIn.value : 0f;
        if (er > 0.01f) {
            // a failed start: one chip in the error color instead of the others (they fade back as it goes)
            d.fade = enter * Math.min(1f, er);
            float w = d.width(error, Tokens.LABEL_LARGE, d.medium) + 46 * dp;
            d.round(c, cx, cy, cx + w, cy + CHIP_H * dp, Tokens.CORNER_SMALL * dp, t.error);
            d.alert(c, cx + 19 * dp, cy + CHIP_H * dp / 2, 8 * dp, errorInk);
            d.label(c, error, cx + 34 * dp, cy + CHIP_H * dp / 2 + 5 * dp, Tokens.LABEL_LARGE, d.medium, errorInk);
            if (er > 0.99f) { c.restoreToCount(save); d.fade = 1f; return; }
        }
        float others = 1f - Math.min(1f, er);
        d.fade = enter * others;
        String place = this.place;
        if (!place.isEmpty()) cx += d.chip(c, place, cx, cy, CHIP_H * dp, chip, t.onSurface) + 8 * dp;
        // its facts: the play time, and that it is a favourite
        d.fade = heroIn.value * enter * others;
        if (f.meta != null) cx += d.chip(c, f.meta, cx, cy, CHIP_H * dp, chip, t.onSurface) + 8 * dp;
        if (f.favourite) {
            float w = d.width("Favourite", Tokens.LABEL_LARGE, d.medium) + 46 * dp;
            d.round(c, cx, cy, cx + w, cy + CHIP_H * dp, Tokens.CORNER_SMALL * dp, chip);
            d.star(c, cx + 19 * dp, cy + CHIP_H * dp / 2 + 0.5f * dp, 8 * dp, t.primary);
            d.label(c, "Favourite", cx + 34 * dp, cy + CHIP_H * dp / 2 + 5 * dp, Tokens.LABEL_LARGE, d.medium, t.onSurface);
        }
        c.restoreToCount(save);
        d.fade = 1f;
    }

    /** the foot: what the buttons do where the focus is, at the left; the buttons that go elsewhere, at the right */
    private void drawFoot(Canvas c) {
        float dp = d.dp, cy = getHeight() - (HINT_H / 2 + 2) * dp, x = SIDE * dp, right = getWidth() - SIDE * dp;
        d.fade = in.alpha(ENTER_CHROME);
        for (int i = 0; i < hintCount; i++) x += d.hint(c, hintButton[i], hintWord[i], x, cy, i == 0) + 28 * dp;
        if (!overlay() && rows.size() > 1) {
            // (L1 and R1 together: one word for the pair)
            right -= d.hintWidth("R1", "System");
            d.hint(c, "R1", "System", right, cy, false);
            right -= d.hintWidth("L1", "") + 6 * dp;
            d.hint(c, "L1", "", right, cy, false);
            right -= 28 * dp;
        }
        if (!overlay() && other) {
            right -= d.hintWidth("SELECT", "Apps");
            d.hint(c, "SELECT", "Apps", right, cy, false);
            right -= 28 * dp;
        }
        if (pageHint) {
            right -= d.hintWidth("R2", "Page");
            d.hint(c, "R2", "Page", right, cy, false);
            right -= d.hintWidth("L2", "") + 6 * dp;
            d.hint(c, "L2", "", right, cy, false);
            right -= 28 * dp;
        }
        if (letterHint) {
            right -= d.updownWidth("Letter");
            d.updown(c, "Letter", right, cy);
        }
        d.fade = 1f;
    }

    /** no games yet: a quiet panel where the hero and the row will be, saying where games go */
    private void drawEmpty(Canvas c) {
        Tokens t = d.t;
        float dp = d.dp, l = SIDE * dp, tp = 96 * dp, rt = getWidth() - SIDE * dp;
        float b = getHeight() - (HINT_H + 24) * dp, cx = (l + rt) / 2, cy = (tp + b) / 2;
        d.round(c, l, tp, rt, b, Tokens.CONTAINER * dp, t.surfaceContainerLow);
        d.outline(c, l, tp, rt, b, Tokens.CONTAINER * dp, dp, t.outlineVariant);
        String a = "No games yet", s = "Copy games to the roms folder on the SD card or the internal storage: one folder per system.";
        cy -= 36 * dp;
        d.fill.setColor(d.f(t.surfaceContainerHighest));
        c.drawCircle(cx, cy - 44 * dp, 32 * dp, d.fill);
        d.stack(c, cx, cy - 44 * dp, 44 * dp, t.primary);
        d.label(c, a, cx - d.width(a, Tokens.TITLE_LARGE, d.regular) / 2, cy + 22 * dp, Tokens.TITLE_LARGE, d.regular, t.onSurface);
        d.label(c, s, cx - d.width(s, Tokens.BODY_LARGE, d.regular) / 2, cy + 50 * dp, Tokens.BODY_LARGE, d.regular, t.onSurfaceVariant);
        // the folder really used, then the filled pill: A Rescan (it squeezes when pressed)
        if (!folder.isEmpty())
            d.label(c, folder, cx - d.width(folder, Tokens.BODY_MEDIUM, d.medium) / 2, cy + 76 * dp, Tokens.BODY_MEDIUM, d.medium, t.onSurfaceVariant);
        float lw = d.width("Rescan", Tokens.TITLE_MEDIUM, d.medium), pw = 40 * dp + lw + 20 * dp, ph = ACTION_H * dp;
        float k = pressScale(), w = pw * k, h = ph * k, py = cy + 100 * dp + (ph - h) / 2;
        rescanL = cx - w / 2; rescanT = py; rescanR = cx + w / 2; rescanB = py + h;
        d.round(c, rescanL, rescanT, rescanR, rescanB, Tokens.PILL, t.primary);
        d.button(c, "A", rescanL + 8 * dp * k, py + h / 2, 24 * dp * k, t.onPrimary, t.primary);
        d.label(c, "Rescan", rescanL + 40 * dp * k, py + h / 2 + 5.5f * dp, Tokens.TITLE_MEDIUM, d.medium, t.onPrimary);
    }

    /**
     * The game page: over the home screen dimmed, the game's screenshot (the scene's picture) stronger, a panel along
     * the foot with its system, its name (one line of the display size, or two of the headline size), its play time
     * and when it was played last, and its pills; its cover stands out of the panel's top at the left, flown there
     * from the row on the page's spatial spring (and back, B). Everything else fades (effects) and rises (standard).
     */
    private void drawPage(Canvas c) {
        Tile f = pageTile;
        if (f == null) return;
        float e = Math.max(0f, Math.min(1f, pageFade.value)), p = pageIn.value / PAGE_SPAN;
        if (e <= 0.004f && Math.abs(p) <= 0.004f) return;
        Tokens t = d.t;
        float dp = d.dp, W = getWidth(), H = getHeight();
        d.fade = 1f;
        d.fill.setColor(Draw.withAlpha(t.surface, PAGE_DIM * e));
        c.drawRect(0, 0, W, H, d.fill);
        if (backNow != null && !softNow) d.picture(c, backNow, 0, 80 * dp, W, H - HINT_H * dp, e * PAGE_ALPHA, 0f);
        float rise = pageRise.value * 24 * dp, pT = panelT() + rise, pB = panelB() + rise, l = SIDE * dp, rt = W - SIDE * dp;
        d.fade = e;
        d.lift(c, l, pT, rt, pB, Tokens.CONTAINER * dp, 1f);
        d.round(c, l, pT, rt, pB, Tokens.CONTAINER * dp, t.surfaceContainerLow);
        float x = pageTextX();
        d.system(f);
        float bw = d.badge(c, f.code, x, pT + 20 * dp, f.accent);
        if (f.subtitle != null) d.label(c, f.subtitle, x + bw + 10 * dp, pT + 35 * dp, Tokens.TITLE_MEDIUM, d.medium, t.onSurfaceVariant);
        if (pageName[1] == null) d.label(c, pageName[0], x, pT + 84 * dp, pageNameSize, d.medium, t.onSurface);
        else {
            d.label(c, pageName[0], x, pT + 70 * dp, pageNameSize, d.medium, t.onSurface);
            d.label(c, pageName[1], x, pT + 100 * dp, pageNameSize, d.medium, t.onSurface);
        }
        d.label(c, pageFacts1, x, pT + 128 * dp, Tokens.BODY_LARGE, d.regular, t.onSurfaceVariant);
        // the pills along the panel's foot; the chosen one's plate (primary) glides between them
        float px = (SIDE + 24) * dp, py = pB - (24 + PAGE_PILL_H) * dp, ph = PAGE_PILL_H * dp;
        for (int i = 0; i < pillCount; i++) d.round(c, px + pillX[i], py, px + pillX[i] + pillW[i], py + ph, Tokens.PILL, t.surfaceContainerHighest);
        float s = Math.max(0f, Math.min(pillCount - 1, pillSel.value));
        int i0 = (int) Math.floor(s), i1 = Math.min(pillCount - 1, i0 + 1);
        float fr = s - i0, sx = pillX[i0] + (pillX[i1] - pillX[i0]) * fr, sw = pillW[i0] + (pillW[i1] - pillW[i0]) * fr;
        if (pillCount > 0) d.round(c, px + sx, py, px + sx + sw, py + ph, Tokens.PILL, t.primary);
        for (int i = 0; i < pillCount; i++) {
            boolean on = Math.abs(pillSel.value - i) < 0.5f;
            int ink = on ? t.onPrimary : t.onSurface;
            float lx = px + pillX[i] + 24 * dp;
            if (pills[i] == PILL_FAV) {
                d.star(c, lx + 9 * dp, py + ph / 2 + 0.5f * dp, 9 * dp, f.favourite ? ink : Draw.mix(ink, on ? t.primary : t.surfaceContainerHighest, 0.45f));
                lx += 26 * dp;
            }
            d.label(c, pillLabel[i], lx, py + ph / 2 + 5.5f * dp, Tokens.TITLE_MEDIUM, d.medium, ink);
        }
        // the cover: from the tile in the row to its place at the panel's left (and back), on the spatial spring
        float ch = PAGE_COVER_H * dp, cw = ch * coverAspect(f), cl = (SIDE + 24) * dp, cb = pT + (PAGE_COVER_H - PAGE_COVER_OUT) * dp;
        float k = pageGone ? 1f : p;
        float L = focL + (cl - focL) * k, T = focT + (cb - ch - focT) * k, R = focR + (cl + cw - focR) * k, B = focB + (cb - focB) * k;
        float rad = (Tokens.CARD_FOCUSED + (Tokens.CORNER_EXTRA_LARGE - Tokens.CARD_FOCUSED) * Math.max(0f, Math.min(1f, p))) * dp;
        d.fade = pageGone ? e : 1f;
        d.lift(c, L, T, R, B, rad, 1f);
        if (f.image != null) d.cover(c, f, L, T, R, B, rad);
        else d.plate(c, f, L, T, R, B, rad, (L + R) / 2, (T + B) / 2, Math.min(R - L, B - T) * 0.3f);
        drawnPageCover = B - T;
        d.fade = 1f;
    }

    /**
     * The sheet: a panel that slides in at the right over a scrim. A game's details (its cover, system, name and
     * facts, then Play and the favourite switch) or the options (the date, then the rows the activity gave). The
     * chosen row's plate glides between rows on a spring.
     */
    private void drawSheet(Canvas c) {
        float a = sheetIn.value;
        if (a <= 0.01f) { if (sheet == NONE) sheetShown = NONE; return; }
        Tokens t = d.t;
        float dp = d.dp, W = getWidth(), H = getHeight(), pw = SHEET_W * dp, m = 16 * dp;
        d.fill.setColor(Draw.withAlpha(t.scrim, 0.5f * a));
        c.drawRect(0, 0, W, H, d.fill);
        float l = W - (pw + m) * sheetSlide.value, x = l + 24 * dp;
        d.fade = a;
        d.lift(c, l, m, l + pw, H - m, Tokens.CONTAINER * dp, 1f);
        d.round(c, l, m, l + pw, H - m, Tokens.CONTAINER * dp, t.surfaceContainer);
        d.label(c, "Options", x, m + 48 * dp, Tokens.HEADLINE_SMALL, d.medium, t.onSurface);
        d.label(c, date, x, m + 72 * dp, Tokens.BODY_MEDIUM, d.regular, t.onSurfaceVariant);
        float top = sheetRowsTop(), rh = SHEET_ROW * dp, sy = top + sheetSelY.value * rh;
        d.round(c, l + 12 * dp, sy + 2 * dp, l + pw - 12 * dp, sy + rh - 2 * dp, Tokens.PILL, t.secondaryContainer);
        for (int i = 0; i < sheetCount; i++) {
            float on = Math.max(0f, 1f - Math.abs(sheetSelY.value - i));
            d.label(c, sheetRows[i], l + 32 * dp, top + i * rh + rh / 2 + 5.5f * dp, Tokens.TITLE_MEDIUM, d.medium,
                    Draw.mix(t.onSurface, t.onSecondaryContainer, on));
        }
        d.fade = 1f;
    }
}
