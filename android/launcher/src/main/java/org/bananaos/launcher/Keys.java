package org.bananaos.launcher;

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

    private Keys() { }
}
