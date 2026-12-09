package org.hypnos.launcher;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.os.SystemClock;
import android.view.View;

/**
 * What the window gestures look like on one screen (docs/gaming-lineage/gestures.md, "Motion"): the drag handle at
 * the hinge edge, the app lifted off its screen as a card that follows the finger, the other screen's glow while an
 * app is carried towards it, the card thrown out through the hinge (and in on the other screen), shrinking into its
 * chip, and the tray of minimized apps. Drawn in an overlay window that exists only while something shows
 * (Gestures.java adds and removes it), never touchable except for the tray.
 *
 * Material 3 Expressive springs only (Tokens), stepped in onDraw; frames are asked for only while one moves. Nothing is
 * allocated per frame: every Paint, Path and Rect is Draw's, labels are cut once and kept in their Tile, the tray's
 * staggered entrance is Spring.at's closed form. Plain View drawing, so tests/preview renders it on a PC.
 */
public final class GestureView extends View {
    /** told when nothing shows any more (the overlay window can go) */
    public interface Listener { void idle(GestureView v); }

    public static final int MAX_CHIPS = Tray.MAX;
    // (the handle: a 32x6dp pill, HANDLE_R its half height and HANDLE_STRETCH its width over its height)
    static final float HANDLE_R = 3, HANDLE_STRETCH = 32f / 6f, COOKIE_R = 14, GLOW_H = 120, SHEET_MARGIN = 16, CHIP_H = 64, CHIP_GAP = 8,
            HEADER_H = 52, HINT_H = 36, CHIP_ICON = 44, CARD_CORNER = Tokens.CORNER_EXTRA_LARGE, RISE = 12, STAGGER_MS = 35;

    final Draw d;
    final int hinge;				// EdgeGesture.HINGE_TOP or HINGE_BOTTOM: this screen's edge that faces the other
    private Listener listener;
    private float hingeInset, farInset;
    private long lastFrame;
    // the system moving the task a card stands for (Gestures.taskMoved): until it has, a thrown card's scrim stays on
    // the screen it left (its app is still there under it) and a card thrown in stays over the screen it came to
    // (the app is not there yet): never the app twice, never the screen before it. TASK_WAIT_MS at most.
    private long throwAt, movedAt = Long.MIN_VALUE;
    private boolean waitTask, scrimHeld;
    static final long TASK_WAIT_MS = 1200, TASK_DRAWN_MS = 120, TASK_RECENT_MS = 1500;

    // the handle
    private final Spring handleX = new Spring(0, Tokens.SPATIAL_FAST), handleIn = new Spring(0, Tokens.EFFECTS_FAST),
            handleMorph = new Spring(0, Tokens.MORPH);
    // the card: its centre, scale, corners, the scrim behind it, its opacity, its morph into a chip
    private final Spring cx = new Spring(0, Tokens.SPATIAL_FAST), cy = new Spring(0, Tokens.SPATIAL_FAST),
            scale = new Spring(1, Tokens.SPATIAL_FAST), corner = new Spring(0, Tokens.SPATIAL_FAST),
            scrim = new Spring(0, Tokens.EFFECTS_DEFAULT), cardIn = new Spring(0, Tokens.EFFECTS_FAST),
            toChip = new Spring(0, Tokens.SPATIAL_DEFAULT), tilt = new Spring(0, Tokens.MORPH);
    static final int CARD_OFF = 0, CARD_HELD = 1, CARD_OUT = 2, CARD_IN = 3, CARD_CHIP = 4, CARD_BACK = 5, CARD_VANISH = 6;
    private int card = CARD_OFF;
    private Tile app, appIcon;
    private float grabX, grabDepth;
    // the glow (this screen is where a carried app would land), the TV hint
    private final Spring glow = new Spring(0, Tokens.EFFECTS_DEFAULT), tvHint = new Spring(0, Tokens.EFFECTS_DEFAULT);
    private int tvSide = 1;
    private final Paint glowPaint;
    // the tray
    private final Tile[] chips = new Tile[MAX_CHIPS];
    private int chipCount;
    private String count = "0";
    /** the sheet's height and the chips' moves: as fast as the spatial default, critically damped (a sheet that
     *  overshoots its height would show a gap under it; chips that overshoot would cross their neighbours) */
    static final float[] SETTLE = { 1f, Tokens.SPATIAL_DEFAULT[1] };
    /** a card thrown in growing to fill the screen: as slow as the spatial slow token, critically damped */
    static final float[] FILL_SLOW = { 1f, Tokens.SPATIAL_SLOW[1] };
    private final Spring sheet = new Spring(0, Tokens.SPATIAL_DEFAULT), slotOpen = new Spring(0, Tokens.SPATIAL_DEFAULT),
            ringX = new Spring(0, Tokens.SPATIAL_FAST), ringY = new Spring(0, Tokens.SPATIAL_FAST),
            ringIn = new Spring(0, Tokens.EFFECTS_DEFAULT), sheetH = new Spring(0, SETTLE), trayScrim = new Spring(0, Tokens.EFFECTS_SLOW);
    // each chip's way from where it was drawn to its slot when the list changes (one closed, restored, added): an
    // offset from its slot, springing to 0; the chips before, to find each one's old place
    private final Spring[] chipDX = new Spring[MAX_CHIPS], chipDY = new Spring[MAX_CHIPS];
    private final Tile[] before = new Tile[MAX_CHIPS];
    private final float[] beforeX = new float[MAX_CHIPS], beforeY = new float[MAX_CHIPS], beforeVX = new float[MAX_CHIPS], beforeVY = new float[MAX_CHIPS];
    /** the sheet's top as drawn now (NaN: at rest, sheetTop()); chipRect lays the chips out from it */
    private float drawTop = Float.NaN;
    private long sheetAt;			// when the tray started coming out (its chips' stagger)
    private int traySide, selected = -1;
    private boolean trayShown;
    private final float[] slot = new float[4];	// (a chip's rectangle, reused)
    private final Path handle = new Path();
    private final Runnable tellIdle = this::tellIdle;

