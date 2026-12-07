package org.hypnos.launcher;

/**
 * The Thor button (the AYN key under the bottom screen: KEY_F24 on gpio-keys; hypnos-hwd calls it "home" in its
 * EVENT home lines) and the pad's mode button (BTN_MODE), as seen by the launcher. Not the pad's Home key: that one
 * is Android's HOME (KEY_HOME, hardware/ayn's key layout), which the system handles and which reaches the launcher as
 * a HOME intent (HomeActivity.onNewIntent: pressed again at Home, back to the game).
 *
 *   tap   over a game: the launcher comes forward (the game keeps running behind it);
 *         in the launcher with a game behind it: back to the game
 *   hold  nothing here
 *
 * The Thor button is ThorMenu's whenever ThorMenu is installed (its quick menu opens on a tap,
 * docs/gaming-lineage/thormenu.md): the launcher then leaves it alone (Core.thorMenu), or one tap would open the menu
 * and bring the launcher over the game at once. The mode button reaches the launcher only while the launcher has the
 * focus (over a game it is the game's), so it always acts.
 *
 * Its presses come from two places: the launcher's own window (a KeyEvent) and hypnos-hwd (Hwd: the daemon reads the
 * button's input device, since a game in front has the focus). The same press can come from both: a down while
 * already down, or an up while up, is the other one's and is dropped.
 */
final class ThorButton {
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

    /**
     * a press that ends without being one: the daemon's connection ended (hypnos-hwd restarted: the press it saw go
     * down won't be seen going up, and the button would stay "down", so that the next press's down was dropped and its
     * tap lost), or Android cancelled the key (the window lost the focus mid-press). Forgotten, without a tap.
     */
    static void forget() { Core.ui.post(() -> { if (down) { down = false; Core.ui.removeCallbacks(hold); } }); }

    /** the daemon's own hold (it times the button too) */
    static void held() { Core.ui.post(() -> { if (down) { Core.ui.removeCallbacks(hold); held = true; } }); }

    private static void tap() {
        if (Gestures.takeChordTap()) return; // (the press made a window chord, not a tap: gestures.md)
        if (HomeActivity.inFront()) { if (Games.running()) Games.backToGame(Core.app); return; }
        Games.toLauncher(Core.app);
    }

    private ThorButton() { }
}
