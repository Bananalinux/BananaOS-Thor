package org.hypnos.launcher;

/**
 * Host tests (a plain JVM, no Android) for the window gestures' pure parts (docs/gaming-lineage/gestures.md): the
 * edge recogniser (EdgeGesture: the strips, the grab, what a release means by position and velocity, two fingers,
 * the side swipe, what is let go to the game, which display is the other) and the tray model (Tray). sh tests/java/run.sh
 */
public final class GestureTest {
    private static int run, failed;

    private static void check(boolean ok, String what) {
        run++;
        if (!ok) { failed++; System.out.println("FAIL " + what); }
    }

    static final float DP = 2f;			// (the panels' density in the previews)
    static final int TOP_W = 1920, TOP_H = 1080, BOT_W = 1240, BOT_H = 1080;

    static EdgeGesture bottom() { EdgeGesture g = new EdgeGesture(DP).size(BOT_W, BOT_H, EdgeGesture.HINGE_TOP); g.sides = true; g.farInset = 96; return g; }
    static EdgeGesture top() { return new EdgeGesture(DP).size(TOP_W, TOP_H, EdgeGesture.HINGE_BOTTOM); }

    /** a straight drag from (x0, y0) to (x1, y1) in ms, samples every 8 ms, then (hold ms later) the release */
    static int drag(EdgeGesture g, float x0, float y0, float x1, float y1, long ms, long hold) {
        long t = 1000;
        if (!g.down(x0, y0, t)) return -1;
        int grabbed = 0;
        for (long s = 8; s <= ms; s += 8) {
            float f = s / (float) ms;
            int r = g.move(x0 + (x1 - x0) * f, y0 + (y1 - y0) * f, t + s);
            if (r == EdgeGesture.GRABBED) grabbed++;
            if (r == EdgeGesture.LET_GO) return -2;
            if (r == EdgeGesture.TRAY) return -3;
        }
        if (grabbed != 1 && g.state == EdgeGesture.CARRY) return -4;
        return g.up(x1, y1, t + ms + hold);
    }

    public static void main(String[] a) {
        strips();
        grab();
        releases();
        topScreen();
        twoFingers();
        side();
        insets();
        tray();
        chordTap();
        System.out.println("GestureTest: " + run + " checks, " + failed + " failed");
        System.exit(failed == 0 ? 0 : 1);
    }

    static void strips() {
        EdgeGesture b = bottom(), t = top();
        check(b.inHingeStrip(600, 0) && b.inHingeStrip(600, 39) && !b.inHingeStrip(600, 41), "bottom screen: the hinge strip is its top 20dp");
        check(t.inHingeStrip(900, 1079) && t.inHingeStrip(900, 1041) && !t.inHingeStrip(900, 1039), "top screen: the hinge strip is its bottom 20dp");
        check(!b.down(600, 540, 0), "a touch in the middle is never watched");
        check(!t.down(10, 540, 0), "the top screen has no side strips");
        check(b.down(5, 540, 0) && b.state == EdgeGesture.SIDE_ARMED, "bottom screen: the left side strip");
        check(b.down(1235, 540, 0) && b.traySide == 1, "bottom screen: the right side strip, from the right");
        check(!b.down(5, 1050, 0), "not in the navigation bar (far inset)");
        check(b.down(5, 10, 0) && b.state == EdgeGesture.ARMED, "the corner belongs to the hinge strip");
        check(EdgeGesture.otherDisplay(0, 0, 1) == 1 && EdgeGesture.otherDisplay(1, 0, 1) == 0, "the other screen");
        check(EdgeGesture.otherDisplay(0, 0, -1) == -1 && EdgeGesture.otherDisplay(5, 0, 1) == -1, "no other screen: -1");
    }

