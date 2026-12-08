/*
 * HypnosFirstRun: the platform half of the first run (HYPNOS_FIRSTRUN=true, the default).
 * The launcher calls:  getContentResolver().call(Uri.parse("content://org.hypnos.firstrun"), METHOD, arg, extras)
 * Every method returns a Bundle with "ok" (boolean) and, when ok is false, "error" (String).
 * The full interface, with the order the launcher uses it in, is docs/gaming-lineage/home-boot.md,
 * "The first run's helper"; the launcher's side is FirstRunActivity (docs/gaming-lineage/firstrun.md).
 *
 * Unverified: written against lineage-24.0's APIs and never run. Compiled on a PC against the public SDK, with
 * stand-ins for the hidden members it calls (tests/compile.sh), not in a LineageOS tree.
 */
package org.hypnos.firstrun;

import android.app.AlarmManager;
import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.net.wifi.ScanResult;
import android.net.wifi.WifiConfiguration;
import android.net.wifi.WifiInfo;
import android.net.wifi.WifiManager;
import android.os.Binder;
import android.os.Bundle;
import android.os.LocaleList;
import android.os.storage.DiskInfo;
import android.os.storage.StorageManager;
import android.os.storage.VolumeInfo;
import android.provider.Settings;
import android.util.Log;

import com.android.internal.app.LocalePicker;

import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.atomic.AtomicBoolean;

public class FirstRunProvider extends ContentProvider {
    private static final String TAG = "HypnosFirstRun";
    private static final String PERMISSION = "org.hypnos.permission.FIRSTRUN";
    private static final String PREFS = "firstrun";
    private static final String KEY_DONE = "done";

    /** Bumped when a method is added; the launcher can check it with "state". */
    private static final int API_VERSION = 1;

    /** a format in progress (binder calls come on several threads: set with compareAndSet, never check-then-set) */
    private static final AtomicBoolean sFormatting = new AtomicBoolean();

    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public Bundle call(String method, String arg, Bundle extras) {
        // The provider's android:permission is checked when a caller acquires the provider, not on call() itself;
        // check again here. Testing from a PC: "adb root", then "adb shell content call --uri
        // content://org.hypnos.firstrun --method state" (root holds every permission).
        getContext().enforceCallingPermission(PERMISSION, "HypnosFirstRun");
        final long token = Binder.clearCallingIdentity();
        try {
            return dispatch(method, arg, extras != null ? extras : Bundle.EMPTY);
        } catch (RuntimeException e) {
            Log.w(TAG, method + " failed", e);
            return fail(e.getClass().getSimpleName() + ": " + e.getMessage());
        } finally {
            Binder.restoreCallingIdentity(token);
        }
    }

    private Bundle dispatch(String method, String arg, Bundle extras) {
        switch (method) {
            case "state": return state();
            case "locales": return locales();
            case "setLocale": return setLocale(arg);
            case "setTimeZone": return setTimeZone(arg);
            case "setAutoTime": return setAutoTime(Boolean.parseBoolean(arg));
            case "wifiState": return wifiState();
            case "setWifiEnabled": return setWifiEnabled(Boolean.parseBoolean(arg));
            case "wifiScan": return wifiScan();
            case "wifiConnect": return wifiConnect(extras);
            case "card": return card();
            case "formatCard": return formatCard(extras);
            case "finish": return finish();
            default: return fail("unknown method " + method);
        }
    }