    public GestureView(Context c, Tokens t, float density, int hingeSide) {
        super(c);
        d = new Draw(t, density, 1f);
        hinge = hingeSide;
        glowPaint = Draw.gradient(0, 1, new int[] { Draw.withAlpha(t.primary, 0.55f), Draw.withAlpha(t.primary, 0.16f), Draw.withAlpha(t.primary, 0f) },
                new float[] { 0f, 0.35f, 1f });
        for (int i = 0; i < MAX_CHIPS; i++) { chipDX[i] = new Spring(0, SETTLE); chipDY[i] = new Spring(0, SETTLE); }
        // (a scale or a morph of a whole screen: a hundredth of it is ten pixels; settling snaps under one)
        scale.precision(0.0004f); toChip.precision(0.0004f); sheet.precision(0.001f); slotOpen.precision(0.001f); tilt.precision(0.002f);
    }

    public void setListener(Listener l) { listener = l; }

    /** system bars: on the hinge side (the strip is inside it) and on the far side (the tray sits above it) */
    public void insets(float hingeSide, float farSide) { hingeInset = hingeSide; farInset = farSide; invalidate(); }

    private float hingeY() { return hinge == EdgeGesture.HINGE_TOP ? hingeInset : getHeight() - hingeInset; }
    /** +1: away from the hinge is down the screen (the bottom screen); -1: up (the top screen) */
    private float away() { return hinge == EdgeGesture.HINGE_TOP ? 1f : -1f; }

    // ---- the handle ----------------------------------------------------------------------------------------------------

    /** a finger landed in the hinge strip at x: the handle shows there */
    public void touch(float x) {
        if (handleIn.value < 0.01f) handleX.snap(x); else handleX.to(x);
        handleIn.to(1);
        handleMorph.to(0);
        invalidate();
    }

    /** the finger pulled: the handle follows it along the edge and morphs towards the cookie with p (0..1, 1: grabbed) */
    public void pull(float x, float p) { handleX.to(x); handleMorph.to(Math.max(0f, Math.min(1f, p))); invalidate(); }

    /** the finger was let go (or the pull was given back to the game): the handle goes */
    public void release() { handleIn.to(0); handleMorph.to(0); invalidate(); }

    // ---- the card ------------------------------------------------------------------------------------------------------

    /**
     * The app is picked up: its picture (app.image: the task's snapshot, or null for its icon on a plate) is drawn
     * over it at full size and will follow the finger. grabX: the finger's x; grabDepth: its distance from the hinge.
     */
    public void lift(Tile app, Tile icon, float grabX, float grabDepth) {
        this.app = app;
        appIcon = icon;
        this.grabX = grabX;
        this.grabDepth = grabDepth;
        float w = getWidth(), h = getHeight();
        // (the carry's springs: a throw, a cancel or a card thrown in before set others)
        cx.set(Tokens.SPATIAL_FAST); cy.set(Tokens.SPATIAL_FAST); scale.set(Tokens.SPATIAL_FAST); corner.set(Tokens.SPATIAL_FAST);
        cx.snap(w / 2); cy.snap(h / 2); scale.snap(1); corner.snap(0); toChip.snap(0); tilt.snap(0);
        cardIn.snap(1);
        scrim.to(1);
        scrimHeld = false;
        card = CARD_HELD;
        handleMorph.to(1);
        invalidate();
    }

    /** the finger at (fx, fy), the app lifted by lift (EdgeGesture.lift) and heading for what a release would do */
    public void carry(float fx, float fy, float lift, int heading) {
        if (card != CARD_HELD) return;
        float w = getWidth(), h = getHeight(), s = EdgeGesture.scale(lift);
        scale.to(s);
        corner.to(CARD_CORNER * d.dp * Math.min(1f, lift * 3f));
        // the point that was grabbed stays under the finger
        cx.to(fx + (w / 2 - grabX) * s);
        float edge = fy - away() * grabDepth * s;		// (the card's hinge-side edge)
        cy.to(edge + away() * h * s / 2);
        tilt.to(heading == EdgeGesture.THROW || heading == EdgeGesture.SWAP ? 1 : 0);
        handleX.to(fx);
        handleIn.to(lift < 0.15f ? 1 : 0);		// (the handle gives way to the card once it is clearly lifted)
        tvHint.to(heading == EdgeGesture.TV ? 1 : 0);
        if (heading == EdgeGesture.TV) tvSide = fx < w / 2 ? -1 : 1;
        if (trayShown) slotOpen.to(heading == EdgeGesture.MINIMIZE ? 1 : 0);
        invalidate();
    }

