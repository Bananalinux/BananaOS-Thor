package org.hypnos.thormenu;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Map;

/**
 * HypnOS settings (docs/gaming-lineage/settings.md; structure.md's roadmap R2, R3 and R5): the one place for HypnOS's
 * own options, on the bottom screen, drawn by MenuView. Two levels and never three: the hub is a list of pages, each
 * with a value at its right; A opens a page, which is the same kind of list; B goes back, and from the hub closes.
 *
 * This class is the model: the pages' rows from a State, where the focus is, and what each change sends. It is pure
 * Java (no android.* types): the device's side is behind Port (HubActivity) and the view behind Screen (MenuView), so
 * the host tests drive the whole thing: the protocol lines sent, the remap flow, the navigation.
 *
 * Every row is backed by something that exists: hypnos-hwd's PAD commands (PROTOCOL.md), the launcher's library and
 * launch table (its HubBridge provider), persist.hypnos.navbar, the build's properties. A value with no backend has
 * no row (the tabs' order, hidden systems, what the TV shows: structure.md R2 lists them; none has a setting yet).
 */
final class HubModel {
    static final String TITLE = "HypnOS settings";
    static final int HUB = -1, LIBRARY = 0, EMULATORS = 1, CONTROLLER = 2, SCREENS = 3, UPDATES = 4, HELP = 5, ABOUT = 6;
    static final String[] PAGES = { "Library", "Emulators", "Controller", "Screens and dock", "Updates", "Help", "About" };
    /** the pages' keys: a hub row's key, and what the intent's "page" extra names */
    static final String[] KEYS = { "library", "emulators", "controller", "screens", "updates", "help", "about" };
    private static final String[] PAGE_HELP = {
        "The games folder, rescan, backdrops",
        "Which app starts each system, and whether it is installed",
        "Back buttons, swaps, sticks, triggers, mouse mode, remap a button",
        "The top screen's navigation bar; the screens now",
        "This build's version, and how to update it",
        "What every button does: at Home, in a game, in the Thor menu",
        "Version, edition, storage",
    };
    private static final String[] PAGE_CHIP = {
        "Games are read from the folder below, a folder per system",
        "Chosen by the launch table (launch.conf); settings.conf on the card overrides it",
        "Kept by the hardware service: the same in every game",
        "Screen modes and the refresh rate are in the Thor menu",
        "", "", "",
    };

    // the bar
    static final String[] FOOTER = { "Back", "Android settings" };
    static final String[] FOOTER_KEY = { "B", "" };
    static final String[] FOOTER_HELP = { "Back one level; from the list of pages, close", "Network, sound, storage, apps: Android's Settings" };
    static final int BACK = 0, ANDROID_SETTINGS = 1;

    static final String OFF_LAUNCHER = "The launcher isn't answering: open Home once, then come back",
        SHORT_LAUNCHER = "Launcher not answering";
    static final String ASK_RESET = "Press A again", ASK_RESET_HELP = "Dead zone, response, invert, swaps, mouse mode and remaps go back to normal";

    private static Options.Choice c(String label, String value) { return new Options.Choice(label, value, false); }

