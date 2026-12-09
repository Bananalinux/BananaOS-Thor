package org.hypnos.thormenu;

/**
 * The in-game strip's contents (docs/gaming-lineage/hud.md): which fields show and their text. Pure Java, tested on
 * the host (tests/hud).
 *
 * Modes: Off; Battery and time; Full (frame rate, temperature, battery, time). A field with nothing to say is left
 * out rather than shown empty: the frame rate when the system gives none (no source, or no report for STALE_MS: the
 * game is paused or draws nothing), the temperature when hypnos-hwd gives none.
 *
 * Nothing here allocates after construction: the text is kept in one char array (text, with each field's start and
 * len), rewritten by format(), which says whether anything changed, so the view is redrawn only when it did.
 */
public final class HudModel {
    public static final int OFF = 0, BASIC = 1, FULL = 2;
    /** the Quick tab's row */
    public static final String[] LABELS = { "Off", "Battery and time", "Full" };
    /** the fields, in the order drawn */
    public static final int FPS = 0, TEMP = 1, BATTERY = 2, TIME = 3, FIELDS = 4;
    /** a frame rate older than this is not shown (the system reports about twice a second while frames arrive) */
    public static final long STALE_MS = 2500;
    /** the strip is rewritten at most this often */
    public static final long TICK_MS = 1000;
    /** the temperature is asked of hypnos-hwd every this many ticks */
    public static final int TEMP_EVERY = 3;
    public static final int UNKNOWN = Integer.MIN_VALUE;

    public final char[] text = new char[40];
    public final int[] start = new int[FIELDS], len = new int[FIELDS];
    /**
     * A field on its way (the frame rate just asked for, the temperature being read): its place is kept in the strip
     * (empty) until it comes or until expect()'s time is up, so the strip doesn't grow once per field as they arrive.
     */
    public final boolean[] reserved = new boolean[FIELDS];
    private final long[] expectUntil = new long[FIELDS];
    /** the battery is low and not charging (drawn in the error color) */
    public boolean low;
    public boolean charging;

    private int mode = OFF;
    // (the frame rate arrives on a binder thread: two volatile words, no lock)
    private volatile float fps = -1;
    private volatile long fpsAt = Long.MIN_VALUE;
    private int temp = UNKNOWN, battery = UNKNOWN, hour = UNKNOWN, minute;
    private boolean h24 = true;
    // what was shown last: the fields' text and flags, to tell a change
    private final char[] shown = new char[40];
    private int shownLen = -1, shownFlags;
    private final int[] shownStart = new int[FIELDS], shownFieldLen = new int[FIELDS];

    public int mode() { return mode; }
    /** the battery's charge, 0 to 100 (0 while unknown): the glyph's fill */
    public int batteryPercent() { return battery == UNKNOWN ? 0 : Math.max(0, Math.min(100, battery)); }
    public void mode(int m) { mode = m < OFF || m > FULL ? OFF : m; }

    /** the mode's index kept in range (a stored value from another version) */
    public static int clamp(int m) { return m < OFF || m > FULL ? OFF : m; }

    /** a frame rate reported at uptime `at` ms (any thread) */
    public void fps(float f, long at) { fps = f; fpsAt = at; }
    /** no frame-rate source (the callback could not be registered), or the game changed: the field goes */
    public void noFps() { fps = -1; fpsAt = Long.MIN_VALUE; }
    public void temp(int celsius) { temp = celsius; }
    public void battery(int percent, boolean charging) { battery = percent; this.charging = charging; }
    public void time(int hour, int minute, boolean h24) { this.hour = hour; this.minute = minute; this.h24 = h24; }

    /** field (FPS or TEMP) is expected until uptime `until` ms: its place is kept meanwhile; 0: not expected */
    public void expect(int field, long until) { expectUntil[field] = until; }

    /** whether the mode shows the frame rate and the temperature (what to register and to ask for) */
    public static boolean wantsFps(int mode) { return mode == FULL; }
    public static boolean wantsTemp(int mode) { return mode == FULL; }

    /**
     * Whether the strip is on screen: a mode other than Off, a game in front on the top screen, that screen lit.
     * Off costs nothing: nothing is registered, no window exists, no timer runs (Hud).
     */
    public static boolean visible(int mode, boolean gameOnTop, boolean screenOn) {
        return mode != OFF && gameOnTop && screenOn;
    }