    static void grab() {
        EdgeGesture b = bottom();
        // a tap in the strip: the game's
        check(b.down(600, 20, 1000) && b.up(600, 21, 1080) == EdgeGesture.CANCEL, "a tap in the strip: nothing");
        // a pull of 23dp: not yet; 25dp: grabbed
        b.down(600, 20, 1000);
        check(b.move(600, 20 + 23 * DP, 1050) == EdgeGesture.NOTHING, "23dp: not grabbed");
        check(b.move(600, 20 + 25 * DP, 1060) == EdgeGesture.GRABBED && b.state == EdgeGesture.CARRY, "25dp: grabbed");
        check(b.move(600, 300, 1100) == EdgeGesture.NOTHING, "grabbed once only");
        // a drag along the edge: let go to the game
        check(drag(bottom(), 300, 20, 600, 30, 200, 0) == -2, "a drag along the edge is the game's");
        // resting before pulling: let go
        b = bottom();
        b.down(600, 20, 1000);
        check(b.move(600, 22, 1600) == EdgeGesture.LET_GO, "a finger resting 0.5 s in the strip is let go");
        // diagonal but mostly inward: grabbed
        check(drag(bottom(), 600, 20, 640, 400, 300, 200) != -2, "a mostly inward diagonal pull is a grab");
    }

    static void releases() {
        // pulled down to the middle and held still, released: cancel (no velocity, under half)
        check(drag(bottom(), 600, 20, 600, 450, 300, 200) == EdgeGesture.CANCEL, "released slowly in the upper half: cancel");
        // pulled past half, released slowly: minimize
        check(drag(bottom(), 600, 20, 600, 700, 300, 200) == EdgeGesture.MINIMIZE, "released past half: minimize");
        // a fast pull away from the hinge: minimize (fling)
        check(drag(bottom(), 600, 20, 600, 420, 120, 0) == EdgeGesture.MINIMIZE, "flicked away from the hinge: minimize");
        // pulled down then flicked back up: throw
        EdgeGesture b = bottom();
        b.down(600, 20, 1000);
        long t = 1000;
        for (int y = 30; y <= 500; y += 10) b.move(600, y, t += 8);
        check(b.heading(t) == EdgeGesture.CANCEL, "heading while resting mid-screen: cancel");
        for (int y = 500; y >= 300; y -= 25) b.move(600, y, t += 8);
        check(b.heading(t) == EdgeGesture.THROW, "heading while flicking back to the hinge: throw");
        check(b.up(600, 300, t + 4) == EdgeGesture.THROW, "flicked back towards the hinge: throw to the other screen");
        // pulled deep then carried slowly back into the hinge zone: throw
        b = bottom();
        b.down(600, 20, 1000);
        t = 1000;
        for (int y = 30; y <= 400; y += 10) b.move(600, y, t += 16);
        for (int y = 400; y >= 100; y -= 5) b.move(600, y, t += 16);
        check(b.up(600, 100, t + 300) == EdgeGesture.THROW, "carried back to the hinge and let go: throw");
        // a short pull let go at once near the hinge: cancel, not throw
        check(drag(bottom(), 600, 20, 600, 90, 200, 300) == EdgeGesture.CANCEL, "a short pull let go: cancel (not a throw)");
        // the other screen off: a throw is a cancel
        b = bottom();
        b.other = false;
        b.down(600, 20, 1000);
        t = 1000;
        for (int y = 30; y <= 500; y += 10) b.move(600, y, t += 8);
        for (int y = 500; y >= 300; y -= 25) b.move(600, y, t += 8);
        check(b.up(600, 300, t + 4) == EdgeGesture.CANCEL, "no other screen: no throw");
        // a sideways flick with a TV: TV; without: not TV
        b = bottom();
        b.tv = true;
        b.down(600, 20, 1000);
        t = 1000;
        for (int y = 30; y <= 400; y += 10) b.move(600, y, t += 16);
        for (int x = 600; x <= 1100; x += 50) b.move(x, 400, t += 8);
        check(b.up(1100, 400, t + 4) == EdgeGesture.TV, "a sideways flick with a TV: to the TV");
        b = bottom();
        b.down(600, 20, 1000);
        t = 1000;
        for (int y = 30; y <= 400; y += 10) b.move(600, y, t += 16);
        for (int x = 600; x <= 1100; x += 50) b.move(x, 400, t += 8);
        check(b.up(1100, 400, t + 4) != EdgeGesture.TV, "no TV: never TV");
        // the finger rests before letting go: the velocity is gone
        check(drag(bottom(), 600, 20, 600, 420, 120, 150) == EdgeGesture.CANCEL, "a flick that stops before the release: no fling");
    }

