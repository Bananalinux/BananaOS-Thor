package org.hypnos.launcher;

import android.app.Activity;
import android.app.ActivityManager;
import android.util.Log;
import android.view.KeyEvent;

/**
 * The keys the activities take before their views: the Thor button (the AYN key under the bottom screen: gpio-keys'
 * KEY_F24, taken by scan code) and the pad's mode button, both handed to ThorButton; B at Home's root; Select. The
 * pad's Home key is not here: it is Android's HOME and comes as an intent (HomeActivity.onNewIntent). Everything else
 * goes to the views as Android key codes; the sticks and the hat reach them as D-pad keys (ViewRootImpl turns joystick
 * motion into DPAD events for views that don't take it).
 */
final class Keys {
    static final int KEY_F24 = 194, BTN_MODE = 316;

    /**
     * A held button's repeats (Android repeats any held key), taken and dropped for the pad's buttons: A, B, X, Y, the
     * shoulders, Start and Select act once per press. Without this a held A started a game twice, a held X on the
     * bottom screen's Apps pinned and unpinned an app over and over. The d-pad's repeats go on (moving along a shelf).
     */
    static boolean repeat(KeyEvent e) {
        return e.getRepeatCount() > 0 && (KeyEvent.isGamepadButton(e.getKeyCode()) || e.getKeyCode() == KeyEvent.KEYCODE_DPAD_CENTER);
    }

    /** true: taken (the Thor button or the mode button, handed to ThorButton) */
    static boolean key(KeyEvent e) {
        int sc = e.getScanCode();
        // (the Thor button is ThorMenu's when it is installed: passed on; its key handler takes it before any window)
        boolean thor = sc == KEY_F24 && !Core.thorMenu;
        boolean mode = sc == BTN_MODE || e.getKeyCode() == KeyEvent.KEYCODE_BUTTON_MODE;
        if (!thor && !mode) return false;
        if (e.getRepeatCount() > 0) return true;
        if (e.getAction() == KeyEvent.ACTION_DOWN) ThorButton.event(true, ThorButton.FROM_KEYS);
        else if (e.getAction() == KeyEvent.ACTION_UP) {
            // (a cancelled up, the focus gone mid-press, is no tap: as Keys.back)
            if (e.isCanceled()) ThorButton.forget(); else ThorButton.event(false, ThorButton.FROM_KEYS);
        }
        return true;
    }

    /**
     * B (or Back) at Home's root, where the views had no use for it: back to the game running behind the launcher, as
     * the pad's Home key does when pressed again at Home (docs/gaming-lineage/structure.md, finding L9). No game: B
     * does nothing (Home has nowhere to go back to). Acts on the release, so the game never gets a stray up of a key
     * whose down the launcher took; and only on the release of a press whose down came here too: a view that takes
     * B's down (a sheet closing) but not its up never also sends the player to the game. True: the key was B or Back.
     */
    static boolean back(KeyEvent e) {
        int k = e.getKeyCode();
        if (k != KeyEvent.KEYCODE_BUTTON_B && k != KeyEvent.KEYCODE_BACK) return false;
        if (e.getAction() == KeyEvent.ACTION_DOWN) backDown = k;
        else if (e.getAction() == KeyEvent.ACTION_UP) {
            boolean ours = backDown == k;
            backDown = 0;
            if (ours && !e.isCanceled() && Games.running()) Games.backToGame(Core.app);
        }
        return true;
    }

    /** the B or Back whose down Keys.back saw (main thread), 0: none */
    private static int backDown;

    /**
     * Select: the pad goes over to the launcher's other screen (the games on top, the apps on the bottom). The two
     * screens are two activities on two displays, and the pad's keys go to the display that has the focus; bringing
     * the other activity's task to the front moves the focus to its display (the way ThorMenu gives a game its focus
     * back). Before this a player who never touches the screen had no way from one screen to the other
     * (docs/gaming-lineage/structure.md, finding L1). True: the key was Select (taken). Not seen on a Thor.
     */
    static boolean select(Activity from, KeyEvent e) {
        if (e.getKeyCode() != KeyEvent.KEYCODE_BUTTON_SELECT) return false;
        if (e.getAction() != KeyEvent.ACTION_DOWN || e.getRepeatCount() > 0) return true;
        Activity to = from instanceof HomeActivity ? BottomActivity.current : HomeActivity.current;
        if (to == null || to == from) return true;
        try {
            from.getSystemService(ActivityManager.class).moveTaskToFront(to.getTaskId(), 0);
        } catch (RuntimeException x) {
            Log.w(Core.TAG, "Select: the other screen didn't take the focus", x);
        }
        return true;
    }

    private Keys() { }
}
