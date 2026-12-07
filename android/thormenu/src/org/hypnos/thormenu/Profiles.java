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
            if (!prefs.contains(OWN_PEAK) && !prefs.contains(LEGACY_PEAK)) {
                prefs.edit().putString(OWN_PEAK, recorded(Settings.System.getString(cr, PEAK)))
                    .putString(OWN_MIN, recorded(Settings.System.getString(cr, MIN))).apply();
            }
            Settings.System.putFloat(cr, PEAK, hz);
            Settings.System.putFloat(cr, MIN, hz);
        } else if (prefs.contains(OWN_PEAK) || prefs.contains(LEGACY_PEAK)) {
            String peak, min;
            if (prefs.contains(OWN_PEAK)) { peak = prefs.getString(OWN_PEAK, UNSET); min = prefs.getString(OWN_MIN, UNSET); }
            else { peak = legacy(prefs.getFloat(LEGACY_PEAK, 0f)); min = legacy(prefs.getFloat(LEGACY_MIN, 0f)); }
            putBack(PEAK, restored(peak));
            putBack(MIN, restored(min));
            prefs.edit().remove(OWN_PEAK).remove(OWN_MIN).remove(LEGACY_PEAK).remove(LEGACY_MIN).apply();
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
        if (prefs.contains(OWN_PEAK) || prefs.contains(LEGACY_PEAK)) {
            String v = Float.toString(hz);
            prefs.edit().putString(OWN_PEAK, v).putString(OWN_MIN, v).remove(LEGACY_PEAK).remove(LEGACY_MIN).apply();
        }
    }

    // ---- the owner's own refresh rates: recorded as they were, "unset" included --------------------------------------
    // Settings.System.PEAK_REFRESH_RATE / MIN_REFRESH_RATE (hidden names). Never set (a fresh install: the display's
    // own defaults rule) is recorded as UNSET and put back by deleting the setting, not by writing 0: a peak of 0 is a
    // value DisplayModeDirector reads, not "no setting".
    static final String PEAK = "peak_refresh_rate", MIN = "min_refresh_rate";
    static final String OWN_PEAK = "own_peak_rate", OWN_MIN = "own_min_rate";
    /** (an older ThorMenu's record: floats, 0 for unset as well as for a real 0) */
    static final String LEGACY_PEAK = "own_peak", LEGACY_MIN = "own_min";
    static final String UNSET = "unset";

    /** a setting's value as recorded: UNSET when it isn't set */
    static String recorded(String current) { return current == null ? UNSET : current; }

    /** a recorded value as it goes back: null, delete the setting */
    static String restored(String rec) { return rec == null || UNSET.equals(rec) ? null : rec; }

    /** an older record: its 0 (what it wrote for unset) as UNSET */
    static String legacy(float f) { return f <= 0f ? UNSET : Float.toString(f); }

    /** a setting put back: its value, or (null) the setting deleted, so the system's default rules again */
    private void putBack(String name, String value) {
        if (value != null) { Settings.System.putString(cr, name, value); return; }
        try {
            cr.delete(Settings.System.getUriFor(name), null, null);
        } catch (RuntimeException x) {
            Log.w(TAG, "couldn't clear " + name, x);
        }
    }
}
