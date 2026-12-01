package android.shim;

import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.util.Log;

/**
 * What Android's system does when the companion asks for something outside itself: start an activity or service, a sticky
 * broadcast, a permission or feature check. The Linux host installs its own (host/), tests keep this default: nothing starts,
 * web links go to xdg-open when -Ddsf.openLinks=true.
 */
public class Launcher {
    private static volatile Launcher instance = new Launcher();

    public static Launcher get() { return instance; }
    public static void set(Launcher l) { instance = l == null ? new Launcher() : l; }

    public void startActivity(Context from, Intent intent) {
        Log.i("Launcher", "startActivity " + intent);
        if (Intent.ACTION_VIEW.equals(intent.getAction()) && intent.getData() != null && Boolean.getBoolean("dsf.openLinks")) {
            String url = intent.getData().toString();
            if (url.startsWith("http://") || url.startsWith("https://")) {
                try { new ProcessBuilder("xdg-open", url).inheritIO().start(); } catch (Exception e) { Log.w("Launcher", "xdg-open: " + e.getMessage()); }
            }
        }
    }

    public void startActivityForResult(android.app.Activity from, Intent intent, int requestCode) { startActivity(from, intent); }
    public void setResult(android.app.Activity activity, int resultCode, Intent data) {}
    public void activityFinished(android.app.Activity activity) {}
    public void recreate(android.app.Activity activity) {}

    public ComponentName startService(Context from, Intent service) { Log.i("Launcher", "startService " + service); return service.getComponent(); }
    public boolean stopService(Context from, Intent service) { return false; }
    public Intent stickyBroadcast(IntentFilter filter) { return null; }
    public boolean hasPermission(String permission) { return !"android.permission.RECORD_AUDIO".equals(permission); }
    public boolean hasFeature(String feature) {
        return switch (feature) { case "android.hardware.touchscreen", "android.hardware.gamepad", "android.software.leanback_only" -> !feature.endsWith("leanback_only"); default -> false; };
    }
    public Intent launchIntentFor(String packageName) { return null; }
}
