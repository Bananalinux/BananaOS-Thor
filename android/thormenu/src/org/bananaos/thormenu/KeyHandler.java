package org.bananaos.thormenu;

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
    static final String ACTION_KEY = "org.bananaos.thormenu.action.THOR_KEY";
    static final String EXTRA_DOWN = "down", EXTRA_TIME = "time", EXTRA_KEY = "key";
    static final String KEY_THOR = "thor", KEY_APP_SWITCH = "app_switch";
    /** BananaLauncher: with it as HOME, the pad's APP_SWITCH is left to it (banana mode) */
    static final String BANANA_LAUNCHER = "org.bananaos.launcher";
    static final String PACKAGE = "org.bananaos.thormenu";
    /** who may send ACTION_KEY: system_server holds it; ordinary apps can't (signature) */
    static final String SENDER_PERMISSION = "android.permission.INJECT_EVENTS";
    static final int SCANCODE_F24 = 194;
    private static final String TAG = "ThorMenuKey";
    private static final int WAKE_REASON_WAKE_KEY = 6; // PowerManager.WAKE_REASON_WAKE_KEY (hidden)

    private final Context context;
    private final Handler handler;
    private final PowerManager power;
    private boolean swallowUntilUp;
    private volatile boolean passAppSwitch;

    public KeyHandler(Context context) {
        this.context = context;
        HandlerThread t = new HandlerThread("ThorMenuKey", Process.THREAD_PRIORITY_FOREGROUND);
        t.start();
        handler = new Handler(t.getLooper());
        power = context.getSystemService(PowerManager.class);
        handler.post(this::lookAtHome);
    }

    /**
     * Whether APP_SWITCH is ours: not when BananaLauncher is HOME. Looked up on the handler thread, at start and after
     * each APP_SWITCH press, never on the input thread (the answer used is the last one: a change of launcher takes
     * effect from the press after it).
     */
    private void lookAtHome() {
        try {
            android.content.pm.ResolveInfo r = context.getPackageManager().resolveActivity(
                new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_HOME), 0);
            passAppSwitch = r != null && r.activityInfo != null && BANANA_LAUNCHER.equals(r.activityInfo.packageName);
        } catch (Throwable t) {
            passAppSwitch = false;
        }
    }

    static boolean isThorKey(KeyEvent e) {
        return e.getKeyCode() == KeyEvent.KEYCODE_F24 || e.getScanCode() == SCANCODE_F24;
    }

    @Override
    public KeyEvent handleKeyEvent(KeyEvent event) {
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
     * The pad's APP_SWITCH (moorechip key 580, hardware/ayn keylayout): in cocoon mode ThorMenu's switcher (a tap) and
     * the last app (held), both done by ThorMenu, so the key is consumed here; with BananaLauncher as HOME it is
     * passed on untouched. With the screen off it is passed on too (the framework's own rules apply).
     */
    private KeyEvent appSwitch(KeyEvent event) {
        if (passAppSwitch || (power != null && !power.isInteractive())) return event;
        final boolean down = event.getAction() == KeyEvent.ACTION_DOWN;
        if (down && event.getRepeatCount() > 0) return null;
        final long time = event.getEventTime();
        handler.post(() -> send(KEY_APP_SWITCH, down, time));
        if (!down) handler.post(this::lookAtHome);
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
                .invoke(power, SystemClock.uptimeMillis(), WAKE_REASON_WAKE_KEY, "org.bananaos.thormenu:THOR_KEY");
        } catch (Throwable t) {
            Log.w(TAG, "couldn't wake", t);
        }
    }
}
