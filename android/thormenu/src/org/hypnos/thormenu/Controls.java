package org.hypnos.thormenu;

import android.app.ActivityManager;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothManager;
import android.content.ContentResolver;
import android.content.Context;
import android.content.SharedPreferences;
import android.hardware.devicestate.DeviceState;
import android.hardware.devicestate.DeviceStateManager;
import android.hardware.devicestate.DeviceStateRequest;
import android.hardware.display.DisplayManager;
import android.media.AudioManager;
import android.net.wifi.WifiManager;
import android.os.BatteryManager;
import android.provider.Settings;
import android.util.Log;
import android.view.Display;
import android.view.Surface;

import java.util.ArrayList;
import java.util.Map;
import java.util.TreeSet;

/**
 * Every control's backend, read and written on ThorMenu's worker thread (never the UI thread). Where each one goes
 * and why is docs/gaming-lineage/thormenu.md's control table; in short:
 *   hypnos-hwd (PROTOCOL.md)   performance, GPU boost, fan, stick lights, controller style/triggers (PAD), charge
 *                              bypass (BYPASS, where the Thor has a node), statistics
 *   framework                  screen mode (device states), each screen's brightness (DisplayManager, per display),
 *                              volume, refresh rate, haptics, Wi-Fi, Bluetooth, USB, controller-to-screen (input
 *                              association), force landscape
 *   LineageOS                  charging control, for "Direct power" when hwd has no BYPASS
 * ThorMenu writes no sysfs node itself (one writer per node: hypnos-hwd).
 */
final class Controls {
    private static final String TAG = "ThorMenu";
    /** the Thor's controller (AynParts' DisplayUtils.CONTROLLER_DESCRIPTOR, hardware/ayn) */
    static final String PAD_DESCRIPTOR = "90dfbbe0bbbab74642c53cae4ae0aa640d40ec21";

    /** what the menu shows; null/-1 fields are "unavailable" rows */
    static final class Snapshot {
        String caps = "";
        int screen = Options.STATE_DUAL;
        float top = -1, bottom = -1, volume = -1;  // 0..1
        int perf = -1, fan = -1, leds = -1, ledLevel = -1, padStyle = -1, triggers = -1, autoLock = 0, usb = -1;
        int padLayout = -1;          // the pad's layout whatever its lock (Options.padLayoutIndex)
        Boolean padLocked;           // every input ignored ("Lock controller"); null: no pad settings here
        String fanRaw, profiled;   // profiled: the game whose profile holds (agent 9), or null
        boolean profiledFan;       // that profile sets the fan: the fan row edits the profile
        int dock = -1;             // the DOCKED device state's id, where the ROM has one (agent 5), or -1
        boolean external;          // an external display (USB-C DisplayPort) is connected and lit
        Boolean bypass, haptics, wifi, bluetooth, landscape;
        int[] rates = new int[0];  // the top panel's (none while it is off: topOff)
        boolean topOff;
        int rate = -1;
        Map<String, String> stats = new java.util.HashMap<>();
    }

    private final Context c;
    private final ContentResolver cr;
    private final DisplayManager dm;
    private final AudioManager audio;
    private final SharedPreferences prefs;
    private final DeviceStateManager states;
    private volatile int screenState = Options.STATE_DUAL;

    Controls(Context context) {
        c = context;
        cr = context.getContentResolver();
        dm = context.getSystemService(DisplayManager.class);
        audio = context.getSystemService(AudioManager.class);
        prefs = context.createDeviceProtectedStorageContext().getSharedPreferences("thormenu", Context.MODE_PRIVATE);
        DeviceStateManager d = null;
        try {
            d = context.getSystemService(DeviceStateManager.class);
            if (d != null) d.registerCallback(Runnable::run, new DeviceStateManager.DeviceStateCallback() {
                @Override public void onDeviceStateChanged(DeviceState s) { screenState = s.getIdentifier(); }
            });
        } catch (Throwable e) {
            Log.w(TAG, "device states", e);
        }
        states = d;
    }

    // ---- displays ----------------------------------------------------------------------------------------------