    /** what the back buttons can be, in words, and hypnos-hwd's word for each (PAD M1|M2 <function>) */
    static final Options.Choice[] BACK_FN = {
        c("Nothing", "none"), c("A", "a"), c("B", "b"),
        c("X", "x"), c("Y", "y"), c("L1", "l1"), c("R1", "r1"),
        c("L2", "l2"), c("R2", "r2"), c("L3", "l3"), c("R3", "r3"),
        c("Start", "start"), c("Select", "select"), c("Home", "home"),
        c("Screenshot", "screenshot"), c("Volume up", "volume_up"),
        c("Volume down", "volume_down"), c("Brightness up", "brightness_up"),
        c("Brightness down", "brightness_down"),
    };
    static final Options.Choice[] DPAD = {
        c("Normal", "none"), c("Swapped", "swap"),
        c("D-pad is the stick", "to_stick"), c("Stick is the D-pad", "from_stick"),
    };
    /** PAD THRESHOLD's names and the values the driver holds for them (AynParts' 63, 127, 189, 230) */
    static final Options.Choice[] THRESHOLD = {
        c("Quarter", "quarter"), c("Half", "half"),
        c("Three quarters", "three_quarters"), c("Full", "full"),
    };
    private static final int[] THRESHOLD_AT = { 63, 127, 189, 230 };
    /** mouse mode's shortcut: the buttons held together (Linux codes, mouse_combo=) */
    static final Options.Choice[] COMBO = {
        c("Select + R3", "314,318"), c("L3 + R3", "317,318"),
        c("Select + L3", "314,317"),
    };
    static final int HOME_GUARD_MS = 300;
    // the sliders' ranges, in hypnos-hwd's units
    static final int DEADZONE_MAX = 50, CURVE_MIN = 50, CURVE_MAX = 300, SPEED_MIN = 400, SPEED_MAX = 2400;

    /** everything the pages show, read in one go on the worker (HubActivity.load); a host test fills it by hand */
    static final class State {
        /** hypnos-hwd: CAPS' words ("" when it didn't answer), PAD's and PAD REMAP's key=value words */
        String caps = "";
        Map<String, String> pad = Collections.emptyMap(), remap = Collections.emptyMap();
        /** the launcher's bridge answered */
        boolean launcher;
        String roms = "";
        int games = -1, systems, noCover = -1;
        boolean backdrop = true;
        /** a system that has an entry in the launch table: its name, its emulator's name, and EMU_* */
        String[] emuSystem = new String[0], emuApp = new String[0];
        int[] emuState = new int[0];
        /** persist.hypnos.navbar: shown or hidden, or null when it can't be read */
        Boolean navbar;
        /** the screens now: "Top screen", "1920 x 1080 · 120 Hz" */
        String[] display = new String[0], displayInfo = new String[0];
        String version = "", edition = "", android = "", device = "", padFirmware = "";
        /** LineageOS's Updater is in the image (the build set HYPNOS_OTA_URI) */
        boolean updater;
        String storage = "", card = "", memory = "";
    }
    static final int EMU_NONE = 0, EMU_MISSING = 1, EMU_INSTALLED = 2;

    /** the device's side (HubActivity; the tests' fake) */
    interface Port {
        /** (worker) one line to hypnos-hwd: its payload, or null when it failed */
        String hwd(String line);
        /** (worker) the launcher's bridge: "rescan", "backdrop" on|off */
        boolean launcher(String method, String arg);
        /** (worker) persist.hypnos.navbar */
        boolean navbar(boolean shown);
        /** (worker) everything read again */
        State load();
        /** run job on the worker thread after delay ms; a job with a token replaces a waiting one with the same token */
        void worker(Object token, Runnable job, long delayMs);
        void ui(Runnable r);
        /** UI-thread timers */
        void later(Runnable r, long ms);
        void cancel(Runnable r);
        long now();
        /** Android's Settings ("settings") or the updater ("updater"), on this screen */
        void open(String what);
        /** close HypnOS settings */
        void leave();
    }

    /** the view (MenuView) */
    interface Screen {
        void page(String[] tabs, List<Row>[] rows, int tab, int sel, int dir);
        void title(String s);
        void chip(String s);
        void art(int mode, Guide.Label[] labels);
        void lit(int mask);
        void redraw();
        int sel();
    }

    private final Port port;
    private Screen screen;
    private State st = new State();
    private int page = HUB, hubSel, helpTab;
    private List<Row> rows = new ArrayList<>();
    private final Remap remap = new Remap();
    private final Confirm confirm = new Confirm();
    private Row remapRow, resetRow;
    private final Runnable remapTimeout = this::remapTick, resetTimeout = this::resetTick;
    private static final String[] NO_TABS = new String[0];

    HubModel(Port port) { this.port = port; }

    int page() { return page; }
    List<Row> rows() { return rows; }
    State state() { return st; }
    Remap remap() { return remap; }

