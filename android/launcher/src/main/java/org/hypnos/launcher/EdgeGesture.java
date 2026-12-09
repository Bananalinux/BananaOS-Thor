package org.hypnos.launcher;

/**
 * The touch gestures of one screen (docs/gaming-lineage/gestures.md, "Touch"), as pure logic: where a touch must
 * start, when it becomes a gesture, and what its release means. Gestures.java feeds it the touches its edge strips
 * receive (in the display's pixels, with their times) and acts on what it says; tests/java covers it on a PC.
 *
 *   the hinge strip   EDGE dp along the edge that faces the other screen (the top screen's bottom edge, the bottom
 *                     screen's top edge), inside any system bar there (hingeInset). A finger that lands in it and
 *                     pulls away from the hinge by GRAB dp picks the app up (GRABBED: from here the touch is taken
 *                     from the game). A tap there, a drag along the edge, or a finger resting longer than ARM_MS
 *                     before it pulls is let go (LET_GO): the game keeps its touch.
 *   while carrying    heading() says what a release would do now; the release says it for good:
 *                       sideways flick with a TV connected     TV
 *                       flick towards the hinge, or back in the hinge strip (THROW_ZONE)     THROW (other screen)
 *                       flick away from the hinge, or past half the screen                     MINIMIZE
 *                       anything else                                                          CANCEL
 *   two fingers       a second finger landing in the hinge strip within SECOND_MS: the release is SWAP (if the
 *                     pull reached GRAB) or CANCEL.
 *   the side strips   (only on the screen that holds the tray) SIDE dp at the left and right edges: a swipe inward
 *                     by GRAB dp within SIDE_MS opens the tray (TRAY, at once); a vertical drag is let go.
 *
 * No allocation: the velocity comes from a small ring of the last samples. Times are milliseconds.
 */
final class EdgeGesture {
    // ---- tuning (dp, dp/s, ms) -----------------------------------------------------------------------------------
    static final float EDGE = 20, SIDE = 16, GRAB = 24, SLOP = 8, FLING = 700;
    static final long ARM_MS = 500, SECOND_MS = 250, SIDE_MS = 400, VELOCITY_MS = 100;
    /** how far into the screen (as a part of its depth) a release still counts as "back at the hinge" */
    static final float THROW_ZONE = 0.12f;
    /** past this part of the screen's depth a slow release minimizes */
    static final float MINIMIZE_DEPTH = 0.5f;
    /** the card's scale at full lift */
    static final float MIN_SCALE = 0.42f;

    /** which edge of this screen faces the hinge */
    static final int HINGE_TOP = 0, HINGE_BOTTOM = 1;
    /** results: of move() (NOTHING, GRABBED, LET_GO, TRAY) and of up()/heading() (CANCEL, THROW, MINIMIZE, TV, SWAP) */
    static final int NOTHING = 0, GRABBED = 1, LET_GO = 2, TRAY = 3, CANCEL = 4, THROW = 5, MINIMIZE = 6, TV = 7, SWAP = 8;
    /** state */
    static final int IDLE = 0, ARMED = 1, CARRY = 2, SIDE_ARMED = 3;

    final float dp;
    int width, height, hinge;
    /** a system bar's thickness on the hinge side (the strip sits inside it), and at the far side */
    float hingeInset, farInset;
    /** this screen has the side strips (the tray's screen), a TV is connected, the other screen is on */
    boolean sides, tv, other = true;

    int state = IDLE;
    boolean twoFingers;
    float x0, y0, x, y;
    /** the deepest the finger has been (pixels from the hinge edge) */
    float deepest;
    long t0;
    /** the side a tray swipe came from: -1 left, 1 right */
    int traySide;

    private static final int RING = 8;
    private final float[] rx = new float[RING], ry = new float[RING];
    private final long[] rt = new long[RING];
    private int head, count;

    EdgeGesture(float density) { dp = density; }

    /** the screen's size in pixels and its hinge side */
    EdgeGesture size(int w, int h, int hingeSide) { width = w; height = h; hinge = hingeSide; return this; }

    // ---- where touches may start ------------------------------------------------------------------------------------

    /** the hinge strip's top and bottom (pixels): Gestures places its window there */
    float stripTop() { return hinge == HINGE_TOP ? hingeInset : height - hingeInset - EDGE * dp; }
    float stripBottom() { return stripTop() + EDGE * dp; }

    boolean inHingeStrip(float px, float py) { return py >= stripTop() && py <= stripBottom() && px >= 0 && px <= width; }

    boolean inSideStrip(float px, float py) {
        if (!sides || inHingeStrip(px, py)) return false;
        float top = hinge == HINGE_TOP ? stripBottom() : farInset, bottom = hinge == HINGE_TOP ? height - farInset : stripTop();
        return py >= top && py <= bottom && (px <= SIDE * dp || px >= width - SIDE * dp);
    }

    /** distance from the hinge edge (the strip's outer side), pixels: grows as the finger goes into the screen */
    float depth(float py) { return hinge == HINGE_TOP ? py - hingeInset : height - hingeInset - py; }