    /** the fields' text as of uptime `now` ms; true: something shown changed (redraw), false: nothing did */
    public boolean format(long now) {
        int n = 0;
        for (int i = 0; i < FIELDS; i++) { start[i] = 0; len[i] = 0; }
        if (mode == FULL) {
            float f = fps;
            long at = fpsAt;
            if (f >= 0 && at != Long.MIN_VALUE && now - at <= STALE_MS) {
                start[FPS] = n;
                n = number(n, Math.min(999, Math.round(f)));
                n = put(n, " FPS");
                len[FPS] = n - start[FPS];
            }
            if (temp != UNKNOWN) {
                start[TEMP] = n;
                n = number(n, Math.max(-99, Math.min(199, temp)));
                n = put(n, "°C");
                len[TEMP] = n - start[TEMP];
            }
        }
        if (mode != OFF) {
            if (battery != UNKNOWN) {
                start[BATTERY] = n;
                n = number(n, Math.max(0, Math.min(100, battery)));
                text[n++] = '%';
                len[BATTERY] = n - start[BATTERY];
            }
            if (hour != UNKNOWN) {
                start[TIME] = n;
                int h = h24 ? hour : hour % 12 == 0 ? 12 : hour % 12;
                // (24-hour time keeps its leading zero, 12-hour time has none: "09:05", "9:05")
                if (h24 && h < 10) text[n++] = '0';
                n = number(n, h);
                text[n++] = ':';
                text[n++] = (char) ('0' + minute / 10);
                text[n++] = (char) ('0' + minute % 10);
                len[TIME] = n - start[TIME];
            }
        }
        low = battery != UNKNOWN && battery <= 15 && !charging;
        int flags = (low ? 1 : 0) | (charging ? 2 : 0);
        for (int i = 0; i < FIELDS; i++) {
            reserved[i] = mode == FULL && (i == FPS || i == TEMP) && len[i] == 0 && now < expectUntil[i];
            if (reserved[i]) flags |= 4 << i;
        }
        boolean changed = n != shownLen || flags != shownFlags;
        for (int i = 0; i < FIELDS && !changed; i++) changed = start[i] != shownStart[i] || len[i] != shownFieldLen[i];
        for (int i = 0; i < n && !changed; i++) changed = text[i] != shown[i];
        if (changed) {
            System.arraycopy(text, 0, shown, 0, n);
            System.arraycopy(start, 0, shownStart, 0, FIELDS);
            System.arraycopy(len, 0, shownFieldLen, 0, FIELDS);
            shownLen = n;
            shownFlags = flags;
        }
        return changed;
    }

    /** how many fields show, a kept place counted (0: the strip has nothing to draw) */
    public int fields() {
        int c = 0;
        for (int i = 0; i < FIELDS; i++) if (len[i] > 0 || reserved[i]) c++;
        return c;
    }

    /** a field's text (the tests' and the logs'; allocates) */
    public String field(int i) { return new String(text, start[i], len[i]); }

    private int number(int n, int v) {
        if (v < 0) { text[n++] = '-'; v = -v; }
        if (v >= 100) text[n++] = (char) ('0' + v / 100);
        if (v >= 10) text[n++] = (char) ('0' + v / 10 % 10);
        text[n++] = (char) ('0' + v % 10);
        return n;
    }

    private int put(int n, String s) {
        for (int i = 0; i < s.length(); i++) text[n++] = s.charAt(i);
        return n;
    }

    /** hwd's STATS answer ("cpu=12 cpu_c=47 gpu_c=45 ..."): the hotter of cpu_c and gpu_c in whole degrees, or UNKNOWN */
    public static int tempOf(String stats) {
        if (stats == null) return UNKNOWN;
        int c = value(stats, "cpu_c="), g = value(stats, "gpu_c=");
        return c == UNKNOWN ? g : g == UNKNOWN ? c : Math.max(c, g);
    }

    private static int value(String s, String key) {
        int i = -1;
        for (int from = 0; ; ) {
            int at = s.indexOf(key, from);
            if (at < 0) return UNKNOWN;
            if (at == 0 || s.charAt(at - 1) == ' ') { i = at + key.length(); break; }
            from = at + 1;
        }
        boolean neg = i < s.length() && s.charAt(i) == '-';
        if (neg) i++;
        int v = 0, digits = 0;
        while (i < s.length() && s.charAt(i) >= '0' && s.charAt(i) <= '9' && digits < 4) { v = v * 10 + (s.charAt(i) - '0'); i++; digits++; }
        if (digits == 0) return UNKNOWN;
        // (a fraction is dropped; millidegrees are not degrees: a value past 200 is no temperature of a running chip)
        if (v > 200) return UNKNOWN;
        return neg ? -v : v;
    }

    /** the time of day in a zone whose offset from UTC is offsetMs now: {hour, minute} packed as hour * 60 + minute */
    public static int minuteOfDay(long utcMs, int offsetMs) {
        long local = utcMs + offsetMs;
        return (int) Math.floorMod(Math.floorDiv(local, 60_000L), 1440L);
    }
}