    /**
     * A pad chord's move (Thor + Up/Down/Left/Right/L1): the same card motion as a touch, without a finger. The app is
     * lifted at full size (lift) and, on the same springs as a carry, shrinks to PAD_LIFT's scale, takes its corners
     * and leans the way it will go: to the hinge (heading THROW or SWAP: its edge light, the other screen glows), away
     * from it (MINIMIZE) or up, beside the TV hint (TV). The caller lets it go PAD_BEAT_MS later with throwOut,
     * throwSide or minimize, as a release would.
     */
    public void padLift(Tile app, Tile icon, int heading) {
        float w = getWidth(), h = getHeight();
        lift(app, icon, w / 2, 0);
        float s = EdgeGesture.scale(PAD_LIFT);
        // (the card's hinge-side edge: near the hinge for a throw, further off it otherwise; centred across)
        float edge = heading == EdgeGesture.THROW || heading == EdgeGesture.SWAP ? 24 * d.dp : (h - h * s) / 2;
        float fy = hinge == EdgeGesture.HINGE_TOP ? hingeY() + edge : hingeY() - edge;
        carry(w / 2, fy, PAD_LIFT, heading);
        if (heading == EdgeGesture.TV) { tvSide = 1; tvHint.to(1); }
        handleIn.snap(0);
        invalidate();
    }

    /** how far a pad move lifts its card (EdgeGesture.lift's 0..1), and how long it is held before it goes */
    static final float PAD_LIFT = 0.55f;
    static final long PAD_BEAT_MS = 170;
    /** a pad throw's speed out through the hinge (px/s per dp): the card leaves as if flicked */
    static final float PAD_FLING = 1400;

    /** the pad's throw: out through the hinge as a flick would send it */
    public void padThrow() { throwOut(0, -away() * PAD_FLING * d.dp); }

    /** thrown: out through the hinge edge, keeping the finger's velocity (pixels/s) */
    public void throwOut(float vx, float vy) {
        if (card == CARD_OFF) return;
        card = CARD_OUT;
        cx.set(Tokens.SPATIAL_DEFAULT); cy.set(Tokens.SPATIAL_DEFAULT);
        cx.velocity = vx; cy.velocity = vy;
        float h = getHeight(), s = scale.value;
        cy.to(hinge == EdgeGesture.HINGE_TOP ? -h * s / 2 - 48 * d.dp : h + h * s / 2 + 48 * d.dp);
        // (the scrim stays until the card is out and the system has moved the app: its screen must not flash)
        awaitTask();
        tvHint.to(0);
        release();
        invalidate();
    }

    /** sent to the TV: out through a side edge (side -1 left, 1 right), keeping the finger's velocity */
    public void throwSide(int side, float vx, float vy) {
        if (card == CARD_OFF) return;
        card = CARD_OUT;
        cx.set(Tokens.SPATIAL_DEFAULT); cy.set(Tokens.SPATIAL_DEFAULT);
        cx.velocity = vx; cy.velocity = vy;
        float w = getWidth(), s = scale.value;
        cx.to(side < 0 ? -w * s / 2 - 48 * d.dp : w + w * s / 2 + 48 * d.dp);
        awaitTask();
        tvHint.to(0);
        release();
        invalidate();
    }

    /** a thrown app arriving on this screen: in from the hinge at fromScale, growing to fill it, then gone */
    public void throwIn(Tile app, Tile icon, float fromScale, float fromX) {
        this.app = app;
        appIcon = icon;
        float w = getWidth(), h = getHeight();
        // (critically damped: a card growing to fill the screen never grows past it, nor slides once it fills it)
        cx.set(SETTLE); cy.set(SETTLE); scale.set(FILL_SLOW); corner.set(FILL_SLOW);
        scale.snap(fromScale);
        corner.snap(CARD_CORNER * d.dp);
        cx.snap(fromX);
        cy.snap(hinge == EdgeGesture.HINGE_TOP ? -h * fromScale / 2 : h + h * fromScale / 2);
        cx.to(w / 2); cy.to(h / 2); scale.to(1); corner.to(0);
        toChip.snap(0); tilt.snap(1); tilt.to(0);
        cardIn.snap(1);
        // the scrim comes up behind the card (or one still up from a card that just left, a swap, holds): what is under
        // it now, or the app arriving under it, stays back until the card covers the screen
        scrim.to(1);
        scrimHeld = false;
        awaitTask();
        card = CARD_IN;
        invalidate();
    }

    /**
     * The system has moved the task this screen's card stands for (Gestures, once Moves has done it; also when it could
     * not): a thrown card's scrim may go, a card thrown in may give way to the app, a moment later (its first frame).
     */
    public void taskMoved() { movedAt = SystemClock.elapsedRealtimeNanos(); waitTask = false; invalidate(); }

    /** a card thrown: wait for the task (unless the system moved it a moment ago: a pad move moves it first) */
    private void awaitTask() {
        long now = SystemClock.elapsedRealtimeNanos();
        throwAt = now;
        waitTask = movedAt == Long.MIN_VALUE || now - movedAt > TASK_RECENT_MS * 1_000_000L;
    }

    /** the task is where it went (and drawn there), or it was waited for long enough */
    private boolean taskShown(long now) {
        float k = Math.max(Spring.durationScale, 0f);
        return (!waitTask && now - movedAt >= TASK_DRAWN_MS * 1_000_000L * k) || now - throwAt >= TASK_WAIT_MS * 1_000_000L * k;
    }

    /** this screen is where the carried app would land (or not) */
    public void glow(boolean on) { glow.to(on ? 1 : 0); invalidate(); }