    /** the view is there: the hub, or the page an intent asked for, with what is known so far; then everything read */
    void attach(Screen s, int first) {
        screen = s;
        page = first >= 0 && first < PAGES.length ? first : HUB;
        show(0, 0);
        reload();
    }

    /** the page went away (the activity stopped): a remap half done is put back */
    void stop() { cancelRemap(); port.cancel(resetTimeout); }

    /** everything read again on the worker, then the page shown made again in place */
    void reload() {
        port.worker(null, () -> {
            final State s = port.load();
            port.ui(() -> { st = s == null ? new State() : s; loaded = true; if (remap.state() == Remap.IDLE) show(0, screen.sel()); });
        }, 0);
    }
    /** the first read is in: until then nothing is said to be missing */
    private boolean loaded;

    /** a state as given (tests, the preview) */
    void set(State s) { st = s; loaded = true; show(0, screen == null ? 0 : screen.sel()); }

    // ---- navigation ---------------------------------------------------------------------------------------------------
    void open(int p) {
        if (page == HUB) hubSel = screen.sel();
        page = p;
        show(1, 0);
    }

    /** B, or the bar's first button: back to the hub; from the hub, close */
    void back() {
        if (remap.state() != Remap.IDLE) { cancelRemap(); return; }
        if (page == HUB) { port.leave(); return; }
        clearReset();
        page = HUB;
        show(-1, hubSel);
    }

    @SuppressWarnings({"unchecked", "rawtypes"})
    private void show(int dir, int sel) {
        if (screen == null) return;
        rows = page == HUB ? hub() : page == LIBRARY ? library() : page == EMULATORS ? emulators() : page == CONTROLLER ? controller()
            : page == SCREENS ? screens() : page == UPDATES ? updates() : page == ABOUT ? about() : new ArrayList<>();
        if (page == HELP) {
            List[] three = new List[] { rows, rows, rows };
            screen.art(MenuView.ART_FULL, Guide.PAGES[helpTab]);
            screen.page(Guide.TABS, (List<Row>[]) three, helpTab, 0, dir);
            screen.title(PAGES[HELP]);
            screen.chip(Guide.NOTE[helpTab]);
            return;
        }
        screen.art(page == CONTROLLER ? MenuView.ART_SIDE : MenuView.ART_NONE, null);
        screen.page(NO_TABS, (List<Row>[]) new List[] { rows }, 0, sel, dir);
        screen.title(page == HUB ? TITLE : PAGES[page]);
        screen.chip(page == HUB ? hubChip() : PAGE_CHIP[page].isEmpty() ? hubChip() : PAGE_CHIP[page]);
    }

    private String hubChip() {
        final String v = st.version.isEmpty() ? "HypnOS" : "HypnOS " + st.version;
        return st.edition.isEmpty() ? v : v + " · " + st.edition + " edition";
    }

    /** Help's tab changed (L1, R1, a tap) */
    void tab(int i) {
        if (page != HELP) return;
        helpTab = i;
        screen.art(MenuView.ART_FULL, Guide.PAGES[i]);
        screen.chip(Guide.NOTE[i]);
    }

    void footer(int i) {
        if (i == BACK) back();
        else if (i == ANDROID_SETTINGS) { cancelRemap(); port.open("settings"); }
    }

    // ---- rows --------------------------------------------------------------------------------------------------------
    private static Row help(Row r, String help) { r.help = help; return r; }
    private static Row sec(String name, Row r) { r.section = name; return r; }

    /** a row that shows a fact: nothing to press */
    private static Row info(String key, String label, String value, String help) {
        Row r = Row.action(key, label, value);
        r.info = true;
        r.help = help;
        return r;
    }

    private static Row off(Row r, String why, String shortly) {
        r.enabled = false;
        r.off = why;
        r.offShort = shortly;
        if (r.kind != Row.ACTION) { r.index = -1; r.value = -1; r.text(); }
        return r;
    }

