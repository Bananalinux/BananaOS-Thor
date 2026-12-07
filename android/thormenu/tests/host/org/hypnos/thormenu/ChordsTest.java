package org.hypnos.thormenu;

import java.util.ArrayList;
import java.util.List;

/**
 * The pad's window chords (Chords.java; docs/gaming-lineage/gestures.md, "Pad") on the host: every chord's action,
 * what is consumed and what passes, Thor's tap and hold cancelled by a chord (with ThorKey), the Home long-press
 * window, the tray's alt-tab flow, keys released after their modifier, repeats. Run by tests/build.sh. No framework:
 * a failed check prints and exits 1.
 */
public final class ChordsTest {
    private static int checks, failed;

    static void check(boolean ok, String what) {
        checks++;
        if (!ok) { failed++; System.out.println("FAIL: " + what); }
    }

    static final class Rec implements Chords.Out {
        final List<String> actions = new ArrayList<>();
        int cancels, releases;
        @Override public void action(String what) { actions.add(what); }
        @Override public void cancelThor() { cancels++; }
        @Override public void thorReleased() { releases++; }
        String last() { return actions.isEmpty() ? null : actions.get(actions.size() - 1); }
    }

    static final int HOME = Chords.KEYCODE_HOME, UP = Chords.DPAD_UP, DOWN = Chords.DPAD_DOWN, LEFT = Chords.DPAD_LEFT,
            RIGHT = Chords.DPAD_RIGHT, A = Chords.BUTTON_A, B = Chords.BUTTON_B, X = Chords.BUTTON_X, L1 = Chords.BUTTON_L1,
            R1 = Chords.BUTTON_R1, Y = 100, START = 108;

    static boolean thor(Chords c, boolean down) { return c.key(true, 0, down, 0, false); }
    static boolean down(Chords c, int code) { return c.key(false, code, true, 0, false); }
    static boolean up(Chords c, int code) { return c.key(false, code, false, 0, false); }
    static boolean press(Chords c, int code) { boolean d = down(c, code); boolean u = up(c, code); return d && u; }

    static void thorChords() {
        String[][] map = { { "" + L1, Chords.MINIMIZE }, { "" + UP, Chords.UP }, { "" + DOWN, Chords.DOWN },
            { "" + LEFT, Chords.SWAP }, { "" + RIGHT, Chords.TV } };
        for (String[] m : map) {
            Rec r = new Rec();
            Chords c = new Chords(r);
            check(!thor(c, true), "the Thor key is never consumed by Chords (KeyHandler does it)");
            check(press(c, Integer.parseInt(m[0])), "Thor + " + m[1] + ": both edges consumed");
            check(m[1].equals(r.last()), "Thor + key " + m[0] + " -> " + m[1] + " (got " + r.last() + ")");
            check(r.cancels == 1, m[1] + ": Thor's own tap/hold cancelled once");
            check(!thor(c, false), "Thor up passes");
            check(!press(c, Integer.parseInt(m[0])), "after Thor is let go the key is the game's again");
            check(r.actions.size() == 1, "one action per chord");
        }
        // two chords in one Thor press: one cancel
        Rec r = new Rec();
        Chords c = new Chords(r);
        thor(c, true);
        press(c, UP);
        press(c, LEFT);
        thor(c, false);
        check(r.cancels == 1 && r.actions.size() == 2, "two chords in one press, Thor cancelled once");
        // while Thor is held every key is consumed, mapped or not; an unmapped key alone does not cancel the tap
        r = new Rec();
        c = new Chords(r);
        thor(c, true);
        check(press(c, A) && press(c, Y) && press(c, START), "Thor held: unmapped keys consumed too");
        check(r.cancels == 0 && r.actions.isEmpty(), "unmapped keys under Thor: no action, the tap stays");
        thor(c, false);
        // repeats of a chord key are consumed, without a second action
        r = new Rec();
        c = new Chords(r);
        thor(c, true);
        down(c, L1);
        check(c.key(false, L1, true, 1, false) && c.key(false, L1, true, 2, true), "a chord key's repeats consumed");
        up(c, L1);
        check(r.actions.size() == 1, "repeats: no second action");
        // a key released after Thor: its release is still consumed (the game never gets a lone up)
        r = new Rec();
        c = new Chords(r);
        thor(c, true);
        down(c, DOWN);
        thor(c, false);
        check(up(c, DOWN), "a chord key let go after Thor: its up still consumed");
        check(!down(c, DOWN) && !up(c, DOWN), "and the next press is the game's");
        // no modifier: nothing taken
        r = new Rec();
        c = new Chords(r);
        for (int k : new int[] { UP, DOWN, LEFT, RIGHT, L1, R1, A, B, X }) check(!press(c, k), "no modifier: key " + k + " passes");
        check(r.actions.isEmpty(), "no modifier: no action");
    }