    /**
     * Let go short of anything: back to full size. The scrim stays behind the card while it regrows and goes as the
     * card covers the screen again (drawScrim): the app under it never shows beside its own picture.
     */
    public void cancelCarry() {
        if (card == CARD_OFF) return;
        card = CARD_BACK;
        // (critically damped: back to filling the screen without growing past it or sliding about once it fills it)
        cx.set(SETTLE); cy.set(SETTLE); scale.set(SETTLE); corner.set(SETTLE);
        cx.to(getWidth() / 2f); cy.to(getHeight() / 2f); scale.to(1); corner.to(0); tilt.to(0);
        tvHint.to(0);
        slotOpen.to(0);
        release();
        invalidate();
    }

    /** minimized on a screen with the tray: the card shrinks into the tray's first slot (the tray shows the new chip) */
    public void minimize() {
        if (card == CARD_OFF) return;
        card = CARD_CHIP;
        cx.set(Tokens.SPATIAL_DEFAULT); cy.set(Tokens.SPATIAL_DEFAULT); scale.set(Tokens.SPATIAL_DEFAULT); corner.set(Tokens.SPATIAL_DEFAULT);
        toChip.to(1);
        scrim.to(0);
        slotOpen.snap(0);
        release();
        invalidate();
    }

    /** minimized on a screen without the tray: the card shrinks away from the hinge and fades (the tray is elsewhere) */
    public void vanish() {
        if (card == CARD_OFF) return;
        card = CARD_VANISH;
        cx.set(Tokens.SPATIAL_DEFAULT); cy.set(Tokens.SPATIAL_DEFAULT); scale.set(Tokens.SPATIAL_DEFAULT);
        scale.to(0.12f);
        cy.to(hinge == EdgeGesture.HINGE_TOP ? getHeight() - farInset - 40 * d.dp : 40 * d.dp);
        cx.to(getWidth() / 2f);
        cardIn.set(Tokens.EFFECTS_DEFAULT);
        cardIn.to(0);
        scrim.to(0);
        release();
        invalidate();
    }

    /** the tray sheet's top as drawn now (its height on its spring; the checks ask) */
    float sheetDrawnTop() { return getHeight() - farInset - sheetH.value; }

    /** how far the sheet is slid down from its place: all the way off the screen when hidden (past the far inset
     *  too, the system bar's: it slid to just above it, then was cut), its shadow's 24dp with it */
    private float sheetSlide(float top, float show) { return (1f - show) * (getHeight() - top + 24 * d.dp); }

    /** where the sheet's top is drawn now, slid (NaN: not drawn; the checks ask) */
    float sheetShownTop() {
        if (sheet.value <= 0.001f && !trayShown) return Float.NaN;
        float top = sheetDrawnTop();
        return top + sheetSlide(top, sheet.value);
    }

    /** a thrown card is still on its way out of this screen (the next card waits for it: one card a screen) */
    public boolean leaving() { return card == CARD_OUT; }

    /** the card's scale and centre now (for the other screen's throwIn) */
    public float cardScale() { return scale.value; }
    public float cardX() { return cx.value; }

    // ---- the tray ------------------------------------------------------------------------------------------------------

    /** the chips to show, newest first (tiles: title the label, subtitle the screen it came from, image the icon) */
    public void chips(Tile[] tiles, int n) {
        // where each chip is drawn now (its slot and its offset), by what it is
        int had = chipCount;
        for (int i = 0; i < had; i++) {
            before[i] = chips[i];
            beforeX[i] = slotX(i) + chipDX[i].value;
            beforeY[i] = slotY(i) + chipDY[i].value;
            beforeVX[i] = chipDX[i].velocity;
            beforeVY[i] = chipDY[i].velocity;
        }
        chipCount = Math.min(n, MAX_CHIPS);
        for (int i = 0; i < MAX_CHIPS; i++) chips[i] = i < chipCount ? tiles[i] : null;
        // a chip that was there moves from where it was drawn to its slot (in the sheet's own coordinates: the sheet's
        // height moves on its own spring); a new one is in place (it comes with the card or the tray's stagger)
        for (int i = 0; i < chipCount; i++) {
            int j = -1;
            for (int k = 0; k < had && j < 0; k++) if (before[k] != null && sameChip(before[k], chips[i])) j = k;
            if (j >= 0 && trayShown) {
                // (from where it is drawn, at the speed it had: a chip still moving goes on, never stops a frame)
                chipDX[i].snap(beforeX[j] - slotX(i)); chipDX[i].velocity = beforeVX[j]; chipDX[i].to(0);
                chipDY[i].snap(beforeY[j] - slotY(i)); chipDY[i].velocity = beforeVY[j]; chipDY[i].to(0);
            } else { chipDX[i].snap(0); chipDY[i].snap(0); }
        }
        for (int i = 0; i < had; i++) before[i] = null;
        count = Integer.toString(chipCount);
        if (selected >= chipCount) select(chipCount - 1);
        sheetTo();
        invalidate();
    }

    private static boolean sameChip(Tile a, Tile b) {
        return a == b || (a.title != null && a.title.equals(b.title) && (a.subtitle == null ? b.subtitle == null : a.subtitle.equals(b.subtitle)));
    }

    /** the sheet's height goes to what it holds now (on its spring while it shows) */
    private void sheetTo() {
        if (trayShown && sheet.value > 0.01f) sheetH.to(sheetHeight()); else sheetH.snap(sheetHeight());
    }

