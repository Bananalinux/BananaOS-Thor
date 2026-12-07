package org.hypnos.cocoonsetup;

import android.app.AppOpsManager;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.os.SystemProperties;
import android.util.Log;

/**
 * Gives Cocoon, once per install, the special app accesses its own first-run setup would otherwise send the user to
 * Android's settings for. Without them Cocoon, as the only launcher, cannot find the games on the card or draw over a
 * game. Each is an app-op whose permission Cocoon declares (Cocoon 3.12's manifest):
 *
 *   android:manage_external_storage   "All files access": the ROM folders on the card and internal storage
 *   android:system_alert_window       "Display over other apps": Cocoon's overlays over a running game
 *   android:write_settings            "Modify system settings": Cocoon's brightness and quick toggles
 *   android:get_usage_stats           "Usage access": playtime tracking (also granted as a privileged permission)
 *   android:request_install_packages  "Install unknown apps": Cocoon's own in-app updater (signed by the same key)
 *
 * Not touched: notification access, the microphone, accessibility. Those stay the user's choice in Cocoon.
 *
 * Only for the package signed with the certificate below (the Cocoon developer's release key, read from the pinned
 * APK by apkcheck.py), so another app installed under the same name gets nothing. Each access once per install (keyed
 * by the package's firstInstallTime and the op): if the user later turns an access off, it stays off, across reboots
 * and Cocoon's own updates (app-op modes survive updates). An access that could not be set (the app-op service not
 * ready at LOCKED_BOOT_COMPLETED, an op this Android doesn't know) is tried again at the next broadcast or boot, on
 * its own: the ones already given are not given again. Off entirely with persist.hypnos.cocoon.autogrant=false.
 */
final class Grants {
    static final String TAG = "CocoonSetup";

    static final String COCOON = "rip.moth.cocoonshell";

    /** SHA-256 of the signing certificate of Cocoon's GitHub releases (android/cocoon/fetch.sh, COCOON_CERT). */
    static final String COCOON_CERT_SHA256 =
            "5936c7368e9f17b8087dad9b3678524a4e51b90187097b4b9dc86f4407b8e218";

    static final String PROP_ENABLED = "persist.hypnos.cocoon.autogrant";

    static final String[] OPS = {
        "android:manage_external_storage",
        "android:system_alert_window",
        "android:write_settings",
        "android:get_usage_stats",
        "android:request_install_packages",
    };

    private Grants() {}

    /** Returns the number of app-ops set (0 when nothing was to be done). */
    static int apply(Context context) {
        if (!SystemProperties.getBoolean(PROP_ENABLED, true)) {
            Log.i(TAG, PROP_ENABLED + "=false: nothing granted");
            return 0;
        }
        final PackageManager pm = context.getPackageManager();
        final PackageInfo info;
        try {
            // (at LOCKED_BOOT_COMPLETED the user's storage is still locked: Cocoon, not direct-boot aware, is matched
            // all the same, so the run before the unlock is not taken for an image built without it)
            info = pm.getPackageInfo(COCOON,
                    PackageManager.MATCH_DIRECT_BOOT_AWARE | PackageManager.MATCH_DIRECT_BOOT_UNAWARE);
        } catch (PackageManager.NameNotFoundException e) {
            Log.w(TAG, COCOON + " is not installed: the image was built without it (android/cocoon/README.md)");
            return 0;
        }
        if (!pm.hasSigningCertificate(COCOON, hexToBytes(COCOON_CERT_SHA256), PackageManager.CERT_INPUT_SHA256)) {
            Log.w(TAG, COCOON + " is not signed by Cocoon's release key: nothing granted");
            return 0;
        }
        final String key = "granted:" + info.firstInstallTime;
        final SharedPreferences prefs = context.createDeviceProtectedStorageContext()
                .getSharedPreferences("grants", Context.MODE_PRIVATE);
        if (prefs.getBoolean(key, false)) {
            return 0;	// (every access given for this install, by an earlier run)
        }
        final ApplicationInfo app = info.applicationInfo;
        final AppOpsManager appOps = context.getSystemService(AppOpsManager.class);
        final SharedPreferences.Editor done = prefs.edit();
        int set = 0, left = 0;
        for (String op : OPS) {
            final String opKey = key + ":" + op;
            if (prefs.getBoolean(opKey, false)) continue;	// (given before; perhaps turned off since: left alone)
            try {
                appOps.setMode(op, app.uid, COCOON, AppOpsManager.MODE_ALLOWED);
                if ("android:manage_external_storage".equals(op)) {
                    // Settings' "All files access" switch sets the uid mode (AppStateManageExternalStorageBridge);
                    // set both so either reading of it sees "allowed"
                    appOps.setUidMode(op, app.uid, AppOpsManager.MODE_ALLOWED);
                }
                set++;
                done.putBoolean(opKey, true);
            } catch (RuntimeException e) {
                // an op unknown to this Android version, or the service not up yet: the others still count
                Log.w(TAG, "could not set " + op, e);
                left++;
            }
        }
        if (left == 0) done.putBoolean(key, true);
        done.apply();
        Log.i(TAG, "granted " + set + " accesses to " + COCOON + (left > 0 ? ", " + left + " to try again" : ""));
        return set;
    }

    static byte[] hexToBytes(String hex) {
        final byte[] out = new byte[hex.length() / 2];
        for (int i = 0; i < out.length; i++) {
            out[i] = (byte) Integer.parseInt(hex.substring(2 * i, 2 * i + 2), 16);
        }
        return out;
    }
}
