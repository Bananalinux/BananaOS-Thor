package org.bananaos.thormenu;

import android.app.Activity;
import android.graphics.Color;
import android.os.Bundle;
import android.view.View;
import android.view.WindowInsets;

import java.util.ArrayList;
import java.util.List;

/**
 * Dock mode's dark top panel: a full-screen black window with the system bars hidden (on the OLED panel black pixels
 * are off), over whatever was on the top screen. Its touch is let go by banana-hwd meanwhile. Dock.leave finishes it.
 */
public final class DockActivity extends Activity {
    private static final List<DockActivity> open = new ArrayList<>();

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        View v = new View(this);
        v.setBackgroundColor(Color.BLACK);
        setContentView(v);
        getWindow().getInsetsController().hide(WindowInsets.Type.systemBars());
        synchronized (open) { open.add(this); }
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        synchronized (open) { open.remove(this); }
    }

    /** (any thread) every dock window goes */
    static void finishAll() {
        synchronized (open) {
            for (DockActivity a : open) a.runOnUiThread(a::finish);
        }
    }
}