    /** the tray comes out; side: -1/1 the edge a swipe came from (its chips come from there), 0 from below */
    public void showTray(int side) {
        if (!trayShown) { sheetAt = SystemClock.elapsedRealtimeNanos(); traySide = side; sheetH.snap(sheetHeight()); }
        trayShown = true;
        sheet.to(1);
        trayScrim.to(1);
        invalidate();
    }

    /** the pad's selection (-1: none, as for touch) */
    public void select(int i) {
        selected = i;
        sheetTo();	// (the pad's keys under the chips only while it holds the tray)
        if (i < 0) { ringIn.to(0); invalidate(); return; }
        chipRect(i, 0);
        float x = (slot[0] + slot[2]) / 2, y = (slot[1] + slot[3]) / 2;
        if (ringIn.value < 0.01f) { ringX.snap(x); ringY.snap(y); } else { ringX.to(x); ringY.to(y); }
        ringIn.to(1);
        invalidate();
    }

    public void hideTray() { trayShown = false; sheet.to(0); trayScrim.to(0); ringIn.to(0); slotOpen.to(0); invalidate(); }

    public boolean trayShown() { return trayShown; }

    /** the chip under (x, y) on the shown tray, or -1 */
    public int chipAt(float x, float y) {
        if (!trayShown) return -1;
        for (int i = 0; i < chipCount; i++) {
            chipRect(i, 0);
            if (x >= slot[0] && x <= slot[2] && y >= slot[1] && y <= slot[3]) return i;
        }
        return -1;
    }

    /** the tray sheet's top edge at rest (pixels): taps above it put the tray away */
    public float sheetTop() { return getHeight() - farInset - sheetHeight(); }

    /** nothing shows: no card, no handle, no glow, no tray */
    public boolean idle() {
        return card == CARD_OFF && !trayShown && sheet.value < 0.001f && trayScrim.value < 0.001f && handleIn.value < 0.01f && glow.value < 0.01f
                && scrim.value < 0.01f && tvHint.value < 0.01f && !moving();
    }

    // ---- layout --------------------------------------------------------------------------------------------------------

    private int rows() { return Math.max(1, (Math.min(chipCount + 1, MAX_CHIPS) + 1) / 2); }

    private float sheetHeight() {
        float dp = d.dp;
        // (the pad's keys have a line under the chips while it holds the tray; a touch's tray has none: no empty band)
        return (HEADER_H + rows() * (CHIP_H + CHIP_GAP) + SHEET_MARGIN + (selected >= 0 ? HINT_H : 0)) * dp;
    }

    /** slot i's left edge and top in the sheet (px from the screen's left, from the sheet's top) */
    private float slotX(int i) { float m = SHEET_MARGIN * d.dp; return m + (i % 2) * ((getWidth() - 3 * m) / 2 + m); }
    private float slotY(int i) { return (HEADER_H + (i / 2) * (CHIP_H + CHIP_GAP)) * d.dp; }

    /**
     * chip i's rectangle into slot[] (l, t, r, b): at rest, or where it is drawn while the sheet and the chips move
     * (drawTop set); shift 0..1 moves it towards slot i+1 (a slot opening at 0)
     */
    private void chipRect(int i, float shift) {
        float dp = d.dp, w = getWidth(), m = SHEET_MARGIN * dp, colW = (w - 3 * m) / 2;
        boolean drawn = !Float.isNaN(drawTop);
        float top = drawn ? drawTop : sheetTop();
        float ax = slotX(i), ay = top + slotY(i);
        if (shift > 0) {
            ax += (slotX(i + 1) - ax) * shift;
            ay += (top + slotY(i + 1) - ay) * shift;
        }
        if (drawn && i < MAX_CHIPS) { ax += chipDX[i].value; ay += chipDY[i].value; }
        slot[0] = ax; slot[1] = ay; slot[2] = ax + colW; slot[3] = ay + CHIP_H * dp;
    }

    // ---- drawing -------------------------------------------------------------------------------------------------------

    private boolean moving() {
        return handleX.moving() || handleIn.moving() || handleMorph.moving() || cx.moving() || cy.moving() || scale.moving()
                || corner.moving() || scrim.moving() || cardIn.moving() || toChip.moving() || tilt.moving() || glow.moving()
                || tvHint.moving() || sheet.moving() || slotOpen.moving() || ringX.moving() || ringY.moving() || ringIn.moving()
                || sheetH.moving() || trayScrim.moving() || chipsMoving();
    }

    private boolean chipsMoving() {
        for (int i = 0; i < MAX_CHIPS; i++) if (chipDX[i].moving() || chipDY[i].moving()) return true;
        return false;
    }

