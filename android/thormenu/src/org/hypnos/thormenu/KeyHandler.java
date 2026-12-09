package org.hypnos.thormenu;

import android.content.Context;
import android.content.Intent;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.PowerManager;
import android.os.Process;
import android.os.SystemClock;
import android.util.Log;
import android.view.KeyEvent;

import com.android.internal.os.DeviceKeyHandler;

/**
 * The Thor key, caught in system_server. LineageOS's PhoneWindowManager loads each class named in lineage-sdk's
 * config_deviceKeyHandlerClasses from the APK named in config_deviceKeyHandlerLibs (our runtime overlay,
 * android/thormenu/overlay, sets them to this class and ThorMenu's APK, next to LineageParts' own handler) and gives
 * it every key in interceptKeyBeforeQueueing, before any window: returning null consumes the key (frameworks/base
 * lineage-24.0, services/core/java/com/android/server/policy/PhoneWindowManager.java, dispatchKeyToKeyHandlers).
 *
 * So KEYCODE_F24 (gpio-keys' KEY_F24, scancode 194, Generic.kl) never reaches the game, whichever app or display has
 * the focus, and ThorMenu gets each edge as a broadcast to its persistent process. With the screen off, the key wakes
 * it instead (stock AYN firmware 1.0.0.293: "use AYN key to wake up screen") and opens nothing.
 *
 * This runs inside system_server: it must never block the input thread (the broadcast is sent from a thread of its
 * own) and never throw (PhoneWindowManager catches, but a handler that throws loses the key for that press).
 */
public final class KeyHandler implements DeviceKeyHandler {
    static final String ACTION_KEY = "org.hypnos.thormenu.action.THOR_KEY";
    static final String EXTRA_DOWN = "down", EXTRA_TIME = "time", EXTRA_KEY = "key";
    static final String KEY_THOR = "thor", KEY_APP_SWITCH = "app_switch";
    static final String PACKAGE = "org.hypnos.thormenu";
    /** who may send ACTION_KEY: system_server holds it; ordinary apps can't (signature) */
    static final String SENDER_PERMISSION = "android.permission.INJECT_EVENTS";
    static final int SCANCODE_F24 = 194;
    private static final String TAG = "ThorMenuKey";
    private static final int WAKE_REASON_WAKE_KEY = 6; // PowerManager.WAKE_REASON_WAKE_KEY (hidden)

    private final Context context;
    private final Handler handler;
    private final PowerManager power;
    private boolean swallowUntilUp;

    public KeyHandler(Context context) {
        this.context = context;
        HandlerThread t = new HandlerThread("ThorMenuKey", Process.THREAD_PRIORITY_FOREGROUND);
        t.start();
        handler = new Handler(t.getLooper());
        power = context.getSystemService(PowerManager.class);
    }

    static boolean isThorKey(KeyEvent e) {
        return e.getKeyCode() == KeyEvent.KEYCODE_F24 || e.getScanCode() == SCANCODE_F24;
    }

    @Override
    public KeyEvent handleKeyEvent(KeyEvent event) {
        if (chordTaken(event)) return null; // (window chords: gestures.md, below)
        if (event.getKeyCode() == KeyEvent.KEYCODE_APP_SWITCH) return appSwitch(event);
        if (!isThorKey(event)) return event;
        final boolean down = event.getAction() == KeyEvent.ACTION_DOWN;
        if (down && event.getRepeatCount() > 0) return null;
        if (down && power != null && !power.isInteractive()) {
            swallowUntilUp = true;
            handler.post(this::wake);
            return null;
        }
        if (!down && swallowUntilUp) { swallowUntilUp = false; return null; }
        final long time = event.getEventTime();
        handler.post(() -> send(KEY_THOR, down, time));
        return null;
    }