    /**
     * A panel by its physical address (Options.TOP_PANEL/BOTTOM_PANEL), or null while it is disabled (its device
     * state turns it off: a disabled display leaves the list). Logical ids don't say which panel is which: in "Only
     * bottom screen" the bottom panel is display 0. Where the unique ids can't be read (not a Thor, or the hidden
     * getter gone): the default display as the top and the other built-in one as the bottom.
     */
    Display panel(int kind) {
        Display[] builtIn = dm.getDisplays(DisplayManager.DISPLAY_CATEGORY_BUILT_IN_DISPLAYS);
        boolean known = false;
        for (Display d : builtIn) {
            int k = Options.panelKind(uniqueId(d));
            if (k == kind) return d;
            known |= k >= 0;
        }
        if (known) return null;
        for (Display d : builtIn) if ((d.getDisplayId() == Display.DEFAULT_DISPLAY) == (kind == Options.SCREEN_TOP)) return d;
        return null;
    }

    Display topDisplay() { return panel(Options.SCREEN_TOP); }
    Display bottomDisplay() { return panel(Options.SCREEN_BOTTOM); }

    /**
     * The display the menu opens on (Options.menuDisplay): a lit one, from the device state and each display's power
     * state. Docked: the external display; the bottom panel off: the top one. Never null.
     */
    Display menuDisplay() {
        Display[] all = dm.getDisplays();
        int[] ids = new int[all.length], kinds = new int[all.length];
        boolean[] on = new boolean[all.length];
        int n = 0;
        for (Display d : all) {
            int k = Options.panelKind(uniqueId(d));
            if (k < 0) k = Sys.isExternal(d) ? Options.SCREEN_EXTERNAL : -1;
            if (k < 0) continue; // (virtual displays: a recording, a cast)
            ids[n] = d.getDisplayId();
            kinds[n] = k;
            on[n] = isLit(d.getState());
            n++;
        }
        if (n > 0 && Options.panelKind(uniqueId(all[0])) < 0 && kinds[0] != Options.SCREEN_EXTERNAL) {
            // (no panel ids readable: the old rule, the default display as the top)
            for (int i = 0; i < n; i++) if (ids[i] == Display.DEFAULT_DISPLAY) kinds[i] = Options.SCREEN_TOP;
        }
        int id = Options.menuDisplay(screenState, dockState(),
            java.util.Arrays.copyOf(ids, n), java.util.Arrays.copyOf(kinds, n), java.util.Arrays.copyOf(on, n));
        Display d = dm.getDisplay(id);
        return d != null ? d : dm.getDisplay(Display.DEFAULT_DISPLAY);
    }

    /** a display power state that shows a picture (on, VR, on while the CPU sleeps) */
    static boolean isLit(int state) {
        return state == Display.STATE_ON || state == Display.STATE_VR || state == Display.STATE_ON_SUSPEND;
    }

    int screenState() { return screenState; }

    /**
     * Stock's Mode tab: both screens, the top only, the bottom only. Through device states (LineageOS's own Thor
     * configuration: device/ayn/odin2thor configs/display/device_state_configuration.xml and
     * display_layout_configuration.xml, which enable and disable each display per state), so the framework moves
     * the apps and powers the panel down itself. DeviceStateManager.requestBaseStateOverride (CONTROL_DEVICE_STATE)
     * holds while ThorMenu's process lives (it is persistent); both screens = the override cancelled.
     *
     * A dark panel's digitiser is let go of by hypnos-hwd (agent 5's TOUCH top|bottom ON|OFF: the device grabbed, no
     * driver node written), in the order thormenu.md's S5 uses: touch off before the panel goes dark, back after it is lit.
     * Each screen's digitiser is tied to its display (device/ayn/odin2thor configs/idc: touch.displayId), so the
     * framework may already drop a disabled display's touches; the grab doesn't rely on that (unverified on a Thor).
     */
    boolean setScreenState(int state) {
        if (states == null) return false;
        final int dock = dockState();
        final boolean[] touch = Options.touchFor(state, dock);
        final String[] names = { "top", "bottom" };
        for (int w = 0; w < 2; w++) if (!touch[w]) Hwd.ok("TOUCH " + names[w] + " OFF");
        boolean ok;
        try {
            if (state == Options.STATE_DUAL) states.cancelBaseStateOverride();
            else states.requestBaseStateOverride(DeviceStateRequest.newBuilder(state).build(), Runnable::run, null);
            ok = true;
        } catch (Throwable e) {
            Log.w(TAG, "screen state " + state, e);
            ok = false;
        }
        // (on failure every digitiser is given back: never a lit panel that ignores touch)
        for (int w = 0; w < 2; w++) if (touch[w] || !ok) Hwd.ok("TOUCH " + names[w] + " ON");
        return ok;
    }

