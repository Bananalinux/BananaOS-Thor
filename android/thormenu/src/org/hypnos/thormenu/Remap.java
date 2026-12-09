package org.hypnos.thormenu;

/**
 * Remapping one button (HypnOS settings > Controller > Remap a button): "Press the button to change", then "Press
 * what it should be". The state machine and the words it sends to hypnos-hwd; pure Java, tested on the host.
 *
 * hypnos-hwd's remap layer (android/system/hwd/padmap.c, PROTOCOL.md "PAD REMAP SET") holds a list
 * `remap=<from>:<to>,...` of Linux key codes, looked up after its A/B X/Y swap. The buttons reach this app already
 * remapped, so the flow first sends `remap=none` (the list is kept here): from then on a press arrives as the button
 * it is, which is the code the list wants on both sides. At the end the whole new list is sent; cancelled, the old
 * one is sent back.
 *
 * The way out: Home and the Thor button are never offered and never taken (they are not among the buttons the flow
 * listens to, and no target can be either of them), so Home always goes Home and Thor always opens its menu. The
 * flow also ends by itself after TIMEOUT_MS without a press, on Back, and when the page goes away. Every button of
 * the pad's face can be changed, B too, which is why B is not the way to cancel here.
 */
public final class Remap {
    // Linux key codes (linux/input-event-codes.h), as the pad's key layout maps them to Android's BUTTON_* keys
    public static final int BTN_A = 304, BTN_B = 305, BTN_X = 307, BTN_Y = 308, BTN_L1 = 310, BTN_R1 = 311, BTN_L2 = 312,
        BTN_R2 = 313, BTN_SELECT = 314, BTN_START = 315, BTN_L3 = 317, BTN_R3 = 318;
    /** Android's key codes for the same (android.view.KeyEvent.KEYCODE_BUTTON_*) */
    public static final int KEY_A = 96, KEY_B = 97, KEY_X = 99, KEY_Y = 100, KEY_L1 = 102, KEY_R1 = 103, KEY_L2 = 104,
        KEY_R2 = 105, KEY_L3 = 106, KEY_R3 = 107, KEY_START = 108, KEY_SELECT = 109;

    /** the buttons that can be changed and be a target, in the order the page lists a mapping */
    static final int[] CODES = { BTN_A, BTN_B, BTN_X, BTN_Y, BTN_L1, BTN_R1, BTN_L2, BTN_R2, BTN_L3, BTN_R3, BTN_START, BTN_SELECT };
    private static final int[] KEYS = { KEY_A, KEY_B, KEY_X, KEY_Y, KEY_L1, KEY_R1, KEY_L2, KEY_R2, KEY_L3, KEY_R3, KEY_START, KEY_SELECT };
    private static final String[] NAMES = { "A", "B", "X", "Y", "L1", "R1", "L2", "R2", "L3", "R3", "Start", "Select" };
    private static final int[] ART = { PadArt.A, PadArt.B, PadArt.X, PadArt.Y, PadArt.L1, PadArt.R1, PadArt.L2, PadArt.R2,
        PadArt.LSTICK, PadArt.RSTICK, PadArt.START, PadArt.SELECT };

    public static final int IDLE = 0, PICK_FROM = 1, PICK_TO = 2;
    /** no press for this long: the flow ends and nothing changes */
    public static final long TIMEOUT_MS = 8000;
    public static final String ASK_FROM = "Press the button to change", ASK_TO_PREFIX = "Now press what ", ASK_TO_SUFFIX = " should be",
        HELP_FROM = "Any button but Home and Thor. Wait 8 seconds to cancel",
        HELP_TO = "Press the same button to give it back its own job. Wait 8 seconds to cancel";

    private int state = IDLE, from;
    private long deadline;
    private String saved = "none";

    public int state() { return state; }
    /** the button being changed (a Linux code), in PICK_TO */
    public int from() { return from; }

    private static int at(int[] in, int v) {
        for (int i = 0; i < in.length; i++) if (in[i] == v) return i;
        return -1;
    }

    /**
     * The button a key event stands for, as a Linux code, or 0 when it is not one that can be remapped (Home, the Thor
     * button, the d-pad, a volume key...). The scan code is the kernel's own code and wins; a key without one (a pad
     * whose driver sends none) is told by Android's key code.
     */
    public static int button(int keyCode, int scanCode) {
        if (at(CODES, scanCode) >= 0) return scanCode;
        final int i = scanCode == 0 ? at(KEYS, keyCode) : -1;
        return i < 0 ? 0 : CODES[i];
    }