    private static String[] labels(Options.Choice[] cs) {
        String[] l = new String[cs.length];
        for (int i = 0; i < cs.length; i++) l[i] = cs[i].label;
        return l;
    }

    private static int num(Map<String, String> m, String key, int otherwise) {
        try { return Integer.parseInt(m.get(key)); } catch (RuntimeException e) { return otherwise; }
    }

    private List<Row> hub() {
        List<Row> l = new ArrayList<>();
        int installed = 0;
        for (int s : st.emuState) if (s == EMU_INSTALLED) installed++;
        final int remaps = Remap.count(st.remap.get("remap"));
        final String[] value = {
            st.games < 0 ? "" : st.games == 1 ? "1 game" : st.games + " games",
            st.emuState.length == 0 ? "" : installed + " of " + st.emuState.length + " installed",
            st.caps.isEmpty() ? "" : remaps > 0 ? remaps == 1 ? "1 button remapped" : remaps + " buttons remapped"
                : "on".equals(first(st.remap)) ? "Changed" : "Standard",
            st.navbar == null ? "" : st.navbar ? "Navigation bar shown" : "Navigation bar hidden",
            st.updater ? "Updater" : st.version,
            "Button guide",
            st.edition.isEmpty() ? "" : st.edition + " edition",
        };
        for (int i = 0; i < PAGES.length; i++) {
            Row r = help(Row.action(KEYS[i], PAGES[i], value[i]), PAGE_HELP[i]);
            if ((i == LIBRARY || i == EMULATORS) && !st.launcher && loaded) off(r, OFF_LAUNCHER, SHORT_LAUNCHER);
            l.add(r);
        }
        return l;
    }

    /** "PAD REMAP"'s first word (on, off): Options.kv keeps only key=value words, so HubActivity stores it as "state" */
    private static String first(Map<String, String> remap) { return remap.get("state"); }

    private List<Row> library() {
        List<Row> l = new ArrayList<>();
        if (!st.launcher) return l;
        l.add(info("folder", "Games folder", st.roms, "A folder per system inside it (snes, psx, ...). Copy games there, then rescan"));
        Row scan = help(Row.action("rescan", "Rescan games", st.games < 0 ? "" : st.games + (st.games == 1 ? " game in " : " games in ")
            + st.systems + (st.systems == 1 ? " system" : " systems")), "Reads the games folder again, after copying games over");
        l.add(scan);
        Row back = help(Row.toggle("backdrop", "Game backdrops", st.backdrop), "The focused game's screenshot behind the top screen. Off saves memory");
        back.apply = r -> port.launcher("backdrop", r.on ? "on" : "off");
        l.add(back);
        if (st.noCover >= 0)
            l.add(info("covers", "Box art", st.noCover == 0 ? "Every game has a cover" : st.noCover == 1 ? "1 game has none" : st.noCover + " games have none",
                "A cover is <system folder>/media/box/<the game's name>.png or .jpg"));
        return l;
    }

    private List<Row> emulators() {
        List<Row> l = new ArrayList<>();
        for (int i = 0; i < st.emuSystem.length; i++) {
            final int s = st.emuState[i];
            final String app = i < st.emuApp.length ? st.emuApp[i] : "";
            Row r = info("emu", st.emuSystem[i], s == EMU_NONE ? "No emulator set" : s == EMU_INSTALLED ? app : app + " · not installed",
                s == EMU_NONE ? "The launch table has no app for this system" : s == EMU_INSTALLED ? "Installed. Starts this system's games"
                    : "Not installed: games of this system won't start until it is");
            l.add(r);
        }
        return l;
    }