    /**
     * Dock mode: both built-in screens off, the external display only. Not one of the Thor's three device states at
     * lineage-24.0; agent 5 adds a fourth named DOCKED (thormenu.md). Its id, looked up by name, or -1.
     */
    int dockState() {
        if (states == null) return -1;
        try {
            for (DeviceState d : states.getSupportedDeviceStates()) if ("DOCKED".equals(d.getName())) return d.getIdentifier();
        } catch (Throwable e) {
            Log.w(TAG, "device states", e);
        }
        return -1;
    }

    /** a screen's brightness 0..1 (the framework's own scale, as the brightness slider) or -1 */
    float brightness(Display d) {
        if (d == null) return -1;
        try { return dm.getBrightness(d.getDisplayId(), DisplayManager.BRIGHTNESS_UNIT_PERCENTAGE) / 100f; } catch (Throwable e) { return -1; }
    }

    /** a lit external display (USB-C DisplayPort, HDMI), or null */
    Display externalDisplay() {
        for (Display d : dm.getDisplays()) if (Sys.isExternal(d) && isLit(d.getState())) return d;
        return null;
    }

    /** brightness 0..1 with no floor (dock mode's dark top panel); the menu's sliders keep 1% (setBrightness) */
    boolean setBrightnessRaw(Display d, float v) {
        if (d == null) return false;
        try {
            dm.setBrightness(d.getDisplayId(), Math.max(0f, v) * 100f, DisplayManager.BRIGHTNESS_UNIT_PERCENTAGE);
            return true;
        } catch (Throwable e) {
            Log.w(TAG, "brightness", e);
            return false;
        }
    }

    boolean setBrightness(Display d, float v) {
        if (d == null) return false;
        try {
            dm.setBrightness(d.getDisplayId(), Math.max(0.01f, v) * 100f, DisplayManager.BRIGHTNESS_UNIT_PERCENTAGE);
            return true;
        } catch (Throwable e) {
            Log.w(TAG, "brightness", e);
            return false;
        }
    }

    float volume() {
        int max = audio.getStreamMaxVolume(AudioManager.STREAM_MUSIC);
        return max <= 0 ? -1 : audio.getStreamVolume(AudioManager.STREAM_MUSIC) / (float) max;
    }

    void setVolume(float v) {
        int max = audio.getStreamMaxVolume(AudioManager.STREAM_MUSIC);
        audio.setStreamVolume(AudioManager.STREAM_MUSIC, Math.round(v * max), 0);
    }

    /** the volume slider's step: one of the stream's own steps */
    float volumeStep() {
        int max = audio.getStreamMaxVolume(AudioManager.STREAM_MUSIC);
        return max <= 0 ? 0.1f : 1f / max;
    }

    // ---- refresh rate (stock: "120 FPS mode"): the top screen's rates; peak and min both, so the rate is held -----
    /**
     * The rates the given panel offers (the Refresh rate row is the top screen's: topDisplay(), found by its physical
     * address, never the default display, which is the bottom panel in "Only bottom screen"); none for null (the panel
     * is off: the row is dimmed and says so).
     */
    static int[] rates(Display d) {
        TreeSet<Integer> s = new TreeSet<>();
        if (d != null) for (Display.Mode m : d.getSupportedModes()) s.add(Math.round(m.getRefreshRate()));
        int[] out = new int[s.size()];
        int i = 0;
        for (int r : s) out[i++] = r;
        return out;
    }