    static void homeChords() {
        Rec r = new Rec();
        Chords c = new Chords(r);
        check(!c.key(false, HOME, true, 0, false), "Home down passes (the framework's)");
        check(press(c, L1), "Home + L1 consumed");
        check(Chords.MINIMIZE.equals(r.last()), "Home + L1 -> minimize");
        check(c.key(false, HOME, true, 1, true), "after a chord, Home's long-press repeat is consumed (no last app)");
        check(c.key(false, HOME, false, 0, false), "after a chord, Home's release is consumed (no go home)");
        check(r.cancels == 0, "a Home chord does not cancel Thor");
        // a plain Home tap: all passes
        r = new Rec();
        c = new Chords(r);
        check(!c.key(false, HOME, true, 0, false) && !c.key(false, HOME, false, 0, false), "a Home tap passes");
        // Home held past its long press: no chord, the keys pass, the release passes
        r = new Rec();
        c = new Chords(r);
        c.key(false, HOME, true, 0, false);
        check(!c.key(false, HOME, true, 1, true), "Home's long press (last app) passes when no chord came first");
        check(!press(c, L1) && r.actions.isEmpty(), "after Home's long press: L1 is not a chord");
        check(!c.key(false, HOME, false, 0, false), "and its release passes");
        // Home held: unmapped keys pass (only Thor takes everything)
        r = new Rec();
        c = new Chords(r);
        c.key(false, HOME, true, 0, false);
        check(!press(c, A), "Home held: an unmapped key passes");
        check(!c.key(false, HOME, false, 0, false), "no chord: Home's release passes");
        // Home + Up then Home let go
        r = new Rec();
        c = new Chords(r);
        c.key(false, HOME, true, 0, false);
        down(c, UP);
        check(c.key(false, HOME, false, 0, false), "Home let go during a chord: consumed");
        check(up(c, UP), "the chord key's up after Home: consumed");
        check(Chords.UP.equals(r.last()), "Home + Up -> up");
    }