    static void topScreen() {
        // the top screen's hinge is its bottom edge: pulling up lifts, flicking down throws to the bottom screen
        EdgeGesture t = top();
        check(t.down(900, 1070, 1000), "top: the hinge strip at its bottom");
        check(t.move(900, 1070 - 25 * DP, 1050) == EdgeGesture.GRABBED, "top: pulled up 25dp, grabbed");
        long ms = 1050;
        for (int y = 1000; y >= 600; y -= 10) t.move(900, y, ms += 8);
        check(t.lift() > 0.9f, "top: lift grows with the pull (" + t.lift() + ")");
        check(t.vAway(ms) > 0, "top: velocity away from the hinge is upwards");
        for (int y = 600; y <= 800; y += 25) t.move(900, y, ms += 8);
        check(t.up(900, 800, ms + 4) == EdgeGesture.THROW, "top: flicked back down, to the bottom screen");
        check(drag(top(), 900, 1070, 900, 300, 300, 200) == EdgeGesture.MINIMIZE, "top: carried past half upwards: minimize");
        check(EdgeGesture.scale(0) == 1f && Math.abs(EdgeGesture.scale(1) - EdgeGesture.MIN_SCALE) < 1e-6, "the card's scale from 1 to MIN_SCALE");
    }

    static void twoFingers() {
        EdgeGesture b = bottom();
        b.down(500, 20, 1000);
        b.pointerDown(700, 25, 1100);
        long t = 1100;
        for (int y = 30; y <= 300; y += 10) b.move(500, y, t += 8);
        check(b.up(500, 300, t + 200) == EdgeGesture.SWAP, "two fingers from the hinge: swap");
        b = bottom();
        b.down(500, 20, 1000);
        b.pointerDown(700, 25, 1400);
        t = 1400;
        for (int y = 30; y <= 300; y += 10) b.move(500, y, t += 8);
        check(b.up(500, 300, t + 200) != EdgeGesture.SWAP, "a second finger too late: not a swap");
        b = bottom();
        b.down(500, 20, 1000);
        b.pointerDown(700, 400, 1100);
        check(!b.twoFingers, "a second finger outside the strip: not a swap");
        b = bottom();
        b.down(500, 20, 1000);
        b.pointerDown(700, 25, 1050);
        check(b.up(500, 22, 1100) == EdgeGesture.CANCEL, "two fingers that never pull: cancel");
    }

    static void side() {
        check(drag(bottom(), 5, 600, 120, 610, 150, 0) == -3, "a swipe in from the left edge: the tray");
        EdgeGesture b = bottom();
        check(drag(b, 1235, 600, 1100, 600, 150, 0) == -3 && b.traySide == 1, "from the right edge: the tray, from the right");
        check(drag(bottom(), 5, 300, 15, 600, 150, 0) == -2, "a vertical drag on the side edge: the game's");
        check(drag(bottom(), 5, 600, 70, 600, 900, 0) == -2, "too slow a side swipe: let go");
    }