    private List<Row> controller() {
        List<Row> l = new ArrayList<>();
        final boolean daemon = !st.caps.isEmpty(), layer = Options.hasCap(st.caps, "remap");
        final Map<String, String> pad = st.pad, rm = st.remap;
        final String why = daemon ? Options.OFF_DEVICE : Options.OFF_HWD, shortly = daemon ? Options.SHORT_DEVICE : Options.SHORT_HWD;

        // the back buttons: the driver's own function map (not the remap layer)
        Row m1 = sec("Back buttons", help(Row.choice("m1", "Back button left", labels(BACK_FN), Options.indexOf(BACK_FN, pad.get("m1"))),
            "What the left button on the back does"));
        m1.lit = PadArt.M1;
        m1.apply = r -> send("PAD M1 " + BACK_FN[r.index].value);
        l.add(Options.hasCap(st.caps, "pad_m1") ? m1 : off(m1, why, shortly));
        Row m2 = help(Row.choice("m2", "Back button right", labels(BACK_FN), Options.indexOf(BACK_FN, pad.get("m2"))),
            "What the right button on the back does");
        m2.lit = PadArt.M2;
        m2.apply = r -> send("PAD M2 " + BACK_FN[r.index].value);
        l.add(Options.hasCap(st.caps, "pad_m2") ? m2 : off(m2, why, shortly));

        Row abxy = sec("Buttons", help(Row.toggle("abxy", "Swap A/B and X/Y", layer ? "1".equals(rm.get("abxy")) : null),
            "A acts as B and X as Y, and the other way round"));
        abxy.lit = PadArt.FACE;
        abxy.apply = r -> send("PAD REMAP SET abxy=" + (r.on ? 1 : 0));
        l.add(layer ? abxy : off(abxy, why, shortly));
        Row dpad = help(Row.choice("dpad", "D-pad and left stick", labels(DPAD), layer ? Math.max(0, Options.indexOf(DPAD, rm.get("dpad"))) : -1),
            "Swapped: each does the other's job");
        dpad.lit = PadArt.DPAD | PadArt.LSTICK;
        dpad.apply = r -> send("PAD REMAP SET dpad=" + DPAD[r.index].value);
        l.add(layer ? dpad : off(dpad, why, shortly));
        Row re = help(Row.action("remap", "Remap a button", layer ? Remap.describe(rm.get("remap")) : ""),
            "Give one button another's job. Home and Thor can't be changed");
        remapRow = re;
        l.add(layer ? re : off(re, why, shortly));

        Row dz = sec("Sticks", help(Row.slider("deadzone", "Stick dead zone", layer ? num(rm, "deadzone", 0) / (float) DEADZONE_MAX : -1, 1f / 25),
            "How far a stick moves before it counts. Raise it if a stick drifts"));
        dz.textMax = DEADZONE_MAX;
        dz.text();
        dz.lit = PadArt.STICKS;
        dz.apply = r -> send("PAD REMAP SET deadzone=" + Math.round(r.value * DEADZONE_MAX));
        l.add(layer ? dz : off(dz, why, shortly));
        Row curve = help(Row.slider("curve", "Stick response", layer ? (num(rm, "curve", 100) - CURVE_MIN) / (float) (CURVE_MAX - CURVE_MIN) : -1, 1f / 25),
            "100% is even. Higher is finer near the middle, lower is quicker");
        curve.textMin = CURVE_MIN; curve.textMax = CURVE_MAX;
        curve.text();
        curve.lit = PadArt.STICKS;
        curve.apply = r -> send("PAD REMAP SET curve=" + Math.round(CURVE_MIN + r.value * (CURVE_MAX - CURVE_MIN)));
        l.add(layer ? curve : off(curve, why, shortly));
        final String inv = "," + (rm.get("invert") == null ? "" : rm.get("invert")) + ",";
        final String[][] axes = { { "lx", "Invert left stick, sideways" }, { "ly", "Invert left stick, up and down" },
            { "rx", "Invert right stick, sideways" }, { "ry", "Invert right stick, up and down" } };
        final Row[] invert = new Row[axes.length];
        for (int i = 0; i < axes.length; i++) {
            Row r = Row.toggle("invert_" + axes[i][0], axes[i][1], layer ? inv.contains("," + axes[i][0] + ",") : null);
            r.lit = i < 2 ? PadArt.LSTICK : PadArt.RSTICK;
            // (the four are one word for hypnos-hwd: every switch sends them all)
            r.apply = x -> {
                StringBuilder b = new StringBuilder();
                for (int j = 0; j < invert.length; j++) if (invert[j].on) b.append(b.length() > 0 ? "," : "").append(axes[j][0]);
                return send("PAD REMAP SET invert=" + (b.length() == 0 ? "none" : b.toString()));
            };
            invert[i] = r;
            l.add(layer ? r : off(r, why, shortly));
        }

        Row th = sec("Triggers", help(Row.choice("threshold", "Trigger point", labels(THRESHOLD), thresholdIndex(pad.get("threshold"))),
            "How far L2 and R2 are pulled before they count as pressed"));
        th.lit = PadArt.TRIGGERS;
        th.apply = r -> send("PAD THRESHOLD " + THRESHOLD[r.index].value);
        l.add(Options.hasCap(st.caps, "pad") ? th : off(th, why, shortly));

        Row guard = sec("Home and mouse", help(Row.toggle("homeguard", "Hold Home to go Home", layer ? num(rm, "home_guard", 0) > 0 : null),
            "A short press of Home does nothing: no leaving a game by accident"));
        guard.lit = PadArt.HOME;
        guard.apply = r -> send("PAD REMAP SET home_guard=" + (r.on ? HOME_GUARD_MS : 0));
        l.add(layer ? guard : off(guard, why, shortly));
        final boolean mouseOn = "1".equals(rm.get("mouse"));
        Row mouse = help(Row.toggle("mouse", "Mouse mode", layer ? mouseOn : null),
            "The right stick moves a pointer, R1 and L1 click. The shortcut turns it on and off");
        mouse.lit = PadArt.RSTICK | PadArt.L1 | PadArt.R1;
        mouse.apply = r -> send("PAD REMAP SET mouse=" + (r.on ? 1 : 0));
        l.add(layer ? mouse : off(mouse, why, shortly));
        Row combo = help(Row.choice("combo", "Mouse mode shortcut", labels(COMBO), layer ? Options.indexOf(COMBO, rm.get("mouse_combo")) : -1),
            "Held together, these turn the pointer on and off");
        combo.apply = r -> send("PAD REMAP SET mouse_combo=" + COMBO[r.index].value);
        combo.lit = comboLit(combo.index);
        l.add(layer ? combo : off(combo, why, shortly));
        Row speed = help(Row.slider("speed", "Pointer speed", layer ? Math.max(0f, Math.min(1f, (num(rm, "mouse_speed", 1200) - SPEED_MIN) / (float) (SPEED_MAX - SPEED_MIN))) : -1, 1f / 20),
            "How fast the pointer crosses the screen with the stick pushed all the way");
        speed.textMin = SPEED_MIN; speed.textMax = SPEED_MAX; speed.unit = " px/s";
        speed.text();
        speed.lit = PadArt.RSTICK;
        speed.apply = r -> send("PAD REMAP SET mouse_speed=" + Math.round(SPEED_MIN + r.value * (SPEED_MAX - SPEED_MIN)));
        l.add(layer ? speed : off(speed, why, shortly));

        Row reset = sec("Start again", help(Row.action("reset", "Reset controller settings", ""), "Buttons, sticks, Home and mouse mode as they came. Asks once"));
        resetRow = reset;
        l.add(layer ? reset : off(reset, why, shortly));
        return l;
    }