    boolean setRate(int hz) {
        // Settings.System.PEAK_REFRESH_RATE / MIN_REFRESH_RATE (hidden names; frameworks/base Settings.java)
        boolean a = Settings.System.putFloat(cr, "peak_refresh_rate", hz);
        boolean b = Settings.System.putFloat(cr, "min_refresh_rate", hz);
        return a && b;
    }

    // ---- the whole snapshot ----------------------------------------------------------------------------------------
    /**
     * Every backend read (worker). Never throws: a backend that fails in a way not foreseen (a framework call throwing on
     * this build) gives a snapshot of unknowns, its rows dimmed, instead of an exception that would end the worker
     * thread and with it ThorMenu's persistent process, mid-game.
     */
    Snapshot load() {
        try {
            return read();
        } catch (RuntimeException e) {
            Log.w(TAG, "a backend failed: its rows show as unavailable", e);
            Snapshot s = new Snapshot();
            s.screen = screenState;
            return s;
        }
    }

    private Snapshot read() {
        Snapshot s = new Snapshot();
        String caps = Hwd.request("CAPS");
        s.caps = caps == null ? "" : caps;
        s.screen = screenState;
        s.top = brightness(topDisplay());
        s.bottom = brightness(bottomDisplay());
        s.volume = volume();

        Map<String, String> active = Options.kv(Hwd.request("PROFILE ACTIVE"));
        s.profiled = active.get("active") != null && !"none".equals(active.get("active")) ? active.get("active") : null;
        s.perf = s.profiled != null && active.containsKey("perf") ? Options.indexOf(Options.PERF, active.get("perf"))
            : Options.perfIndex(Options.kv(Hwd.request("PERF")));
        s.dock = dockState();
        s.external = externalDisplay() != null;
        Map<String, String> fan = Options.kv(Hwd.request("FAN"));
        s.fanRaw = fan.get("mode");
        s.profiledFan = s.profiled != null && active.containsKey("fan");
        s.fan = Options.indexOf(Options.FAN, s.profiledFan ? active.get("fan") : s.fanRaw);
        Map<String, String> leds = Options.kv(Hwd.request("LEDS"));
        s.leds = Options.indexOf(Options.LEDS, leds.get("mode"));
        s.ledLevel = levelIndex(leds.get("level"));
        String pad = Hwd.request("PAD");
        if (pad != null) {
            Map<String, String> p = Options.kv(pad);
            s.padStyle = Options.padStyleIndex(p);
            s.padLayout = Options.padLayoutIndex(p);
            s.padLocked = Options.padLocked(p);
            s.triggers = Options.indexOf(Options.TRIGGERS, p.get("triggers"));
        }
        s.autoLock = Math.max(0, Options.indexOf(Options.AUTO_LOCK, prefs.getString("auto_lock", "free")));
        s.bypass = bypass(s.caps);
        s.haptics = Settings.System.getInt(cr, Settings.System.HAPTIC_FEEDBACK_ENABLED, 1) != 0;
        s.landscape = prefs.getBoolean("landscape", false);
        Display top = topDisplay();
        s.topOff = top == null;
        s.rates = rates(top);
        float peak = Settings.System.getFloat(cr, "peak_refresh_rate", 0f);
        for (int i = 0; i < s.rates.length; i++) if (Math.round(peak) == s.rates[i]) s.rate = i;
        WifiManager wifi = c.getSystemService(WifiManager.class);
        s.wifi = wifi == null ? null : wifi.isWifiEnabled();
        BluetoothAdapter bt = btAdapter();
        try { s.bluetooth = bt == null ? null : bt.isEnabled(); } catch (SecurityException e) { s.bluetooth = null; }
        long usb = Sys.usbFunctions(c);
        s.usb = usb < 0 ? -1 : (usb & Sys.USB_MTP) != 0 ? 1 : 0;
        s.stats = stats();
        return s;
    }

    /** the statistics line: hwd's STATS, memory and battery from Android where hwd has none (PROTOCOL.md) */
    Map<String, String> stats() {
        try {
            return readStats();
        } catch (RuntimeException e) {
            Log.w(TAG, "stats", e);
            return new java.util.HashMap<>();
        }
    }