    // --- state -----------------------------------------------------------------------------------------------
    private SharedPreferences prefs() {
        // Device-protected so "state" answers the same before and after the user's storage unlocks.
        return getContext().createDeviceProtectedStorageContext()
                .getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    private Bundle state() {
        Bundle b = ok();
        b.putInt("version", API_VERSION);
        b.putBoolean("done", prefs().getBoolean(KEY_DONE, false));
        return b;
    }

    private Bundle finish() {
        prefs().edit().putBoolean(KEY_DONE, true).commit();
        Log.i(TAG, "first run finished");
        return ok();
    }

    // --- language ----------------------------------------------------------------------------------------------
    private Bundle locales() {
        Bundle b = ok();
        // The system's own list (frameworks/base LocalePicker: the locales the build ships, as BCP 47 tags).
        b.putStringArray("locales", LocalePicker.getSupportedLocales(getContext()));
        b.putString("current", LocaleList.getDefault().toLanguageTags());
        return b;
    }

    private Bundle setLocale(String tag) {
        if (tag == null || tag.isEmpty()) return fail("no locale");
        LocaleList l = LocaleList.forLanguageTags(tag);
        if (l.isEmpty() || l.get(0).getLanguage().isEmpty()) return fail("not a language tag: " + tag);
        LocalePicker.updateLocales(l);
        return ok();
    }

    // --- time --------------------------------------------------------------------------------------------------
    private Bundle setTimeZone(String id) {
        if (id == null || id.isEmpty()) return fail("no time zone");
        if (!java.util.Arrays.asList(java.util.TimeZone.getAvailableIDs()).contains(id)) {
            return fail("unknown time zone " + id);
        }
        // A manual zone: automatic detection would replace it (no SIM; location time zone is off by default).
        Settings.Global.putInt(getContext().getContentResolver(), Settings.Global.AUTO_TIME_ZONE, 0);
        getContext().getSystemService(AlarmManager.class).setTimeZone(id);
        return ok();
    }

    private Bundle setAutoTime(boolean on) {
        // Network time (NTP) once Wi-Fi is up. On by default already (def_auto_time); this lets the flow show it.
        Settings.Global.putInt(getContext().getContentResolver(), Settings.Global.AUTO_TIME, on ? 1 : 0);
        return ok();
    }

    // --- Wi-Fi -------------------------------------------------------------------------------------------------
    private WifiManager wifi() {
        return getContext().getSystemService(WifiManager.class);
    }

    private Bundle wifiState() {
        WifiManager w = wifi();
        Bundle b = ok();
        b.putBoolean("enabled", w.isWifiEnabled());
        WifiInfo info = w.getConnectionInfo();
        String ssid = info != null ? info.getSSID() : null;
        if (ssid == null || WifiManager.UNKNOWN_SSID.equals(ssid)) ssid = "";
        b.putString("ssid", unquote(ssid));
        return b;
    }

    private Bundle setWifiEnabled(boolean on) {
        return wifi().setWifiEnabled(on) ? ok() : fail("refused");
    }

    /**
     * Starts a scan and returns the last results; the launcher calls it again every few seconds. One entry per
     * network (a network's access points and bands are one name to pick: the strongest is kept), hidden networks
     * (no name) left out.
     */
    private Bundle wifiScan() {
        WifiManager w = wifi();
        w.startScan();
        List<ScanResult> results = w.getScanResults();
        Map<String, ScanResult> best = new LinkedHashMap<>();
        if (results != null) {
            for (ScanResult r : results) {
                if (r.SSID == null || r.SSID.isEmpty()) continue;
                String key = r.SSID + "\n" + security(r.capabilities);
                ScanResult had = best.get(key);
                if (had == null || r.level > had.level) best.put(key, r);
            }
        }
        int n = best.size(), i = 0;
        String[] ssid = new String[n];
        String[] security = new String[n];
        int[] level = new int[n];
        for (ScanResult r : best.values()) {
            ssid[i] = r.SSID;
            security[i] = security(r.capabilities);
            level[i] = WifiManager.calculateSignalLevel(r.level, 5);
            i++;
        }
        Bundle b = ok();
        b.putStringArray("ssid", ssid);
        b.putStringArray("security", security);
        b.putIntArray("level", level);
        return b;
    }

    private static String security(String caps) {
        if (caps == null) return "open";
        if (caps.contains("EAP")) return "eap";
        if (caps.contains("SAE")) return "sae";
        if (caps.contains("PSK")) return "psk";
        if (caps.contains("WEP")) return "wep";
        return "open";
    }

    /** extras: "ssid" (String), "security" (open|psk|sae), "password" (String, not for open). */
    private Bundle wifiConnect(Bundle extras) {
        String ssid = extras.getString("ssid");
        String sec = extras.getString("security", "psk");
        String pass = extras.getString("password", "");
        if (ssid == null || ssid.isEmpty()) return fail("no ssid");
        // (WPA's passphrase is 8 to 63 characters: a shorter one is refused here, with a reason the launcher can show,
        // rather than saved and then failing to connect with no word back)
        if (!sec.equals("open") && (pass == null || pass.length() < 8 || pass.length() > 63)) {
            return fail("the password must be 8 to 63 characters");
        }
        WifiConfiguration c = new WifiConfiguration();
        c.SSID = "\"" + ssid + "\"";
        switch (sec) {
            case "open":
                c.setSecurityParams(WifiConfiguration.SECURITY_TYPE_OPEN);
                break;
            case "sae":
                c.setSecurityParams(WifiConfiguration.SECURITY_TYPE_SAE);
                c.preSharedKey = "\"" + pass + "\"";
                break;
            case "psk":
                c.setSecurityParams(WifiConfiguration.SECURITY_TYPE_PSK);
                c.preSharedKey = "\"" + pass + "\"";
                break;
            default:
                // Enterprise and WEP networks need Settings' own screen (Settings.Panel.ACTION_WIFI).
                return fail("unsupported security " + sec);
        }
        // Saved like a network joined in Settings; the result arrives through wifiState.
        wifi().connect(c, null);
        return ok();
    }

    private static String unquote(String s) {
        return s.length() >= 2 && s.startsWith("\"") && s.endsWith("\"") ? s.substring(1, s.length() - 1) : s;
    }

    // --- storage card ------------------------------------------------------------------------------------------
    /**
     * "state": none | mounted | checking | unmountable | unsupported | formatting
     * mounted: "path", "label", "fsType", "uuid".  A card that needs formatting: "diskId", "description", "size".
     */
    private Bundle card() {
        StorageManager sm = getContext().getSystemService(StorageManager.class);
        Bundle b = ok();
        DiskInfo sd = null;
        for (DiskInfo d : sm.getDisks()) {
            if (d.isSd()) { sd = d; break; }
        }
        if (sd == null) {
            b.putString("state", "none");
            return b;
        }
        b.putString("diskId", sd.getId());
        b.putString("description", sd.getDescription());
        b.putLong("size", sd.size);
        if (sFormatting.get()) {
            b.putString("state", "formatting");
            return b;
        }
        VolumeInfo vol = null;
        for (VolumeInfo v : sm.getVolumes()) {
            if (v.getType() == VolumeInfo.TYPE_PUBLIC && sd.getId().equals(v.getDiskId())) { vol = v; break; }
        }
        if (vol == null) {
            // No partition Android can read (or an adopted card from another device).
            b.putString("state", "unsupported");
            return b;
        }
        switch (vol.getState()) {
            case VolumeInfo.STATE_MOUNTED:
            case VolumeInfo.STATE_MOUNTED_READ_ONLY:
                b.putString("state", "mounted");
                b.putString("path", vol.getPath() != null ? vol.getPath().getPath() : "");
                b.putString("label", vol.fsLabel);
                b.putString("fsType", vol.fsType);
                b.putString("uuid", vol.fsUuid);
                break;
            case VolumeInfo.STATE_CHECKING:
            case VolumeInfo.STATE_UNMOUNTED:
                b.putString("state", "checking");
                break;
            case VolumeInfo.STATE_FORMATTING:
                b.putString("state", "formatting");
                break;
            default:
                b.putString("state", "unmountable");
                break;
        }
        return b;
    }

    /**
     * Erases the card and formats it as portable storage (exFAT or FAT32, vold's choice by size): readable by a
     * PC and by the emulators. extras: "diskId" from "card", and "confirm" = true, which the launcher sets only
     * after the player chose "Erase" on a screen that names the card. Returns at once; poll "card".
     */
    private Bundle formatCard(Bundle extras) {
        final String diskId = extras.getString("diskId");
        if (diskId == null || !extras.getBoolean("confirm", false)) return fail("not confirmed");
        final StorageManager sm = getContext().getSystemService(StorageManager.class);
        // only the SD card "card" names: never another disk (a USB drive) whose id was passed by mistake
        boolean sd = false;
        for (DiskInfo d : sm.getDisks()) sd |= d.isSd() && diskId.equals(d.getId());
        if (!sd) return fail("not the SD card: " + diskId);
        if (!sFormatting.compareAndSet(false, true)) return fail("busy");
        new Thread(() -> {
            try {
                Log.i(TAG, "formatting " + diskId + " as portable");
                sm.partitionPublic(diskId);
            } catch (RuntimeException e) {
                Log.w(TAG, "format failed", e);
            } finally {
                sFormatting.set(false);
            }
        }, "HypnosFirstRun-format").start();
        Bundle b = ok();
        b.putString("state", "formatting");
        return b;
    }

    // --- helpers -----------------------------------------------------------------------------------------------
    private static Bundle ok() {
        Bundle b = new Bundle();
        b.putBoolean("ok", true);
        return b;
    }

    private static Bundle fail(String why) {
        Bundle b = new Bundle();
        b.putBoolean("ok", false);
        b.putString("error", why);
        return b;
    }

    // Not a data provider: call() only.
    @Override public Cursor query(Uri u, String[] p, String s, String[] a, String o) { return null; }
    @Override public String getType(Uri u) { return null; }
    @Override public Uri insert(Uri u, ContentValues v) { return null; }
    @Override public int delete(Uri u, String s, String[] a) { return 0; }
    @Override public int update(Uri u, ContentValues v, String s, String[] a) { return 0; }
}