    private static int comboLit(int i) {
        return i == 0 ? PadArt.SELECT | PadArt.RSTICK : i == 1 ? PadArt.STICKS : i == 2 ? PadArt.SELECT | PadArt.LSTICK : 0;
    }

    /** the driver's threshold (0-255) as one of the four names: the nearest */
    static int thresholdIndex(String value) {
        if (value == null) return -1;
        int v;
        try { v = Integer.parseInt(value.trim()); } catch (NumberFormatException e) { return Options.indexOf(THRESHOLD, value); }
        int best = 0;
        for (int i = 1; i < THRESHOLD_AT.length; i++) if (Math.abs(THRESHOLD_AT[i] - v) < Math.abs(THRESHOLD_AT[best] - v)) best = i;
        return best;
    }

    private List<Row> screens() {
        List<Row> l = new ArrayList<>();
        if (st.navbar != null) {
            Row nav = help(Row.toggle("navbar", "Navigation bar on the top screen", st.navbar), "Back, Home and Recents on screen. Takes effect after a restart");
            nav.apply = r -> port.navbar(r.on);
            l.add(nav);
        }
        for (int i = 0; i < st.display.length; i++) {
            Row r = info("display", st.display[i], st.displayInfo[i], "The Thor menu's Screens row turns a screen off; its Device tab has the refresh rate");
            if (i == 0) r.section = "Screens now";
            l.add(r);
        }
        return l;
    }