    private Map<String, String> readStats() {
        Map<String, String> m = Options.kv(Hwd.request("STATS"));
        if (!m.containsKey("mem_used_mb")) {
            ActivityManager.MemoryInfo mi = new ActivityManager.MemoryInfo();
            c.getSystemService(ActivityManager.class).getMemoryInfo(mi);
            m.put("mem_used_mb", Long.toString((mi.totalMem - mi.availMem) >> 20));
            m.put("mem_total_mb", Long.toString(mi.totalMem >> 20));
        }
        if (!m.containsKey("battery")) {
            BatteryManager b = c.getSystemService(BatteryManager.class);
            m.put("battery", Integer.toString(b.getIntProperty(BatteryManager.BATTERY_PROPERTY_CAPACITY)));
        }
        return m;
    }

    private static int levelIndex(String level) {
        if (level == null) return -1;
        try {
            int l = Integer.parseInt(level);
            return l <= 64 ? 0 : l <= 140 ? 1 : 2;
        } catch (NumberFormatException e) {
            return -1;
        }
    }

    static final String[] LED_LEVELS = { "Low", "Medium", "High" };
    static final String[] LED_LEVEL_WORDS = { "low", "medium", "high" };

    // ---- setters (true: done) ------------------------------------------------------------------------------------
    /**
     * Performance mode. While a profiled game is in front (agent 9: hwd's "active"), the row edits that game's profile
     * (PROFILE SET <pkg> perf=.. gpuboost=..), which hwd applies at once; otherwise the system-wide PERF SET.
     */
    boolean setPerf(int i, String activeGame) {
        Options.Choice ch = Options.PERF[i];
        if (activeGame != null) return Hwd.ok("PROFILE SET " + activeGame + " perf=" + ch.value + " gpuboost=" + (ch.extra ? "on" : "off"));
        boolean ok = Hwd.ok("PERF SET " + ch.value);
        if (Options.hasCap(Hwd.request("CAPS"), "gpuboost")) Hwd.ok("GPUBOOST " + (ch.extra ? "on" : "off"));
        return ok;
    }

    /** the fan: the profiled game's own (when its profile sets one), else the system's (Options.fanLine) */
    boolean setFan(int i, String activeGame, boolean profiledFan) {
        return Hwd.ok(Options.fanLine(Options.FAN[i].value, activeGame, profiledFan));
    }

    /** a screen's brightness changed here: the stick lights' level follows it (LEDS FOLLOW; hwd reads no backlight) */
    void ledsFollow(float brightness) {
        if (Options.hasCap(Hwd.request("CAPS"), "leds")) Hwd.ok(Options.ledsFollow(brightness));
    }

    boolean setLeds(int i) { return Hwd.ok("LEDS MODE " + Options.LEDS[i].value); }

    boolean setLedLevel(int i) { return Hwd.ok("LEDS LEVEL " + LED_LEVEL_WORDS[i]); }

    /** "Lock controller": every input of the built-in pad ignored, or none (the layout stays as it is) */
    boolean setPadLock(boolean on) {
        return Hwd.ok("PAD IGNORE " + (on ? Options.PAD_IGNORE_ALL : Options.PAD_IGNORE_NONE));
    }

    /** the pad's layout alone (Options.PAD_STYLE below PAD_LAYOUTS); the lock stays as it is */
    boolean setPadLayout(int i) {
        return i >= 0 && i < Options.PAD_LAYOUTS && Hwd.ok("PAD LAYOUT " + Options.PAD_STYLE[i].value);
    }

    /** controller style through hwd's PAD (agent 5): a layout, or every input ignored ("Ban on use") */
    boolean setPadStyle(int i) {
        String v = Options.PAD_STYLE[i].value;
        if (v.equals("ban")) return Hwd.ok("PAD IGNORE " + Options.PAD_IGNORE_ALL);
        return Hwd.ok("PAD IGNORE " + Options.PAD_IGNORE_NONE) & Hwd.ok("PAD LAYOUT " + v);
    }

    boolean setTriggers(int i) { return Hwd.ok("PAD TRIGGERS " + Options.TRIGGERS[i].value); }