    // ---- the touch ---------------------------------------------------------------------------------------------------

    /** a first finger down; true: it is watched (it landed in a strip) */
    boolean down(float px, float py, long t) {
        reset();
        if (inHingeStrip(px, py)) state = ARMED;
        else if (inSideStrip(px, py)) { state = SIDE_ARMED; traySide = px < width / 2f ? -1 : 1; }
        else return false;
        x0 = x = px; y0 = y = py; t0 = t;
        sample(px, py, t);
        return true;
    }

    /** another finger down while watching: two fingers in the hinge strip, soon enough, make a swap */
    void pointerDown(float px, float py, long t) {
        if (state == ARMED && t - t0 <= SECOND_MS && inHingeStrip(px, py)) twoFingers = true;
    }

    /** the (first) finger moved: NOTHING, GRABBED (take the touch from the game now), LET_GO, or TRAY */
    int move(float px, float py, long t) {
        x = px; y = py;
        sample(px, py, t);
        float pull = depth(py) - depth(y0), along = Math.abs(px - x0);
        switch (state) {
            case ARMED:
                if (pull >= GRAB * dp && pull >= along * 0.6f) { state = CARRY; return GRABBED; }
                if ((along > 3 * SLOP * dp && along > pull) || (t - t0 > ARM_MS && pull < SLOP * dp)) { state = IDLE; return LET_GO; }
                return NOTHING;
            case SIDE_ARMED: {
                float in = traySide < 0 ? px - x0 : x0 - px, vert = Math.abs(py - y0);
                if (in >= GRAB * dp && in >= vert) { state = IDLE; return TRAY; }
                if (vert > 3 * SLOP * dp || t - t0 > SIDE_MS) { state = IDLE; return LET_GO; }
                return NOTHING;
            }
            default:
                return NOTHING;
        }
    }

    /** every finger up: the outcome (CANCEL also when nothing was grabbed: the touch was the game's) */
    int up(float px, float py, long t) {
        x = px; y = py;
        sample(px, py, t);
        int r = state == CARRY ? decide(t) : CANCEL;
        state = IDLE;
        return r;
    }

    void cancel() { state = IDLE; }

    // ---- while carrying ----------------------------------------------------------------------------------------------

    /** what a release now would do */
    int heading(long t) { return state == CARRY ? decide(t) : CANCEL; }

    /** how far the app is lifted, 0 (in place) to 1 (fully a card): the pull over a third of the screen's depth */
    float lift() {
        float p = (depth(y) - depth(y0)) / (height / 3f);
        return p < 0 ? 0 : p > 1 ? 1 : p;
    }

    /** the card's scale for a lift */
    static float scale(float lift) { return 1f - (1f - MIN_SCALE) * lift; }

    /** velocity away from the hinge (pixels/s; negative: towards it) and sideways, over the last VELOCITY_MS */
    float vAway(long t) { float v = velocity(t, false); return hinge == HINGE_TOP ? v : -v; }
    float vSide(long t) { return velocity(t, true); }

    private int decide(long t) {
        if (twoFingers) return other ? SWAP : CANCEL;
        float fling = FLING * dp, va = vAway(t), vs = vSide(t), d = depth(y);
        if (tv && Math.abs(vs) > fling && Math.abs(vs) > 1.2f * Math.abs(va)) return TV;
        // (back at the hinge only counts after a real pull: a short pull let go at once is a cancel, not a throw)
        boolean back = d <= THROW_ZONE * height && deepest >= 2 * THROW_ZONE * height;
        if (other && (va < -fling || back)) return THROW;
        if (va > fling || d > MINIMIZE_DEPTH * height) return MINIMIZE;
        return CANCEL;
    }

    /** the screen a thrown app goes to: the other panel, or -1 when there is none (one panel off) */
    static int otherDisplay(int from, int top, int bottom) {
        if (top < 0 || bottom < 0) return -1;
        return from == top ? bottom : from == bottom ? top : -1;
    }

    // ---- velocity ----------------------------------------------------------------------------------------------------

    private void reset() { state = IDLE; twoFingers = false; head = count = 0; traySide = 0; deepest = 0; }

    private void sample(float px, float py, long t) {
        deepest = Math.max(deepest, depth(py));
        rx[head] = px; ry[head] = py; rt[head] = t;
        head = (head + 1) % RING;
        if (count < RING) count++;
    }

    /** from the oldest sample within VELOCITY_MS of the newest to the newest; 0 if the finger rested */
    private float velocity(long t, boolean sideways) {
        if (count < 2) return 0;
        int newest = (head - 1 + RING) % RING;
        if (t - rt[newest] > VELOCITY_MS) return 0;
        int oldest = newest;
        for (int i = 1; i < count; i++) {
            int k = (newest - i + RING) % RING;
            if (rt[newest] - rt[k] > VELOCITY_MS) break;
            oldest = k;
        }
        long dt = rt[newest] - rt[oldest];
        if (dt <= 0) return 0;
        float d = sideways ? rx[newest] - rx[oldest] : ry[newest] - ry[oldest];
        return d * 1000f / dt;
    }
}