    private List<Row> updates() {
        List<Row> l = new ArrayList<>();
        l.add(info("version", "This build", st.version, "The version this Thor runs"));
        if (st.updater) {
            l.add(help(Row.action("updater", "Check for updates", "Open"), "Opens the updater: downloads and installs over the air"));
            return l;
        }
        // (no over-the-air feed in this build: docs/gaming-lineage/RELEASE.md, "Updating")
        l.add(sec("How to update", info("how1", "1  Get the new release's zip on a computer", "", "This build has no over-the-air updates: a new release is installed from a computer")));
        l.add(info("how2", "2  Start the Thor in recovery", "", "Connect it to the computer with a USB cable"));
        l.add(info("how3", "3  Apply update, then Apply from ADB", "", "On the computer: adb sideload <the zip>"));
        l.add(info("how4", "4  Do not format", "", "Games, saves and settings are kept. Going back to an older release needs a format"));
        return l;
    }

    private List<Row> about() {
        List<Row> l = new ArrayList<>();
        l.add(info("version", "HypnOS", st.version, "The version this Thor runs"));
        if (!st.edition.isEmpty()) l.add(info("edition", "Edition", st.edition, "lite: no Google apps, the least memory. full: with Google's apps and store"));
        if (!st.android.isEmpty()) l.add(info("android", "Android", st.android, "The Android release HypnOS is built on"));
        if (!st.device.isEmpty()) l.add(info("device", "Device", st.device, ""));
        if (!st.padFirmware.isEmpty()) l.add(info("padfw", "Controller firmware", st.padFirmware, "The built-in pad's own firmware"));
        if (!st.memory.isEmpty()) l.add(sec("Storage and memory", info("memory", "Memory", st.memory, "")));
        if (!st.storage.isEmpty()) {
            Row r = info("storage", "Internal storage", st.storage, "Apps, saves and settings");
            if (st.memory.isEmpty()) r.section = "Storage and memory";
            l.add(r);
        }
        if (!st.card.isEmpty()) l.add(info("card", "SD card", st.card, "Where the games folder is when the card has one"));
        return l;
    }

    // ---- changes ------------------------------------------------------------------------------------------------------
    /** (worker) a line to hypnos-hwd; false when it didn't take */
    private boolean send(String line) { return port.hwd(line) != null; }

    /** a row's value changed: applied on the worker (a slider's last value only); what doesn't take is read again */
    void changed(Row r) {
        if (r.apply == null) return;
        if (r.key.equals("combo")) { r.lit = comboLit(r.index); screen.lit(0); }
        final boolean wait = r.kind != Row.SLIDER;
        if (wait) r.busyAt = port.now();
        port.worker(r, () -> {
            boolean ok;
            try { ok = r.apply.apply(r); } catch (RuntimeException e) { ok = false; }
            final boolean took = ok;
            port.ui(() -> {
                if (wait) r.idleAt = port.now();
                if (!took) reload(); else note(r);
                screen.redraw();
            });
        }, wait ? 0 : 200);
    }

    /** what a change that took means for the state kept here (the hub's values, the next page built) */
    private void note(Row r) {
        if (r.key.equals("backdrop")) st.backdrop = r.on;
        else if (r.key.equals("navbar")) st.navbar = r.on;
    }