    static void tray() {
        Rec r = new Rec();
        Chords c = new Chords(r);
        thor(c, true);
        press(c, R1);
        check(Chords.TRAY.equals(r.last()) && c.trayOpen(), "Thor + R1 opens the tray");
        press(c, R1);
        check(Chords.TRAY_NEXT.equals(r.last()), "R1 again: next");
        press(c, RIGHT);
        check(Chords.TRAY_NEXT.equals(r.last()), "Right in the tray: next (not TV)");
        press(c, L1);
        check(Chords.TRAY_PREV.equals(r.last()), "L1 in the tray: previous (not minimize)");
        press(c, LEFT);
        check(Chords.TRAY_PREV.equals(r.last()), "Left in the tray: previous (not swap)");
        press(c, X);
        check(Chords.TRAY_CLOSE.equals(r.last()) && c.trayOpen(), "X closes the selected app, the tray stays");
        thor(c, false);
        check(Chords.TRAY_RELEASE.equals(r.last()) && !c.trayOpen(), "letting go of Thor restores the selection");
        check(r.cancels == 1, "the tray's press: Thor's tap cancelled once");
        // A restores at once, then letting go does nothing more
        r = new Rec();
        c = new Chords(r);
        thor(c, true);
        press(c, R1);
        press(c, A);
        check(Chords.TRAY_PICK.equals(r.last()) && !c.trayOpen(), "A in the tray: restore now");
        int n = r.actions.size();
        thor(c, false);
        check(r.actions.size() == n, "after A, letting go adds nothing");
        // B: away without restoring
        r = new Rec();
        c = new Chords(r);
        thor(c, true);
        press(c, R1);
        press(c, B);
        check(Chords.TRAY_CANCEL.equals(r.last()) && !c.trayOpen(), "B: the tray goes");
        thor(c, false);
        check(Chords.TRAY_CANCEL.equals(r.last()), "B, then Thor up: no restore");
        // opened with Home: Home's release restores and is consumed
        r = new Rec();
        c = new Chords(r);
        c.key(false, HOME, true, 0, false);
        press(c, R1);
        check(c.key(false, HOME, false, 0, false), "tray opened with Home: Home's release consumed");
        check(Chords.TRAY_RELEASE.equals(r.last()), "and it restores the selection");
        // the screen goes off with the tray open: put away
        r = new Rec();
        c = new Chords(r);
        thor(c, true);
        press(c, R1);
        c.reset();
        check(Chords.TRAY_CANCEL.equals(r.last()) && !c.trayOpen(), "reset with the tray open: put away");
        check(!press(c, UP), "after reset Thor is no longer held");
    }

    /** Chords' cancel through ThorKey: a chord press neither taps nor holds */
    static void withThorKey() {
        HostTests.FakeTime time = new HostTests.FakeTime();
        int[] taps = { 0 }, holds = { 0 };
        ThorKey key = new ThorKey(time, new ThorKey.Listener() {
            @Override public void onTap() { taps[0]++; }
            @Override public void onHold() { holds[0]++; }
        }, 2000);
        Chords c = new Chords(new Chords.Out() {
            @Override public void action(String what) { }
            @Override public void cancelThor() { key.cancel(); }
        });
        key.edge(true, ThorKey.KEY_HANDLER); thor(c, true);
        time.advance(300);
        press(c, L1);
        time.advance(3000);
        key.edge(false, ThorKey.KEY_HANDLER); thor(c, false);
        check(taps[0] == 0 && holds[0] == 0, "a chord: no ThorMenu tap and no bottom-screen hold");
        key.edge(true, ThorKey.KEY_HANDLER); thor(c, true);
        time.advance(100);
        key.edge(false, ThorKey.KEY_HANDLER); thor(c, false);
        check(taps[0] == 1, "the next plain press taps as before");
        key.edge(true, ThorKey.KEY_HANDLER);
        time.advance(2100);
        key.edge(false, ThorKey.KEY_HANDLER);
        check(holds[0] == 1, "and a plain hold holds as before");
        key.cancel();
        check(holds[0] == 1 && taps[0] == 1, "cancel with the key up does nothing");
    }

    /** the end of a chorded Thor press is told once (the launcher's swallowed tap is that press's only) */
    static void thorEnd() {
        Rec r = new Rec();
        Chords c = new Chords(r);
        thor(c, true); thor(c, false);
        check(r.releases == 0, "a plain Thor press: no chord end");
        thor(c, true); press(c, UP); press(c, DOWN);
        check(r.releases == 0, "no end while Thor is held");
        thor(c, false);
        check(r.releases == 1, "Thor let go after chords: one end");
        thor(c, true); thor(c, false);
        check(r.releases == 1, "the next plain press: none");
        thor(c, true); press(c, L1); c.reset();
        check(r.releases == 2, "a chorded press forgotten (screen off): its end too");
        c.reset();
        thor(c, false);
        check(r.releases == 2, "then nothing more");
    }

    public static void main(String[] args) {
        thorChords();
        homeChords();
        tray();
        withThorKey();
        thorEnd();
        System.out.println("ChordsTest: " + checks + " checks, " + failed + " failed");
        System.exit(failed == 0 ? 0 : 1);
    }
}