    @Override
    protected void onDraw(Canvas c) {
        long now = SystemClock.elapsedRealtimeNanos();
        float dt = lastFrame == 0 ? 0f : (now - lastFrame) / 1e9f;
        lastFrame = now;
        boolean moving = handleX.step(dt) | handleIn.step(dt) | handleMorph.step(dt) | cx.step(dt) | cy.step(dt)
                | scale.step(dt) | corner.step(dt) | scrim.step(dt) | cardIn.step(dt) | toChip.step(dt) | tilt.step(dt)
                | glow.step(dt) | tvHint.step(dt) | sheet.step(dt) | slotOpen.step(dt) | ringX.step(dt) | ringY.step(dt)
                | ringIn.step(dt) | sheetH.step(dt) | trayScrim.step(dt);
        for (int i = 0; i < MAX_CHIPS; i++) moving |= chipDX[i].step(dt) | chipDY[i].step(dt);
        float trayT = (now - sheetAt) / 1e6f / Math.max(Spring.durationScale, 1e-3f);	// (ms since the tray came out)
        boolean stagger = trayShown && Spring.durationScale > 0f && trayT < STAGGER_MS * MAX_CHIPS + 600;
        moving |= stagger;

        // a card's journey ends: out of sight, at full size again, inside its chip
        if (card == CARD_OUT && ((!cy.moving() && !cx.moving()) || outOfSight())) { card = CARD_OFF; scrimHeld = true; moving = true; }
        if (scrimHeld) {
            // (out: the scrim goes once the app has left this screen)
            if (taskShown(now)) { scrimHeld = false; scrim.to(0); }
            moving = true;
        }
        if (card == CARD_BACK && !scale.moving() && !cx.moving() && !cy.moving()) { card = CARD_OFF; scrim.snap(0); }
        if (card == CARD_IN && !scale.moving() && !cy.moving()) {
            scrim.snap(0);
            // (landed: it gives way to the app once the app is here)
            if (!taskShown(now)) moving = true;
            else if (cardIn.target != 0) { cardIn.set(Tokens.EFFECTS_DEFAULT); cardIn.to(0); moving = true; } else if (!cardIn.moving()) card = CARD_OFF;
        }
        if (card == CARD_CHIP && !toChip.moving()) card = CARD_OFF;
        if (card == CARD_VANISH && !cardIn.moving()) card = CARD_OFF;

        drawScrim(c);
        drawGlow(c);
        drawTop = getHeight() - farInset - sheetH.value;	// (the chips and the card's way into one: where the sheet is drawn)
        drawTrayScrim(c);
        drawTray(c, trayT);
        drawCard(c);
        drawTop = Float.NaN;
        drawTv(c);
        drawHandle(c);

        if (moving) postInvalidateOnAnimation();
        else {
            lastFrame = 0;
            if (listener != null && idle()) post(tellIdle);
        }
    }

    /** the thrown card has left this screen entirely */
    private boolean outOfSight() {
        float half = getHeight() * scale.value / 2, halfW = getWidth() * scale.value / 2;
        if (cx.value + halfW < 0 || cx.value - halfW > getWidth()) return true;	// (out through a side: the TV)
        return hinge == EdgeGesture.HINGE_TOP ? cy.value + half < 0 : cy.value - half > getHeight();
    }

    private void tellIdle() { if (listener != null && idle()) listener.idle(this); }

    /** how strong the scrim behind the card is drawn now (0..1; the checks ask) */
    float scrimShown() {
        float a = scrim.value;
        // (a card going back: the scrim goes as the card covers the screen again, over its last 6% of growth)
        if (card == CARD_BACK) a *= Math.max(0f, Math.min(1f, (1f - scale.value) / 0.06f));
        // (a card thrown in: over the last 30% of its growth, a short one, so never in a single step)
        if (card == CARD_IN) a *= Math.max(0f, Math.min(1f, (1f - scale.value) / 0.3f));
        return a;
    }

    /** the scrim behind the tray sheet: M3 modal sheet scrim, 32% at rest, on the slow effects spring as the sheet comes */
    static final float TRAY_SCRIM = 0.32f;
    float trayScrimShown() { return TRAY_SCRIM * Math.max(0f, Math.min(1f, trayScrim.value)); }

    /** a scrim over what is under the tray (a modal sheet: a tap above it puts it away): the grid's labels the sheet
     *  cuts through read as behind it, not as cut */
    private void drawTrayScrim(Canvas c) {
        float a = trayScrimShown();
        if (a <= 0.004f) return;
        d.fill.setColor(Draw.withAlpha(d.t.scrim, a));
        c.drawRect(0, 0, getWidth(), getHeight(), d.fill);
    }

    private void drawScrim(Canvas c) {
        float a = scrimShown();
        if (a <= 0.004f) return;
        d.fill.setColor(Draw.withAlpha(d.t.surfaceDim, Math.min(1f, a) * 0.92f));
        c.drawRect(0, 0, getWidth(), getHeight(), d.fill);
    }

    private void drawGlow(Canvas c) {
        float a = Math.min(1f, glow.value);
        if (a <= 0.004f) return;
        float w = getWidth(), y = hingeY(), gh = GLOW_H * d.dp;
        glowPaint.setAlpha(Math.round(255 * a));
        if (hinge == EdgeGesture.HINGE_TOP) d.unit(c, glowPaint, 0, y, w, y + gh);
        else d.unit(c, glowPaint, 0, y, w, y - gh);
        // the edge light: a pill along the hinge edge
        float lw = w * (0.3f + 0.6f * a), lh = 4 * d.dp, ly = hinge == EdgeGesture.HINGE_TOP ? y + 3 * d.dp : y - 3 * d.dp - lh;
        d.round(c, (w - lw) / 2, ly, (w + lw) / 2, ly + lh, Tokens.PILL, Draw.withAlpha(d.t.primary, a));
    }