    void action(Row r) {
        if (page == HUB) {
            for (int i = 0; i < KEYS.length; i++) if (KEYS[i].equals(r.key)) { open(i); return; }
            return;
        }
        switch (r.key) {
            case "rescan":
                r.valueText = "Reading…";
                r.busyAt = port.now();
                screen.redraw();
                port.worker(null, () -> {
                    port.launcher("rescan", null);
                    final State s = port.load();
                    port.ui(() -> { st = s == null ? new State() : s; show(0, screen.sel()); });
                }, 0);
                break;
            case "updater":
                port.open("updater");
                break;
            case "remap":
                startRemap();
                break;
            case "reset":
                if (confirm.press(r, port.now())) {
                    clearReset();
                    r.busyAt = port.now();
                    port.worker(null, () -> { send("PAD REMAP RESET"); reload(); }, 0);
                } else {
                    r.asking = ASK_RESET;
                    r.askingHelp = ASK_RESET_HELP;
                    port.cancel(resetTimeout);
                    port.later(resetTimeout, Confirm.WINDOW_MS);
                }
                screen.redraw();
                break;
            default:
                break;
        }
    }

    private void resetTick() { clearReset(); if (screen != null) screen.redraw(); }

    private void clearReset() {
        confirm.clear();
        port.cancel(resetTimeout);
        if (resetRow != null) resetRow.asking = "";
    }

    // ---- remapping a button -------------------------------------------------------------------------------------------
    private void startRemap() {
        clearReset();
        final String lift = remap.start(st.remap.get("remap"), port.now());
        if (lift != null) port.worker(null, () -> send(lift), 0);
        remapShown();
        port.cancel(remapTimeout);
        port.later(remapTimeout, Remap.TIMEOUT_MS);
    }

    /** the row and the drawing as the flow stands */
    private void remapShown() {
        if (remapRow == null) return;
        remapRow.prompt = true;
        remapRow.asking = remap.asking();
        remapRow.askingHelp = remap.help();
        if (remap.state() == Remap.IDLE) remapRow.valueText = Remap.describe(remap.list());
        screen.lit(remap.state() == Remap.PICK_TO ? Remap.art(remap.from()) : 0);
        screen.redraw();
    }

    private void remapTick() {
        if (remap.state() == Remap.IDLE) return;
        if (remap.expired(port.now())) cancelRemap();
        else port.later(remapTimeout, 250);
    }

    void cancelRemap() {
        port.cancel(remapTimeout);
        if (remap.state() == Remap.IDLE) return;
        final String back = remap.cancel();
        if (back != null) port.worker(null, () -> { if (!send(back)) reload(); }, 0);
        remapShown();
    }

    /**
     * A key, before the view has it (HubActivity.dispatchKeyEvent). While a button is being remapped every key of the
     * pad is the flow's: true, the view must not see it. Home and the Thor button never come this way as buttons to
     * take (Remap.button gives 0 for them), and Back ends the flow.
     */
    boolean key(int keyCode, int scanCode, boolean down, int repeat) {
        if (remap.state() == Remap.IDLE) return false;
        if (keyCode == 3 /* HOME */) return false;
        if (!down || repeat > 0) return true;
        if (keyCode == 4 /* BACK */ || keyCode == 111 /* ESCAPE */) { cancelRemap(); return true; }
        final int code = Remap.button(keyCode, scanCode);
        if (code == 0) return true;
        final String done = remap.press(code, port.now());
        if (done != null) {
            port.cancel(remapTimeout);
            port.worker(null, () -> { send(done); reload(); }, 0);
            // (the page as it will be, at once: the list is known here)
            java.util.HashMap<String, String> m = new java.util.HashMap<>(st.remap);
            m.put("remap", remap.list());
            st.remap = m;
        } else {
            port.cancel(remapTimeout);
            port.later(remapTimeout, Remap.TIMEOUT_MS);
        }
        remapShown();
        return true;
    }
}
