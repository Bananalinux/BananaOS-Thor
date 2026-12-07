package org.hypnos.thormenu;

import android.app.NotificationManager;
import android.content.ContentResolver;
import android.content.Context;
import android.content.SharedPreferences;
import android.provider.Settings;
import android.util.Log;

import java.util.Collections;
import java.util.Map;

/**
 * Agent 9's per-game profiles (android/gaming/profiles), ThorMenu's side. hypnos-hwd keeps the profiles and applies
 * perf, gpuboost, fan and system itself; it passes fps and dnd on to ThorMenu, which applies them through the
 * framework:
 *
 *   EVENT profile <pkg> key=value...   a profiled game came to the front: fps=N (the top screen's refresh held at N
 *                                      Hz), dnd=on|off (Do Not Disturb, priority only)
 *   EVENT profile none                 no profiled game in front: the owner's own refresh rate and DND come back
 *
 * The owner's own values are recorded before the first change a profile makes and put back after; a change the
 * owner makes while a profile holds (the menu's Frame rate row) becomes the new own value.
 *
 * DND through NotificationManager.setInterruptionFilter needs notification policy access: the ROM grants it at first
 * boot through config_defaultDndAccessPackages (overlay/framework, ThorMenuFrameworkOverlay).
 */
final class Profiles {
    private static final String TAG = "ThorMenu";

    /** an "EVENT profile" line: the package (null for none) and its keys */
    static final class Event {
        final String pkg;
        final Map<String, String> keys;
        Event(String pkg, Map<String, String> keys) { this.pkg = pkg; this.keys = keys; }
    }

    /** parse "EVENT profile <pkg> k=v..." / "EVENT profile none"; null if the line isn't one */
    static Event parse(String line) {
        String l = line.trim();
        if (!l.startsWith("EVENT profile ")) return null;
        String rest = l.substring("EVENT profile ".length()).trim();
        int sp = rest.indexOf(' ');
        String pkg = sp < 0 ? rest : rest.substring(0, sp);
        if (pkg.isEmpty()) return null;
        if (pkg.equals("none")) return new Event(null, Collections.emptyMap());
        return new Event(pkg, Options.kv(sp < 0 ? "" : rest.substring(sp + 1)));
    }

    /** fps=N as a refresh rate in Hz within the protocol's 30-144, or -1 */
    static int fps(Map<String, String> keys) {
        try {
            int n = Integer.parseInt(keys.get("fps"));
            return n >= 30 && n <= 144 ? n : -1;
        } catch (RuntimeException e) {
            return -1;
        }
    }

    private final ContentResolver cr;
    private final NotificationManager nm;
    private final SharedPreferences prefs;
    private volatile String active;

    Profiles(Context c) {
        cr = c.getContentResolver();
        nm = c.getSystemService(NotificationManager.class);
        prefs = c.createDeviceProtectedStorageContext().getSharedPreferences("thormenu", Context.MODE_PRIVATE);
    }

    /** the package whose profile holds now, or null (the menu's performance row edits that profile) */
    String active() { return active; }

    /** apply one event (worker thread) */
    void apply(Event e) {
        active = e.pkg;
        int hz = e.pkg == null ? -1 : fps(e.keys);
        if (hz > 0) {
            if (!prefs.contains("own_peak")) {
                prefs.edit().putFloat("own_peak", Settings.System.getFloat(cr, "peak_refresh_rate", 0f))
                    .putFloat("own_min", Settings.System.getFloat(cr, "min_refresh_rate", 0f)).apply();
            }
            Settings.System.putFloat(cr, "peak_refresh_rate", hz);
            Settings.System.putFloat(cr, "min_refresh_rate", hz);
        } else if (prefs.contains("own_peak")) {
            Settings.System.putFloat(cr, "peak_refresh_rate", prefs.getFloat("own_peak", 0f));
            Settings.System.putFloat(cr, "min_refresh_rate", prefs.getFloat("own_min", 0f));
            prefs.edit().remove("own_peak").remove("own_min").apply();
        }

        boolean dnd = e.pkg != null && "on".equals(e.keys.get("dnd"));
        try {
            if (dnd) {
                if (!prefs.contains("own_filter")) {
                    // (UNKNOWN, when the service couldn't say, is no filter to put back: setInterruptionFilter refuses
                    // it, which would leave DND on and the same refusal at every event after)
                    int own = nm.getCurrentInterruptionFilter();
                    prefs.edit().putInt("own_filter", own == NotificationManager.INTERRUPTION_FILTER_UNKNOWN
                            ? NotificationManager.INTERRUPTION_FILTER_ALL : own).apply();
                }
                nm.setInterruptionFilter(NotificationManager.INTERRUPTION_FILTER_PRIORITY);
            } else if (prefs.contains("own_filter")) {
                int own = prefs.getInt("own_filter", NotificationManager.INTERRUPTION_FILTER_ALL);
                prefs.edit().remove("own_filter").apply();
                nm.setInterruptionFilter(own);
            }
        } catch (SecurityException x) {
            Log.w(TAG, "DND: no notification policy access (config_defaultDndAccessPackages)", x);
        } catch (IllegalArgumentException x) {
            Log.w(TAG, "DND: filter refused", x);
        }
    }

    /** the owner chose a refresh rate in the menu: it is their own one now, whatever a profile holds */
    void ownRate(int hz) {
        if (prefs.contains("own_peak")) prefs.edit().putFloat("own_peak", hz).putFloat("own_min", hz).apply();
    }
}