    private void drawHandle(Canvas c) {
        float a = Math.min(1f, handleIn.value);
        if (a <= 0.01f || card == CARD_OUT || card == CARD_CHIP) return;
        float dp = d.dp, p = handleMorph.value;
        float r = (HANDLE_R + (COOKIE_R - HANDLE_R) * Math.max(0f, Math.min(1.2f, p))) * dp;
        float y = hinge == EdgeGesture.HINGE_TOP ? hingeY() + (10 + 8 * p) * dp : hingeY() - (10 + 8 * p) * dp;
        float stretch = HANDLE_STRETCH + (1f - HANDLE_STRETCH) * Math.max(0f, Math.min(1f, p));
        int save = c.save();
        c.translate(handleX.value, y);
        c.scale(stretch, 1f);
        d.fade = a;
        d.fill.setColor(d.f(d.t.primary));
        // (the handle is the morph's outline filled: circle to the 9-sided cookie, a quarter turn as it goes)
        Shapes.morph(handle, Shapes.CIRCLE, Shapes.COOKIE9, p, 0, 0, r, 90f * p);
        c.drawPath(handle, d.fill);
        d.fade = 1f;
        c.restoreToCount(save);
    }

    private void drawCard(Canvas c) {
        if (card == CARD_OFF || app == null) return;
        float w = getWidth(), h = getHeight(), dp = d.dp, s = scale.value, m = Math.max(0f, Math.min(1f, toChip.value));
        float l = cx.value - w * s / 2, tp = cy.value - h * s / 2, r = cx.value + w * s / 2, b = cy.value + h * s / 2;
        float rad = Math.max(0f, corner.value);
        if (m > 0) {
            // into the tray's first slot: the rectangle and its corners go to the chip's, the picture gives way to the chip
            chipRect(0, 0);
            l += (slot[0] - l) * m; tp += (slot[1] - tp) * m; r += (slot[2] - r) * m; b += (slot[3] - b) * m;
            rad += ((b - tp) / 2 - rad) * m;
        }
        d.fade = Math.min(1f, cardIn.value);
        d.shadow(c, l, tp, r, b, rad, Math.min(1f, (1f - s) * 3f) * (1f - m));
        // (the picture gives way to the chip and the chip's words come only then: never the two at once)
        float pictureA = Math.max(0f, 1f - m / 0.6f), chipA = Math.max(0f, Math.min(1f, (m - 0.4f) / 0.6f));
        if (m > 0 && chipA < 1f) {
            // (the chip's pill under the picture from the start, so the shape between the two is never empty)
            float keep = d.fade;
            d.fade = keep * Math.min(1f, m * 2f);
            d.round(c, l, tp, r, b, Tokens.PILL, d.t.surfaceContainerHighest);
            d.fade = keep;
        }
        if (pictureA > 0f) {
            float keep = d.fade;
            d.fade = keep * pictureA;
            if (app.image != null) d.art(c, app, l, tp, r, b, rad, 0);
            else {
                d.round(c, l, tp, r, b, rad, d.t.surfaceContainerHigh);
                if (appIcon != null) d.shaped(c, appIcon, (l + r) / 2, (tp + b) / 2, Math.min(r - l, b - tp) * 0.18f, Shapes.CIRCLE, Shapes.CIRCLE, 0, 0);
            }
            // heading for the other screen: an edge of primary on the card's hinge side
            float tl = Math.min(1f, Math.max(0f, tilt.value));
            if (tl > 0.01f) d.outline(c, l, tp, r, b, rad, 3 * dp, Draw.withAlpha(d.t.primary, tl));
            d.fade = keep;
        }
        // (the chip it becomes: the tray's first, with the screen it came from; else the app's icon)
        Tile chip = card == CARD_CHIP && chipCount > 0 && chips[0] != null ? chips[0] : appIcon;
        if (m > 0 && chip != null) {
            float keep = d.fade;
            if (chipA > 0f) {
                d.fade = keep * chipA;
                drawChipBody(c, chip, l, tp, r, b, 0f);
            }
            d.fade = keep;
        }
        d.fade = 1f;
    }

    private void drawTv(Canvas c) {
        float a = Math.min(1f, tvHint.value);
        if (a <= 0.01f) return;
        float dp = d.dp, h = 48 * dp, w = 112 * dp, y = getHeight() * 0.2f - h / 2; // above where the carried card rides
        float x = tvSide > 0 ? getWidth() - 24 * dp - w : 24 * dp;
        d.fade = a;
        d.round(c, x, y, x + w, y + h, Tokens.PILL, d.t.primary);
        float tw = d.width(TV, Tokens.TITLE_MEDIUM, d.medium);
        d.label(c, TV, x + (w - tw) / 2, y + h / 2 + 6 * dp, Tokens.TITLE_MEDIUM, d.medium, d.t.onPrimary);
        d.fade = 1f;
    }
    static final String TV = "To the TV", MINIMIZED = "Minimized";