    /** the controller tied to a screen, or free; kept, and put back at each start (App) as AynParts does at boot */
    boolean setAutoLock(int i) {
        String v = Options.AUTO_LOCK[i].value;
        prefs.edit().putString("auto_lock", v).apply();
        return applyAutoLock();
    }

    boolean applyAutoLock() {
        String v = prefs.getString("auto_lock", "free");
        String id = null;
        if (v.equals("primary")) id = uniqueId(topDisplay());
        else if (v.equals("secondary")) id = uniqueId(bottomDisplay());
        if (!v.equals("free") && id == null) return false;
        return Sys.associateInput(c, PAD_DESCRIPTOR, id);
    }

    static String uniqueId(Display d) {
        if (d == null) return null;
        try { return (String) Display.class.getMethod("getUniqueId").invoke(d); } catch (Throwable e) { return null; }
    }

    /** "Direct power": hwd's BYPASS where it has one; else LineageOS's charging control, held at the current level */
    Boolean bypass(String caps) {
        if (Options.hasCap(caps, "bypass")) {
            String r = Hwd.request("BYPASS");
            return r == null ? null : r.trim().startsWith("on");
        }
        String en = Sys.lineageGet(cr, "charging_control_enabled");
        if (en == null) return null;
        return "1".equals(en) && "3".equals(Sys.lineageGet(cr, "charging_control_mode"));
    }

    boolean setBypass(String caps, boolean on) {
        if (Options.hasCap(caps, "bypass")) return Hwd.ok("BYPASS " + (on ? "on" : "off"));
        if (!on) return Sys.lineagePut(cr, "charging_control_enabled", "0");
        // LineageSettings.System.CHARGING_CONTROL_MODE 3 = LIMIT, CHARGING_CONTROL_LIMIT 70..100 (lineage-sdk)
        int level = c.getSystemService(BatteryManager.class).getIntProperty(BatteryManager.BATTERY_PROPERTY_CAPACITY);
        int limit = Math.max(70, Math.min(100, level));
        return Sys.lineagePut(cr, "charging_control_mode", "3")
            && Sys.lineagePut(cr, "charging_control_charging_limit", Integer.toString(limit))
            && Sys.lineagePut(cr, "charging_control_enabled", "1");
    }

    boolean setHaptics(boolean on) {
        return Settings.System.putInt(cr, Settings.System.HAPTIC_FEEDBACK_ENABLED, on ? 1 : 0);
    }

    boolean setLandscape(boolean on) {
        prefs.edit().putBoolean("landscape", on).apply();
        return applyLandscape();
    }

    boolean applyLandscape() {
        boolean on = prefs.getBoolean("landscape", false);
        Display d = dm.getDisplay(Display.DEFAULT_DISPLAY);
        int rot = Surface.ROTATION_90;
        if (d != null) {
            Display.Mode m = d.getMode();
            int r = d.getRotation();
            boolean wide = (r == Surface.ROTATION_0 || r == Surface.ROTATION_180) == (m.getPhysicalWidth() > m.getPhysicalHeight());
            if (wide) rot = r; // (already landscape: hold that one)
        }
        return Sys.forceLandscape(Display.DEFAULT_DISPLAY, on, rot);
    }

    @SuppressWarnings("deprecation")
    boolean setWifi(boolean on) {
        WifiManager w = c.getSystemService(WifiManager.class);
        return w != null && w.setWifiEnabled(on);
    }

    @SuppressWarnings({"deprecation", "MissingPermission"})
    boolean setBluetooth(boolean on) {
        BluetoothAdapter b = btAdapter();
        if (b == null) return false;
        try { return on ? b.enable() : b.disable(); } catch (SecurityException e) { return false; }
    }

    private BluetoothAdapter btAdapter() {
        BluetoothManager m = c.getSystemService(BluetoothManager.class);
        return m == null ? null : m.getAdapter();
    }

    boolean setUsb(int i) { return Sys.setUsbFunctions(c, i == 1 ? Sys.USB_MTP : Sys.USB_NONE); }

    static ArrayList<String> rateLabels(int[] rates) {
        ArrayList<String> l = new ArrayList<>();
        for (int r : rates) l.add(r + " Hz");
        return l;
    }
}
