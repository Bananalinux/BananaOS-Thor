package org.bananaos.thormenu;

import java.util.HashMap;
import java.util.Map;

/**
 * What each of the menu's choices is called on screen and what it is in the backend: the one place where the stock
 * Thor's names (docs/gaming-lineage/thormenu.md, the control table) meet banana-hwd's words (PROTOCOL.md). Pure Java,
 * tested by tests/host.
 */
public final class Options {
    private Options() { }

    /** a choice: its label and the backend word it stands for */
    public static final class Choice {
        public final String label, value;
        public final boolean extra; // also: GPUBOOST on (perf "High")
        Choice(String label, String value, boolean extra) { this.label = label; this.value = value; this.extra = extra; }
    }

    // ---- performance mode: stock "Standard / Medium / High"; "Power saving" is ours (the lead's four profile names,
    // shared with agent 6's hwd profiles and agent 9's per-game profiles). hwd: PERF SET <profile>, GPUBOOST on|off
    public static final Choice[] PERF = {
        new Choice("Power saving", "powersave", false),
        new Choice("Standard", "balanced", false),
        new Choice("Medium", "performance", false),
        new Choice("High", "superdrastic", true),
    };

    // ---- fan: stock "Quiet / Smart / Sports"; "Max" stands for stock's custom mode at full speed (firmware
    // 1.0.0.293). hwd: FAN MODE <profile>. "Smart" is the kernel's own curve (hwd's "stock")
    public static final Choice[] FAN = {
        new Choice("Quiet", "quiet", false),
        new Choice("Smart", "stock", false),
        new Choice("Sports", "aggressive", false),
        new Choice("Max", "max", false),
    };

    // ---- stick lights: stock "Ambient LED" (on/off); on is a colour, plus hwd's battery and game-system modes
    public static final Choice[] LEDS = {
        new Choice("Off", "off", false),
        new Choice("On", "color", false),
        new Choice("Battery", "battery", false),
        new Choice("Game system", "system", false),
    };

    // ---- controller ("Handle style"): stock "Xbox layout / Standard layout / Ban on use". The moorechip driver's
    // layouts are xbox and nintendo (hardware/ayn AynParts arrays.xml); "Ban on use" is the driver's ignore mask
    // with every input ignored (fffff, AynParts' "all"). hwd: PAD LAYOUT <l>, PAD IGNORE <mask>
    public static final Choice[] PAD_STYLE = {
        new Choice("Xbox layout", "xbox", false),
        new Choice("Standard layout", "nintendo", false),
        new Choice("Ban on use", "ban", false),
    };
    public static final String PAD_IGNORE_ALL = "fffff", PAD_IGNORE_NONE = "0";

    // ---- triggers (Thor Settings > Controller: L2/R2 mode). hwd: PAD TRIGGERS <m>
    public static final Choice[] TRIGGERS = {
        new Choice("Analog", "analog", false),
        new Choice("Digital", "digital", false),
        new Choice("Both", "both", false),
    };

    // ---- "Auto-lock": which screen the controller is tied to (AynParts' gamepad display focus values)
    public static final Choice[] AUTO_LOCK = {
        new Choice("Off (follows touch)", "free", false),
        new Choice("Top screen", "primary", false),
        new Choice("Bottom screen", "secondary", false),
    };

    // ---- screen mode: stock's Mode tab, in stock's words; the values are device/ayn/odin2thor's device states
    // (configs/display/device_state_configuration.xml: 0 DUAL_SCREEN, 1 TOP_SCREEN_ONLY, 2 BOTTOM_SCREEN_ONLY)
    public static final int STATE_DUAL = 0, STATE_TOP_ONLY = 1, STATE_BOTTOM_ONLY = 2;
    public static final String[] SCREEN_MODE = { "Dual-screen display", "Only top screen", "Only bottom screen" };