    static void insets() {
        // a status bar on the bottom screen's hinge edge (if Android 17 shows one there): the strip goes under it
        EdgeGesture b = bottom();
        b.hingeInset = 48;
        check(!b.inHingeStrip(600, 20) && b.inHingeStrip(600, 50) && !b.inHingeStrip(600, 90), "the strip sits under a status bar");
        check(b.stripTop() == 48 && b.stripBottom() == 88, "strip bounds for Gestures' window");
        // the top screen with its navigation bar shown (persist.hypnos.navbar=shown): above it
        EdgeGesture t = top();
        t.hingeInset = 96;
        check(!t.inHingeStrip(900, 1070) && t.inHingeStrip(900, 970), "the strip sits above a navigation bar");
    }

    static void tray() {
        Tray t = new Tray();
        check(t.isEmpty() && t.selection() == null && t.selectedIndex() == -1, "empty tray: no selection");
        t.next(); t.prev();
        check(t.selection() == null, "stepping an empty tray does nothing");
        t.add(1, "a", "A", 0, 10);
        t.add(2, "b", "B", 1, 20);
        t.add(3, "c", "C", 0, 30);
        check(t.size() == 3 && t.get(0).taskId == 3 && t.get(2).taskId == 1, "newest first");
        t.add(1, "a", "A", 1, 40);
        check(t.size() == 3 && t.get(0).taskId == 1 && t.get(0).display == 1, "minimized again: to the front, its new screen");
        for (int i = 10; i < 20; i++) t.add(i, "p" + i, "P" + i, 0, i);
        check(t.size() == Tray.MAX && t.get(0).taskId == 19 && t.find(1) == null, "at most MAX, the oldest drop off");
        t = new Tray();
        for (int i = 1; i <= 4; i++) t.add(i, "p", "P", 0, i);	// (4 3 2 1)
        t.open();
        check(t.selection().taskId == 4, "open: the newest selected");
        t.next(); t.next();
        check(t.selection().taskId == 2, "next, next: two older");
        t.next(); t.next();
        check(t.selection().taskId == 4, "next past the oldest: round to the newest");
        t.prev();
        check(t.selection().taskId == 1, "prev from the newest: round to the oldest");
        t.remove(1);
        check(t.selection() != null && t.selection().taskId == 2, "the selected chip removed: the one before it (the last)");
        t.open(); t.next();	// (3 selected)
        t.remove(4);
        check(t.selection().taskId == 3, "a chip before the selection removed: the selection stays on its chip");
        t.add(7, "q", "Q", 0, 50);
        check(t.selection().taskId == 7, "adding selects the new chip");
        int gone = t.prune(new int[] { 7, 2, 99 }, 3);
        check(gone == 1 && t.size() == 2 && t.find(3) == null, "prune: tasks the system no longer has go");
        check(t.prune(new int[0], 0) == 2 && t.isEmpty(), "prune with no recents: all go");
        check(t.remove(42) == null, "removing an unknown task: null");
    }

    /** a Thor chord swallows the tap of its own press, never a later one's */
    static void chordTap() {
        final long HOLD = 3000;	// (ThorButton.HOLD_MS)
        ChordTap c = new ChordTap();
        check(!c.take(1000, HOLD), "no chord: a tap is a tap");
        c.chord(1000);
        check(c.take(1400, HOLD), "the chord's own press, its tap while still held or just let go: swallowed");
        check(!c.take(1500, HOLD), "only once");
        c.chord(2000);
        c.released(2300);
        check(c.take(2300 + ChordTap.GRACE_MS, HOLD), "the tap arriving within the grace after the release: swallowed");
        c.chord(5000);
        c.released(5200);
        check(!c.take(5200 + ChordTap.GRACE_MS + 1, HOLD), "a tap after the grace is a later press's: a tap");
        c.chord(10_000);
        check(!c.take(10_000 + HOLD + ChordTap.GRACE_MS + 1, HOLD), "no end told: past the longest tap press, a tap");
        c.chord(20_000);
        c.released(20_100);
        c.chord(20_200);
        check(c.take(25_000, HOLD) == false, "a new chord press restarts the clock; long after it, a tap");
        c.released(30_000);
        check(!c.take(30_001, HOLD), "an end with nothing pending does nothing");
    }
}
