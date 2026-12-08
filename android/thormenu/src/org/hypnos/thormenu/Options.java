package org.hypnos.thormenu;

import java.util.HashMap;
import java.util.Map;

/**
 * What each of the menu's choices is called on screen and what it is in the backend: the one place where the stock
 * Thor's names (docs/gaming-lineage/thormenu.md, the control table) meet hypnos-hwd's words (PROTOCOL.md). Pure Java,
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
    // shared with agent 6's hwd profiles and agent 9's per-game profiles). hwd: PERF SET <profile>, GPUBOOST on|off.
    // On screen they are named for what they do, in rising order (docs/gaming-lineage/structure.md, finding T4):
    // stock's "Standard, Medium, High" reads as if Medium were the lowest.
    public static final Choice[] PERF = {
        new Choice("Power saving", "powersave", false),
        new Choice("Balanced", "balanced", false),
        new Choice("High", "performance", false),
        new Choice("Max", "superdrastic", true),
    };

    // ---- fan: stock "Quiet / Smart / Sports"; "Max" stands for stock's custom mode at full speed (firmware
    // 1.0.0.293). hwd: FAN MODE <profile>. "Smart" is the kernel's own curve (hwd's "stock")
    // On screen: Quiet, Auto, Strong, Max (stock's "Smart" and "Sports" say nothing about how loud each is).
    public static final Choice[] FAN = {
        new Choice("Quiet", "quiet", false),
        new Choice("Auto", "stock", false),
        new Choice("Strong", "aggressive", false),
        new Choice("Max", "max", false),
    };

    // ---- stick lights: stock "Ambient LED" (on/off); on is a colour, plus hwd's battery and game-system modes
    public static final Choice[] LEDS = {
        new Choice("Off", "off", false),
        new Choice("One colour", "color", false),
        new Choice("Battery level", "battery", false),
        new Choice("Game system", "system", false),
        // (the colour the launcher last sent with LEDS SCREEN: the focused game's art; a state left on it shows as chosen)
        new Choice("Follow the screen", "screen", false),
    };

    /** LEDS FOLLOW for a screen brightness of 0..1: the lights' level scaled by it (PROTOCOL.md: 0-255) */
    public static String ledsFollow(float brightness) {
        return "LEDS FOLLOW " + Math.round(Math.max(0f, Math.min(1f, brightness)) * 255f);
    }

    /**
     * The fan row's line. While a profiled game is in front and its profile sets the fan (profiledFan), the row edits
     * that profile, as the performance row does (hwd applies it at once): a global FAN MODE would be undone when the
     * game leaves. Otherwise the system-wide mode.
     */
    public static String fanLine(String value, String activeGame, boolean profiledFan) {
        return activeGame != null && profiledFan ? "PROFILE SET " + activeGame + " fan=" + value : "FAN MODE " + value;
    }

    /**
     * How long hypnos-hwd's event connection waits before it is opened again. A connection that was up and ended
     * (the daemon restarted: init does that at vendor.post_boot.parsed=1) is opened again at once, so the Thor key and
     * the foreground list are not lost for ten seconds; one that never opened, or was closed as soon as it opened
     * (no daemon, the 17th client), backs off.
     */
    public static final long HWD_RETRY_NOW_MS = 200, HWD_RETRY_MS = 10000, HWD_LIVED_MS = 2000;
    public static long hwdRetryMs(boolean wasConnected, long livedMs) {
        return wasConnected && livedMs >= HWD_LIVED_MS ? HWD_RETRY_NOW_MS : HWD_RETRY_MS;
    }

    // ---- controller ("Handle style"): stock "Xbox layout / Standard layout / Ban on use". The moorechip driver's
    // layouts are xbox and nintendo (hardware/ayn AynParts arrays.xml); "Ban on use" is the driver's ignore mask
    // with every input ignored (fffff, AynParts' "all"). hwd: PAD LAYOUT <l>, PAD IGNORE <mask>
    // On screen the two layouts are one row, named by where A is, and "Ban on use" is a switch of its own ("Lock
    // controller"): as a third choice in the same row, stepping left from the first layout turned the pad off under
    // the thumb that was pressing it (structure.md, finding T1).
    public static final Choice[] PAD_STYLE = {
        new Choice("A at the bottom", "xbox", false),
        new Choice("A on the right", "nintendo", false),
        new Choice("Locked", "ban", false),
    };
    /** the layouts a player picks between: PAD_STYLE without the lock */
    public static final int PAD_LAYOUTS = 2;
    public static final String PAD_IGNORE_ALL = "fffff", PAD_IGNORE_NONE = "0";

    // ---- triggers (Thor Settings > Controller: L2/R2 mode). hwd: PAD TRIGGERS <m>
    public static final Choice[] TRIGGERS = {
        new Choice("Analog", "analog", false),
        new Choice("Digital", "digital", false),
        new Choice("Both", "both", false),
    };

    // ---- "Auto-lock": which screen the controller is tied to (AynParts' gamepad display focus values)
    public static final Choice[] AUTO_LOCK = {
        new Choice("Last touched screen", "free", false),
        new Choice("Top screen", "primary", false),
        new Choice("Bottom screen", "secondary", false),
    };

    // ---- screen mode: stock's Mode tab, in stock's words; the values are device/ayn/odin2thor's device states
    // (configs/display/device_state_configuration.xml: 0 DUAL_SCREEN, 1 TOP_SCREEN_ONLY, 2 BOTTOM_SCREEN_ONLY)
    public static final int STATE_DUAL = 0, STATE_TOP_ONLY = 1, STATE_BOTTOM_ONLY = 2;
    public static final String[] SCREEN_MODE = { "Both screens", "Top screen only", "Bottom screen only" };

    public static final String DOCKED_LABEL = "TV only (docked)";
    private static final String[] SCREEN_MODE_DOCK = { SCREEN_MODE[0], SCREEN_MODE[1], SCREEN_MODE[2], DOCKED_LABEL };

    /** the Screens row's choices: stock's three, and dock mode where the ROM has a DOCKED device state */
    public static String[] screenChoices(boolean dock) { return dock ? SCREEN_MODE_DOCK : SCREEN_MODE; }

    /** a device state as the Screens row's index: 0-2 as themselves, the DOCKED state as 3, anything else -1 */
    public static int screenIndex(int state, int dockState) {
        if (state >= STATE_DUAL && state <= STATE_BOTTOM_ONLY) return state;
        return dockState >= 0 && state == dockState ? 3 : -1;
    }

    /**
     * Which digitisers take touch in a device state, {top, bottom}: a dark panel must not (thormenu.md's S5 measured 24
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

    /**
     * The two panels' physical display ids (device/ayn/odin2thor configs/display: display_id_<id>.xml and
     * display_layout_configuration.xml): the top 6" panel and the bottom 3.92" one (its density file is 1080x1240).
     * Logical display 0 is whichever panel the device state makes default: the bottom one in "Only bottom screen".
     */
    public static final String TOP_PANEL = "4630946441858561667", BOTTOM_PANEL = "4630946482288158084";

    /** a display's unique id ("local:<physical id>") as SCREEN_TOP, SCREEN_BOTTOM, or -1 (not one of the panels) */
    public static int panelKind(String uniqueId) {
        if (uniqueId == null) return -1;
        if (uniqueId.equals("local:" + TOP_PANEL)) return SCREEN_TOP;
        if (uniqueId.equals("local:" + BOTTOM_PANEL)) return SCREEN_BOTTOM;
        return -1;
    }

    /** a display's place, for menuDisplay: the top panel, the bottom panel, or an external one (USB-C/HDMI) */
    public static final int SCREEN_TOP = 0, SCREEN_BOTTOM = 1, SCREEN_EXTERNAL = 2;

    /**
     * The display the menu opens on: one that is lit, never a dark panel.
     *   - docked (the dock state, both panels off): the first lit external display;
     *   - otherwise the bottom panel when the state keeps it on and it is lit (stock), else the top panel when lit;
     *   - else whatever is lit, external first (a state the menu doesn't know, a panel still powering up);
     *   - nothing lit at all: the top panel (the default display; the key wakes the screen before the menu opens).
     * kinds[i] and on[i] describe ids[i] (SCREEN_* and "its power state is on"). Returns a display id.
     */
    public static int menuDisplay(int state, int dockState, int[] ids, int[] kinds, boolean[] on) {
        final boolean docked = dockState >= 0 && state == dockState;
        int top = -1, bottom = -1, external = -1, any = -1;
        for (int i = 0; i < ids.length; i++) {
            if (!on[i]) continue;
            if (kinds[i] == SCREEN_TOP && top < 0) top = ids[i];
            else if (kinds[i] == SCREEN_BOTTOM && bottom < 0) bottom = ids[i];
            else if (kinds[i] == SCREEN_EXTERNAL && external < 0) external = ids[i];
            if (any < 0) any = ids[i];
        }
        if (docked && external >= 0) return external;
        if (!docked) {
            if (menuOnBottom(state) && bottom >= 0) return bottom;
            if (state != STATE_BOTTOM_ONLY && top >= 0) return top;
            if (bottom >= 0) return bottom;
            if (top >= 0) return top;
        }
        if (external >= 0) return external;
        return any >= 0 ? any : 0;
    }

    /** the Screens row offers Dock while the ROM has the state and a TV is connected, and while docked */
    public static boolean dockOffered(int dockState, boolean external, int state) {
        return dockState >= 0 && (external || state == dockState);
    }

    /** a recording's size: the screen's, scaled so its long side is at most maxLong, both even (H.264) */
    public static int[] recordSize(int w, int h, int maxLong) {
        float f = Math.min(1f, (float) maxLong / Math.max(w, h));
        return new int[] { Math.max(2, Math.round(w * f) & ~1), Math.max(2, Math.round(h * f) & ~1) };
    }

    /** a recording's bit rate: about 0.12 bit per pixel at 60 fps, 4 to 20 Mbit/s */
    public static int recordBitrate(int w, int h) {
        long b = (long) (w * (long) h * 60 * 0.12);
        return (int) Math.max(4_000_000, Math.min(20_000_000, b));
    }

    public static int indexOf(Choice[] cs, String value) {
        if (value == null) return -1;
        for (int i = 0; i < cs.length; i++) if (cs[i].value.equals(value)) return i;
        return -1;
    }

    /** PERF's reply (profile=.. gpu_boost=..) as an index of PERF, or -1 */
    public static int perfIndex(Map<String, String> perf) {
        int i = indexOf(PERF, perf.get("profile"));
        // (hwd's menu profile, and "steady", a per-game profile's word with no row of its own: both full range)
        if (i < 0 && ("ui".equals(perf.get("profile")) || "steady".equals(perf.get("profile")))) i = indexOf(PERF, "balanced");
        return i;
    }

    /** the PAD reply as an index of PAD_STYLE: an ignore mask of everything is "Ban on use" whatever the layout */
    public static int padStyleIndex(Map<String, String> pad) {
        String mask = pad.containsKey("ignore") ? pad.get("ignore") : pad.get("ignore_mask"); // (hwd's PAD says "ignore")
        if (mask != null && mask.equalsIgnoreCase(PAD_IGNORE_ALL)) return indexOf(PAD_STYLE, "ban");
        return indexOf(PAD_STYLE, pad.get("layout"));
    }

    /** the PAD reply's layout as an index of PAD_STYLE (below PAD_LAYOUTS), whatever the ignore mask; -1 unknown */
    public static int padLayoutIndex(Map<String, String> pad) {
        int i = indexOf(PAD_STYLE, pad.get("layout"));
        return i < PAD_LAYOUTS ? i : -1;
    }

    /** the PAD reply: is every input ignored ("Lock controller" on) */
    public static boolean padLocked(Map<String, String> pad) {
        return padStyleIndex(pad) == indexOf(PAD_STYLE, "ban");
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

    // ---- why a row is dimmed (docs/gaming-lineage/structure.md, finding T11): a short line under the dimmed row's
    // label, always, and the whole sentence at the foot while it has the focus
    public static final String OFF_HWD = "Needs the hardware service (hypnos-hwd), which isn't answering",
        OFF_DEVICE = "This device doesn't offer it", OFF_SCREEN = "That screen is off or not found",
        OFF_RATE = "This screen has only one refresh rate", OFF_SYSTEM = "Android didn't report this setting",
        OFF_TOP_OFF = "The top screen is off: its refresh rate can't be read or set",
        OFF_NO_GAME = "Needs a game running: nothing is behind this menu to close";
    /** the same reasons, short enough for the line under a row's label (or a button's) */
    public static final String SHORT_HWD = "Hardware service not answering", SHORT_DEVICE = "Not on this device",
        SHORT_SCREEN = "Screen is off", SHORT_RATE = "Only one refresh rate", SHORT_SYSTEM = "Not reported by Android",
        SHORT_TOP_OFF = "Top screen is off", SHORT_NO_GAME = "Needs a game running";

    /** offReason's short form, for the line under the row */
    public static String offShort(String key, String caps) {
        switch (offReason(key, caps)) {
            case OFF_HWD: return SHORT_HWD;
            case OFF_DEVICE: return SHORT_DEVICE;
            case OFF_SCREEN: return SHORT_SCREEN;
            case OFF_RATE: return SHORT_RATE;
            default: return SHORT_SYSTEM;
        }
    }

    /**
     * Why the row with this key is dimmed. caps: hypnos-hwd's CAPS answer ("" when the daemon didn't answer). The rows
     * the daemon backs say whether the daemon is missing or the device lacks the part; the others name their source.
     */
    public static String offReason(String key, String caps) {
        switch (key) {
            case "perf": case "fan": case "pad": case "triggers": case "padlock": case "leds": case "ledlevel": case "bypass":
                return caps == null || caps.trim().isEmpty() ? OFF_HWD : OFF_DEVICE;
            case "top": case "bottom":
                return OFF_SCREEN;
            case "rate":
                return OFF_RATE;
            default:
                return OFF_SYSTEM;
        }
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