    public static final String DOCKED_LABEL = "Docked (external display only)";
    private static final String[] SCREEN_MODE_DOCK = { SCREEN_MODE[0], SCREEN_MODE[1], SCREEN_MODE[2], DOCKED_LABEL };

    /** the Screens row's choices: stock's three, and dock mode where the ROM has a DOCKED device state */
    public static String[] screenChoices(boolean dock) { return dock ? SCREEN_MODE_DOCK : SCREEN_MODE; }

    /** a device state as the Screens row's index: 0-2 as themselves, the DOCKED state as 3, anything else -1 */
    public static int screenIndex(int state, int dockState) {
        if (state >= STATE_DUAL && state <= STATE_BOTTOM_ONLY) return state;
        return dockState >= 0 && state == dockState ? 3 : -1;
    }

    /**
     * Which digitisers take touch in a device state, {top, bottom}: a dark panel must not (thor-features measured 24
     * stray touches on a dark bottom panel). The dock state has both internal panels off.
     */
    public static boolean[] touchFor(int state, int dockState) {
        if (dockState >= 0 && state == dockState) return new boolean[] { false, false };
        return new boolean[] { state != STATE_BOTTOM_ONLY, state != STATE_TOP_ONLY };
    }

    /** the Thor key held: the bottom screen off, or both on again (stock's long press) */
    public static int stateAfterHold(int state) {
        return state == STATE_DUAL ? STATE_TOP_ONLY : STATE_DUAL;
    }

    /** the display the menu is drawn on in a device state: the bottom screen unless it is off (stock: bottom only) */
    public static boolean menuOnBottom(int state) {
        return state != STATE_TOP_ONLY;
    }

    public static int indexOf(Choice[] cs, String value) {
        if (value == null) return -1;
        for (int i = 0; i < cs.length; i++) if (cs[i].value.equals(value)) return i;
        return -1;
    }

    /** PERF's reply (profile=.. gpu_boost=..) as an index of PERF, or -1 */
    public static int perfIndex(Map<String, String> perf) {
        int i = indexOf(PERF, perf.get("profile"));
        if (i < 0 && "ui".equals(perf.get("profile"))) i = indexOf(PERF, "balanced"); // (hwd's menu profile)
        return i;
    }

    /** the PAD reply as an index of PAD_STYLE: an ignore mask of everything is "Ban on use" whatever the layout */
    public static int padStyleIndex(Map<String, String> pad) {
        String mask = pad.containsKey("ignore") ? pad.get("ignore") : pad.get("ignore_mask"); // (hwd's PAD says "ignore")
        if (mask != null && mask.equalsIgnoreCase(PAD_IGNORE_ALL)) return indexOf(PAD_STYLE, "ban");
        return indexOf(PAD_STYLE, pad.get("layout"));
    }

    /** a step left (-1) or right (+1) through n choices, wrapping; from "unknown" (-1) right is the first */
    public static int step(int at, int dir, int n) {
        if (n <= 0) return -1;
        if (at < 0) return dir > 0 ? 0 : n - 1;
        return ((at + dir) % n + n) % n;
    }

    /** an hwd payload's key=value words (PROTOCOL.md: "a key the kernel gives no value for is left out") */
    public static Map<String, String> kv(String payload) {
        Map<String, String> m = new HashMap<>();
        if (payload == null) return m;
        for (String w : payload.trim().split("\\s+")) {
            int e = w.indexOf('=');
            if (e > 0 && e < w.length() - 1) m.put(w.substring(0, e), w.substring(e + 1));
        }
        return m;
    }

    /** CAPS' words: does the daemon have this one */
    public static boolean hasCap(String caps, String word) {
        if (caps == null) return false;
        for (String w : caps.trim().split("\\s+")) if (w.equals(word)) return true;
        return false;
    }

    /** a percentage 0-100 from a 0..1 fraction, rounded */
    public static int pct(float f) {
        return Math.round(Math.max(0f, Math.min(1f, f)) * 100f);
    }
}