    /**
     * The pad's APP_SWITCH (moorechip key 580, hardware/ayn keylayout): ThorMenu's switcher (a tap) and the last app
     * (held), both done by ThorMenu, whichever launcher is HOME, so the key is consumed here. Passed on, it would do
     * nothing during play: PhoneWindowManager takes APP_SWITCH as a system key (recents, which Cocoon-only builds
     * don't have) and a launcher isn't focused while a game runs. A launcher's own switcher stays reachable from
     * inside it. With the screen off the key is passed on (the framework's own rules apply).
     */
    private KeyEvent appSwitch(KeyEvent event) {
        if (power != null && !power.isInteractive()) return event;
        final boolean down = event.getAction() == KeyEvent.ACTION_DOWN;
        if (down && event.getRepeatCount() > 0) return null;
        final long time = event.getEventTime();
        handler.post(() -> send(KEY_APP_SWITCH, down, time));
        return null;
    }

    private void send(String key, boolean down, long time) {
        try {
            Intent i = new Intent(ACTION_KEY)
                .setPackage(PACKAGE)
                .addFlags(Intent.FLAG_RECEIVER_FOREGROUND)
                .putExtra(EXTRA_KEY, key)
                .putExtra(EXTRA_DOWN, down)
                .putExtra(EXTRA_TIME, time);
            context.sendBroadcastAsUser(i, Process.myUserHandle());
        } catch (Throwable t) {
            Log.w(TAG, "couldn't tell ThorMenu", t);
        }
    }

    private void wake() {
        try {
            PowerManager.class.getMethod("wakeUp", long.class, int.class, String.class)
                .invoke(power, SystemClock.uptimeMillis(), WAKE_REASON_WAKE_KEY, "org.hypnos.thormenu:THOR_KEY");
        } catch (Throwable t) {
            Log.w(TAG, "couldn't wake", t);
        }
    }

    // ---- window chords (docs/gaming-lineage/gestures.md, "Pad"; the logic is Chords.java) -----------------------------
    /** the key ThorMenu is told when a Thor press made a chord: its tap and hold are cancelled (ThorKey.cancel) */
    static final String KEY_THOR_CANCEL = "thor_cancel";
    /** the launcher does the window work: one broadcast per chord, receivable only from INJECT_EVENTS holders */
    static final String LAUNCHER = "org.hypnos.launcher", ACTION_WINDOW = "org.hypnos.launcher.action.WINDOW",
            EXTRA_DO = "do", DO_THOR_CHORD = "thor_chord", DO_THOR_CHORD_END = "thor_chord_end";

    private final Chords chords = new Chords(new Chords.Out() {
        @Override public void action(String what) { handler.post(() -> window(what)); }
        @Override public void cancelThor() {
            final long time = SystemClock.uptimeMillis();
            handler.post(() -> send(KEY_THOR_CANCEL, false, time));
            handler.post(() -> window(DO_THOR_CHORD));	// (the launcher's Thor tap, heard through hwd, is not a tap either)
        }
        // (and that press's end: the launcher swallows the tap of this press only, not a later one: ignored there now)
        @Override public void thorReleased() { handler.post(() -> window(DO_THOR_CHORD_END)); }
    });

    /** true: the key is part of a chord and is consumed (never reaches a window); the Thor key itself passes on */
    private boolean chordTaken(KeyEvent e) {
        if (power != null && !power.isInteractive()) { chords.reset(); return false; }
        int a = e.getAction();
        if (a != KeyEvent.ACTION_DOWN && a != KeyEvent.ACTION_UP) return false;
        return chords.key(isThorKey(e), e.getKeyCode(), a == KeyEvent.ACTION_DOWN, e.getRepeatCount(),
                (e.getFlags() & KeyEvent.FLAG_LONG_PRESS) != 0);
    }

    private void window(String what) {
        try {
            Intent i = new Intent(ACTION_WINDOW)
                .setPackage(LAUNCHER)
                .addFlags(Intent.FLAG_RECEIVER_FOREGROUND)
                .putExtra(EXTRA_DO, what);
            context.sendBroadcastAsUser(i, Process.myUserHandle());
        } catch (Throwable t) {
            Log.w(TAG, "couldn't tell the launcher", t);
        }
    }
}