    public static String name(int code) {
        final int i = at(CODES, code);
        return i < 0 ? code == 0 ? "nothing" : "key " + code : NAMES[i];
    }

    /** the control on PadArt's drawing (0: none) */
    public static int art(int code) {
        final int i = at(CODES, code);
        return i < 0 ? 0 : ART[i];
    }

    /** the question on the row now ("" when idle) */
    public String asking() {
        return state == PICK_FROM ? ASK_FROM : state == PICK_TO ? ASK_TO_PREFIX + name(from) + ASK_TO_SUFFIX : "";
    }
    public String help() { return state == PICK_FROM ? HELP_FROM : state == PICK_TO ? HELP_TO : ""; }

    /**
     * Start: list is hwd's current `remap=` value ("none" or "304:305,..."). Returns the line to send first, or null
     * when the list is empty already (nothing to lift).
     */
    public String start(String list, long now) {
        saved = clean(list);
        state = PICK_FROM;
        from = 0;
        deadline = now + TIMEOUT_MS;
        return saved.equals("none") ? null : "PAD REMAP SET remap=none";
    }

    /**
     * A button went down (a Linux code from button(); 0 is ignored). Returns null while the flow goes on, else the
     * line that finishes it: the whole new list.
     */
    public String press(int code, long now) {
        if (state == IDLE || at(CODES, code) < 0) return null;
        deadline = now + TIMEOUT_MS;
        if (state == PICK_FROM) { from = code; state = PICK_TO; return null; }
        saved = merge(saved, from, code);
        state = IDLE;
        return "PAD REMAP SET remap=" + saved;
    }

    /** has the flow waited too long at now */
    public boolean expired(long now) { return state != IDLE && now >= deadline; }

    /** Stop without a change: the line that puts the old list back, or null (idle, or the list was empty) */
    public String cancel() {
        if (state == IDLE) return null;
        state = IDLE;
        return saved.equals("none") ? null : "PAD REMAP SET remap=" + saved;
    }

    /** the list as it is after the flow (the new one once finished, the old one otherwise) */
    public String list() { return saved; }

    /** a list as hwd writes it, or "none" for anything empty or malformed */
    static String clean(String list) {
        if (list == null) return "none";
        final StringBuilder b = new StringBuilder();
        for (String p : list.trim().split(",")) {
            final int c = p.indexOf(':');
            if (c <= 0) continue;
            try {
                final int f = Integer.parseInt(p.substring(0, c).trim()), t = Integer.parseInt(p.substring(c + 1).trim());
                if (f <= 0 || t < 0) continue;
                if (b.length() > 0) b.append(',');
                b.append(f).append(':').append(t);
            } catch (NumberFormatException e) { /* (a pair that isn't numbers: left out) */ }
        }
        return b.length() == 0 ? "none" : b.toString();
    }

    /** list with from now sent as to: from's old entry goes; from == to only removes it (the button is itself again) */
    public static String merge(String list, int from, int to) {
        final StringBuilder b = new StringBuilder();
        for (String p : clean(list).split(",")) {
            if (p.equals("none") || p.startsWith(from + ":")) continue;
            if (b.length() > 0) b.append(',');
            b.append(p);
        }
        if (from != to) {
            if (b.length() > 0) b.append(',');
            b.append(from).append(':').append(to);
        }
        return b.length() == 0 ? "none" : b.toString();
    }

    /** how many buttons the list changes */
    public static int count(String list) {
        final String c = clean(list);
        return c.equals("none") ? 0 : c.split(",").length;
    }

    /** the list in words: "A is B, L1 is R1", or "None" */
    public static String describe(String list) {
        final String c = clean(list);
        if (c.equals("none")) return "None";
        final StringBuilder b = new StringBuilder();
        for (String p : c.split(",")) {
            final int i = p.indexOf(':');
            if (b.length() > 0) b.append(", ");
            final int to = Integer.parseInt(p.substring(i + 1));
            b.append(name(Integer.parseInt(p.substring(0, i)))).append(to == 0 ? " is off" : " is " + name(to));
        }
        return b.toString();
    }
}
