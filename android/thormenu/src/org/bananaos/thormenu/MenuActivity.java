package org.bananaos.thormenu;

import android.app.Activity;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.WindowManager;

/**
 * The menu on a screen the game isn't on (Menu's javadoc says when): a translucent activity in a task of its own on
 * that display. Its window is the menu view; it adds nothing else (no action bar, no layout file). It is never kept:
 * once it stops being shown (another app over it, the screen off) it finishes, so it can't be found later in a
 * half-alive state.
 */
public final class MenuActivity extends Activity {
    private MenuView view;
    private boolean quiet;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_HARDWARE_ACCELERATED);
        Menu m = App.menu();
        view = new MenuView(this, m, Palette.read(this));
        setContentView(view);
        view.requestFocus();
        m.attached(this, view);
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        // the Thor key itself, where it wasn't taken in system_server (no key handler loaded): as hwd would report it
        if (App.menu().thorKey(e)) return true;
        return view.dispatchKeyEvent(e) || super.dispatchKeyEvent(e);
    }

    @Override
    protected void onStop() {
        super.onStop();
        if (!isFinishing()) finish();
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        App.menu().detached(this);
    }

    /** finish without the system's closing animation (the menu has its own way out: none, it is just gone) */
    void finishQuietly() {
        if (quiet) return;
        quiet = true;
        finish();
        overridePendingTransition(0, 0);
    }
}
