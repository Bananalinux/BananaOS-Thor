package org.hypnos.thormenu;

import android.app.ActivityOptions;
import android.content.Context;
import android.content.Intent;
import android.hardware.display.DisplayManager;
import android.os.Handler;
import android.util.Log;
import android.view.Display;

/**
 * Dock mode, ThorMenu's part of docs/gaming-lineage/parity.md "Dock" (agent 5's DOCKED device state 3: the bottom
 * panel off, the top panel kept as the default display, the TV extended beside it):
 *   1. offered only while the ROM has the DOCKED state and an external display is connected and lit;
 *   2. the state is requested (Controls.setScreenState: a base-state override, held while ThorMenu's persistent
 *      process lives), and the previous state requested again on leaving, or when the TV goes away;
 *   3. the top panel made dark: its brightness at the minimum, a black activity over it (OLED: black pixels are
 *      off), its touch let go by hwd (Options.touchFor); all three undone on leaving;
 *   4. the launcher's SECONDARY_HOME started on the TV, and Home (the menu's button) goes there while docked;
 *   5. games launched from the switcher onto the TV (Tasks.launchDisplay).
 * Runs on the worker thread.
 */
final class Dock {
    private static final String TAG = Menu.TAG;
    static final String CATEGORY_SECONDARY_HOME = "android.intent.category.SECONDARY_HOME";

    private final Context c;
    private final Controls controls;
    private final Tasks tasks;
    private final DisplayManager dm;
    private final Handler worker;
    private volatile boolean active;
    private int external = -1, previous = Options.STATE_DUAL;
    private float topBrightness = -1;

    private final DisplayManager.DisplayListener watch = new DisplayManager.DisplayListener() {
        @Override public void onDisplayAdded(int id) { }
        @Override public void onDisplayChanged(int id) { }
        @Override public void onDisplayRemoved(int id) {
            if (active && id == external) {
                Log.i(TAG, "dock: the external display went away");
                leave(previous);
            }
        }
    };

    Dock(Context c, Controls controls, Tasks tasks, Handler worker) {
        this.c = c;
        this.controls = controls;
        this.tasks = tasks;
        this.worker = worker;
        dm = c.getSystemService(DisplayManager.class);
    }

    boolean active() { return active; }

    boolean enter() {
        if (active) return true;
        final int dock = controls.dockState();
        final Display ext = controls.externalDisplay();
        if (dock < 0 || ext == null) { Log.w(TAG, "dock: no DOCKED state or no external display"); return false; }
        previous = controls.screenState() == dock ? Options.STATE_DUAL : controls.screenState();
        Display top = controls.topDisplay();
        topBrightness = controls.brightness(top);
        if (!controls.setScreenState(dock)) return false;
        external = ext.getDisplayId();
        active = true;
        dm.registerDisplayListener(watch, worker);
        if (dm.getDisplay(external) == null) {
            // (the TV went between the look and the listener: its removal was never heard; back as it was)
            Log.i(TAG, "dock: the external display went away as dock mode began");
            leave(previous);
            return false;
        }
        controls.setBrightnessRaw(top, 0f);
        if (top != null) start(new Intent(c, DockActivity.class), top.getDisplayId());
        tasks.launchDisplay = external;
        home();
        return true;
    }

    /** leave dock mode for a screen state (both screens, top only, bottom only) */
    boolean leave(int state) {
        if (!active) return controls.setScreenState(state);
        active = false;
        try { dm.unregisterDisplayListener(watch); } catch (RuntimeException e) { Log.w(TAG, "dock", e); }
        tasks.launchDisplay = -1;
        DockActivity.finishAll();
        boolean ok = controls.setScreenState(state == controls.dockState() ? Options.STATE_DUAL : state);
        if (topBrightness >= 0) controls.setBrightness(controls.topDisplay(), topBrightness);
        external = -1;
        return ok;
    }

    /** the launcher's SECONDARY_HOME on the TV (the Home key does nothing on an external display) */
    void home() {
        if (external < 0) return;
        start(new Intent(Intent.ACTION_MAIN).addCategory(CATEGORY_SECONDARY_HOME), external);
    }

    private void start(Intent i, int display) {
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED);
        ActivityOptions o = ActivityOptions.makeBasic();
        o.setLaunchDisplayId(display);
        try { c.startActivity(i, o.toBundle()); } catch (RuntimeException e) { Log.w(TAG, "dock: start " + i, e); }
    }
}
