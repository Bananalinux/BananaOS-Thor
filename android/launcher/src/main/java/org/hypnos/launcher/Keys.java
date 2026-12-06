package org.hypnos.launcher;

import android.app.Activity;
import android.app.ActivityManager;
import android.util.Log;
import android.view.KeyEvent;

/**
 * The keys the activities take before their views: the Thor's Home button (LineageOS's GPIO key sends KEY_F24, which
 * has no Android key code, so it comes by scan code; the pad's mode button too). Everything else goes to the views as
 * Android key codes; the sticks and the hat reach them as D-pad keys (ViewRootImpl turns joystick motion into DPAD
 * events for views that don't take it).
 */
final class Keys {
    static final int KEY_F24 = 194, BTN_MODE = 316;

    /** true: taken (the Home button, handed to HomeButton) */
    static boolean key(KeyEvent e) {
        int sc = e.getScanCode();
        boolean home = sc == KEY_F24 || sc == BTN_MODE || e.getKeyCode() == KeyEvent.KEYCODE_BUTTON_MODE;
        if (!home) return false;
        if (e.getRepeatCount() > 0) return true;
        if (e.getAction() == KeyEvent.ACTION_DOWN) HomeButton.event(true, HomeButton.FROM_KEYS);
        else if (e.getAction() == KeyEvent.ACTION_UP) HomeButton.event(false, HomeButton.FROM_KEYS);
        return true;
    }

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
