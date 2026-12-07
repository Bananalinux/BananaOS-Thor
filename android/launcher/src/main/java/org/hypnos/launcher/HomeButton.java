package org.hypnos.launcher;

/**
 * The Thor's button under the bottom screen (KEY_F24 under LineageOS; the pad's BTN_MODE too):
 *
 *   tap   over a game: the launcher comes forward (the game keeps running behind it);
 *         in the launcher with a game behind it: back to the game
 *   hold  nothing here: over a game, the quick menu is ThorMenu's (android/thormenu), which hears the same button
 *
 * Its presses come from two places: the launcher's own window (a KeyEvent) and hypnos-hwd (Hwd: the daemon reads the
 * button's input device, since a game in front has the focus). The same press can come from both: a down while
 * already down, or an up while up, is the other one's and is dropped.
 */
final class HomeButton {
    static final int FROM_KEYS = 0, FROM_HWD = 1;
    static final long HOLD_MS = 3000;

    private static boolean down, held;
    private static final Runnable hold = () -> held = true;

    static void event(boolean isDown, int from) {
        Core.ui.post(() -> {
            if (isDown == down) return;
            down = isDown;
            if (isDown) { held = false; Core.ui.postDelayed(hold, HOLD_MS); return; }
            Core.ui.removeCallbacks(hold);
            if (!held) tap();
        });
    }

    /** the daemon's own hold (it times the button too) */
    static void held() { Core.ui.post(() -> { if (down) { Core.ui.removeCallbacks(hold); held = true; } }); }

    private static void tap() {
        if (Gestures.takeChordTap()) return; // (the press made a window chord, not a tap: gestures.md)
        if (HomeActivity.inFront()) { if (Games.running()) Games.backToGame(Core.app); return; }
        Games.toLauncher(Core.app);
    }

    private HomeButton() { }
}
