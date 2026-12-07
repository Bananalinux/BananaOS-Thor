package org.hypnos.thormenu;

/**
 * The pad's window chords (docs/gaming-lineage/gestures.md, "Pad"): Thor or the controller's Home held, then a D-pad
 * direction or a shoulder button. Decided in system_server, in our DeviceKeyHandler (KeyHandler.java), the only place
 * that sees every key before any window and can consume one, so no key of a chord ever reaches the game. The action
 * goes to the launcher, which does the window work (org.hypnos.launcher's Gestures/Moves).
 *
 *   modifier + L1           minimize the focused app
 *   modifier + R1           the tray, alt-tab style: R1 (or Right) steps to older chips, L1 (or Left) back, A restores
 *                           now, X closes the selected app, B puts the tray away; letting go of the modifier restores
 *                           the selected one
 *   modifier + Up / Down    the bottom screen's app up to the top screen / the top screen's app down
 *   modifier + Left         swap the two screens' apps
 *   modifier + Right        the focused app to the TV
 *
 * Thor (KEY_F24) is already consumed by KeyHandler; this class only watches its edges. While Thor is held every other
 * key is consumed, mapped or not. A chord cancels Thor's own tap (ThorMenu) and hold (the bottom screen): cancelThor().
 *
 * Home (KEYCODE_HOME) is the framework's: its down passes (PhoneWindowManager only acts on its release, or on the
 * long-press repeat: "last app"). A chord made while Home is down and before that long press consumes the rest of the
 * press (its repeats and its release), so Home neither goes home nor to the last app. After the long press has fired,
 * Home chords are off for that press and the keys pass as usual. While Home is held only mapped keys are taken.
 *
 * A key whose down was consumed has its repeats and its release consumed too, even if the modifier was let go first.
 *
 * Pure logic (no Android type), so tests/host covers it. Called on system_server's input thread: no allocation, no
 * blocking; Out must post its work elsewhere.
 */
final class Chords {
    /** the actions, as the launcher's broadcast names them (extra "do") */
    static final String MINIMIZE = "minimize", TRAY = "tray", TRAY_NEXT = "tray_next", TRAY_PREV = "tray_prev",
            TRAY_PICK = "tray_pick", TRAY_CLOSE = "tray_close", TRAY_CANCEL = "tray_cancel", TRAY_RELEASE = "tray_release",
            UP = "up", DOWN = "down", SWAP = "swap", TV = "tv";

    // android.view.KeyEvent's codes (constants of the public API, repeated so the class needs no Android)
    static final int KEYCODE_HOME = 3, DPAD_UP = 19, DPAD_DOWN = 20, DPAD_LEFT = 21, DPAD_RIGHT = 22,
            BUTTON_A = 96, BUTTON_B = 97, BUTTON_X = 99, BUTTON_L1 = 102, BUTTON_R1 = 103;

    interface Out {
        /** a chord's action for the launcher */
        void action(String what);
        /** the Thor press under way made a chord: it must not also tap (ThorMenu) or hold (the bottom screen) */
        void cancelThor();
        /** that chorded Thor press was let go (or forgotten): the launcher's swallowed tap is the one of this press only */
        default void thorReleased() { }
    }

    private static final int NONE = 0, THOR = 1, HOME = 2;

    private final Out out;
    private boolean thorDown, thorChorded, homeDown, homeChorded, homeLong;
    private int trayBy = NONE;			// the modifier that opened the tray (its release restores), NONE: closed
    private final boolean[] consumed = new boolean[512];	// a key whose down was taken: its repeats and up too

    Chords(Out out) { this.out = out; }

    /**
     * One key event. thor: it is the Thor key (KeyHandler.isThorKey); code: KeyEvent.getKeyCode(); repeat:
     * getRepeatCount(); longPress: FLAG_LONG_PRESS is set. Returns true when the key must be consumed. The Thor key
     * itself is never consumed here (KeyHandler does that and tells ThorMenu its edges).
     */
    boolean key(boolean thor, int code, boolean down, int repeat, boolean longPress) {
        if (thor) {
            if (down && repeat == 0) { thorDown = true; thorChorded = false; }
            else if (!down) {
                thorDown = false;
                release(THOR);
                if (thorChorded) { thorChorded = false; out.thorReleased(); }
            }
            return false;
        }
        if (code == KEYCODE_HOME) {
            if (down) {
                if (repeat == 0) { homeDown = true; homeChorded = false; homeLong = false; return false; }
                if (longPress && !homeChorded) homeLong = true;
                return homeChorded;
            }
            homeDown = false;
            boolean took = homeChorded;
            homeChorded = false;
            release(HOME);
            return took;
        }
        if (code < 0 || code >= consumed.length) return thorDown && down;
        if (!down) {
            if (!consumed[code]) return false;
            consumed[code] = false;
            return true;
        }
        if (repeat > 0) return consumed[code];
        int mod = thorDown ? THOR : homeDown && !homeLong ? HOME : NONE;
        if (mod == NONE) return false;
        String what = map(code, mod);
        if (what == null) {
            if (mod != THOR) return false;
            consumed[code] = true;	// (Thor held: nothing reaches the game)
            return true;
        }
        consumed[code] = true;
        if (mod == THOR && !thorChorded) { thorChorded = true; out.cancelThor(); }
        if (mod == HOME) homeChorded = true;
        out.action(what);
        return true;
    }

    /** the screen went off, or the handler restarts: forget every press under way (the tray, if open, is put away) */
    void reset() {
        if (trayBy != NONE) out.action(TRAY_CANCEL);
        if (thorChorded) out.thorReleased();
        thorDown = thorChorded = homeDown = homeChorded = homeLong = false;
        trayBy = NONE;
        java.util.Arrays.fill(consumed, false);
    }

    boolean trayOpen() { return trayBy != NONE; }

    private String map(int code, int mod) {
        if (trayBy != NONE) {
            switch (code) {
                case BUTTON_R1: case DPAD_RIGHT: return TRAY_NEXT;
                case BUTTON_L1: case DPAD_LEFT: return TRAY_PREV;
                case BUTTON_A: trayBy = NONE; return TRAY_PICK;
                case BUTTON_X: return TRAY_CLOSE;
                case BUTTON_B: trayBy = NONE; return TRAY_CANCEL;
                default: return null;
            }
        }
        switch (code) {
            case BUTTON_L1: return MINIMIZE;
            case BUTTON_R1: trayBy = mod; return TRAY;
            case DPAD_UP: return UP;
            case DPAD_DOWN: return DOWN;
            case DPAD_LEFT: return SWAP;
            case DPAD_RIGHT: return TV;
            default: return null;
        }
    }

    /** a modifier let go: the tray it opened restores its selection (unless the other modifier still holds it) */
    private void release(int mod) {
        if (trayBy != mod) return;
        trayBy = NONE;
        out.action(TRAY_RELEASE);
    }
}