    private void drawTray(Canvas c, float t) {
        float show = sheet.value;
        if (show <= 0.001f && !trayShown) return;
        float w = getWidth(), dp = d.dp, top = drawTop, bottom = getHeight() - farInset, sh = bottom - top;
        float off = sheetSlide(top, show);
        int save = c.save();
        c.translate(0, off);
        d.fade = 1f;	// (the sheet slides in opaque: what is under it never shows through, its words never over others)
        // the sheet: corners extra large on top, surface container
        float m = 8 * dp;
        d.round(c, m, top, w - m, bottom + 40 * dp, CARD_CORNER * dp, d.t.surfaceContainer);
        d.label(c, MINIMIZED, SHEET_MARGIN * dp + 8 * dp, top + 34 * dp, Tokens.TITLE_MEDIUM, d.medium, d.t.onSurface);
        float cw = d.width(count, Tokens.LABEL_LARGE, d.medium);
        d.label(c, count, w - SHEET_MARGIN * dp - 8 * dp - cw, top + 34 * dp, Tokens.LABEL_LARGE, d.medium, d.t.onSurfaceVariant);
        float keep = d.fade, open = Math.max(0f, slotOpen.value);
        if (open > 0.01f) {
            // a slot opening for the app on its way in
            chipRect(0, 0);
            d.fade = keep * Math.min(1f, open);
            d.outline(c, slot[0], slot[1], slot[2], slot[3], Tokens.PILL, 2 * dp, d.t.outline);
            d.fade = keep;
        }
        int skip = card == CARD_CHIP ? 1 : 0;		// (the first chip is the card itself, still flying in)
        for (int i = skip; i < chipCount; i++) {
            Tile tile = chips[i];
            if (tile == null) continue;
            float delay = STAGGER_MS * i, p = Spring.durationScale <= 0f ? 1f : Spring.at((t - delay) / 1000f, Tokens.EFFECTS_DEFAULT),
                    rise = Spring.durationScale <= 0f ? 1f : Spring.at((t - delay) / 1000f, Tokens.STANDARD_DEFAULT);
            chipRect(i, open);
            float dx = traySide * (1f - rise) * 32 * dp, dy = traySide == 0 ? (1f - rise) * RISE * dp : 0;
            float emph = emphasis(i);
            d.fade = keep * p;
            float g = 1f + (Tokens.FOCUS_SCALE - 1f) * emph, ccx = (slot[0] + slot[2]) / 2 + dx, ccy = (slot[1] + slot[3]) / 2 + dy;
            float hw = (slot[2] - slot[0]) / 2 * g, hh = (slot[3] - slot[1]) / 2 * g;
            drawChipBody(c, tile, ccx - hw, ccy - hh, ccx + hw, ccy + hh, emph);
            if (emph > 0.01f) d.focusRing(c, ccx - hw, ccy - hh, ccx + hw, ccy + hh, Tokens.PILL, emph * Math.min(1f, ringIn.value));
        }
        // the pad's keys while it holds the tray (Thor + R1): drawn where they apply, as the launcher's tabs are
        if (selected >= 0 && ringIn.value > 0.01f) {
            d.fade = keep * Math.min(1f, ringIn.value);
            float x = SHEET_MARGIN * dp + 8 * dp, y = bottom - 26 * dp, bh = 24 * dp;
            for (int i = 0; i < HINT_KEYS.length; i++) {
                x += d.button(c, HINT_KEYS[i], x, y, bh, d.t.surfaceContainerHighest, d.t.onSurface) + 8 * dp;
                d.label(c, HINT_WORDS[i], x, y + 5 * dp, Tokens.LABEL_LARGE, d.regular, d.t.onSurfaceVariant);
                x += d.width(HINT_WORDS[i], Tokens.LABEL_LARGE, d.regular) + 20 * dp;
            }
        }
        d.fade = 1f;
        c.restoreToCount(save);
    }

    static final String[] HINT_KEYS = { "R1", "A", "X", "B" }, HINT_WORDS = { "Next", "Open", "Close", "Keep" };

    /** how much chip i is the pad's selection (the ring springs between chips: no spring per chip) */
    private float emphasis(int i) {
        if (selected < 0 || ringIn.value <= 0.01f) return 0f;
        chipRect(i, 0);
        float x = (slot[0] + slot[2]) / 2, y = (slot[1] + slot[3]) / 2, wv = slot[2] - slot[0], hv = slot[3] - slot[1];
        float dx = Math.abs(ringX.value - x) / wv, dy = Math.abs(ringY.value - y) / hv;
        float e = Math.max(0f, 1f - Math.max(dx, dy));
        return e * Math.min(1f, ringIn.value);
    }

    /** a chip: a pill with the app's icon in a circle, its name and the screen it came from; e: its focus (0..1) */
    private void drawChipBody(Canvas c, Tile tile, float l, float tp, float r, float b, float e) {
        float dp = d.dp, h = b - tp;
        int bg = Draw.mix(d.t.surfaceContainerHighest, d.t.secondaryContainer, e);
        int fg = Draw.mix(d.t.onSurface, d.t.onSecondaryContainer, e), fg2 = Draw.mix(d.t.onSurfaceVariant, d.t.onSecondaryContainer, e);
        d.round(c, l, tp, r, b, Tokens.PILL, bg);
        float ir = Math.min(CHIP_ICON * dp, h - 12 * dp) / 2, icx = l + 10 * dp + ir, icy = (tp + b) / 2;
        // the icon morphs towards the cookie as the chip takes the focus (the launcher's own focus morph)
        d.shaped(c, tile, icx, icy, ir, Shapes.CIRCLE, Shapes.COOKIE9, e, 0);
        float tx = icx + ir + 12 * dp, tw = r - tx - 16 * dp;
        if (tw <= 8 * dp || h < 40 * dp) return;
        // (cut to the chip's width at rest, so a chip growing with its focus or morphing in is not cut again per frame)
        chipRect(0, 0);
        tw = slot[2] - slot[0] - (20 + CHIP_ICON + 12 + 16) * dp;
        d.text.setTypeface(d.medium);
        d.text.setTextSize(Tokens.LABEL_LARGE * d.sp);
        d.text.setColor(d.f(fg));
        d.textIn(c, tile, tx, icy - 2 * dp, tw);
        if (tile.subtitle != null) d.label(c, tile.subtitle, tx, icy + 16 * dp, Tokens.LABEL_MEDIUM, d.regular, fg2);
    }
}
