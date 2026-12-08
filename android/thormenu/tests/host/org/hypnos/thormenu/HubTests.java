package org.hypnos.thormenu;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/**
 * HypnOS settings on the host (tests/build.sh): HubModel and Remap driven as the view and the pad drive them, against
 * FakeHub. What is checked: the exact lines sent to hypnos-hwd for every row of the Controller page (PROTOCOL.md's
 * PAD commands), the remap flow's states and its ways out, the hub's navigation (two levels, B, the bar, the page an
 * intent names), the pages' rows for a device that lacks a backend (left out or dimmed with a reason, never made up),
 * and the contrast of every text color pair the hub adds.
 */
public final class HubTests {
    static int checks, failed;

    static void check(boolean ok, String what) {
        checks++;
        if (!ok) { failed++; System.out.println("FAIL: " + what); }
    }
    static void eq(Object got, Object want, String what) { check(want == null ? got == null : want.equals(got), what + ": got " + got + ", want " + want); }

    /** the view's part: where the focus is and what was last shown */
    static final class Screen implements HubModel.Screen {
        String[] tabs = new String[0];
        List<Row> rows = new ArrayList<>();
        int tab, sel, dir, art, lit, pages;
        String title = "", chip = "";
        Guide.Label[] labels;
        @Override public void page(String[] tabs, List<Row>[] rows, int tab, int sel, int dir) {
            this.tabs = tabs; this.rows = rows[tab]; this.tab = tab; this.sel = sel; this.dir = dir; pages++;
        }
        @Override public void title(String s) { title = s; }
        @Override public void chip(String s) { chip = s; }
        @Override public void art(int mode, Guide.Label[] l) { art = mode; labels = l; }
        @Override public void lit(int mask) { lit = mask; }
        @Override public void redraw() { }
        @Override public int sel() { return sel; }
    }

    static FakeHub hub;
    static Screen screen;
    static HubModel model;

    static void open(int page) {
        hub = new FakeHub();
        screen = new Screen();
        model = new HubModel(hub);
        model.attach(screen, page);
    }

    static Row row(String key) {
        for (Row r : model.rows()) if (r.key.equals(key)) return r;
        return null;
    }

    /** the pad on a row, as MenuView does it: left or right, then the change applied */
    static void nudge(String key, int dir) {
        Row r = row(key);
        if (r.nudge(dir)) model.changed(r);
    }
    static void press(String key) {
        Row r = row(key);
        if (!r.enabled || r.info) return;
        if (r.kind == Row.ACTION) model.action(r);
        else if (r.press()) model.changed(r);
    }
    static boolean button(int keyCode) { return model.key(keyCode, 0, true, 0) | model.key(keyCode, 0, false, 0); }

    public static void main(String[] a) {
        remapRules();
        navigation();
        controllerLines();
        remapFlow();
        reset();
        otherPages();
        missingBackends();
        guide();
        contrast();
        System.out.println("HubTests: " + checks + " checks, " + failed + " failed");
        if (failed > 0) System.exit(1);
    }

    static void remapRules() {
        eq(Remap.merge("none", 304, 305), "304:305", "a first mapping");
        eq(Remap.merge("304:305", 310, 311), "304:305,310:311", "a second");
        eq(Remap.merge("304:305,310:311", 304, 308), "310:311,304:308", "the same button again replaces its entry");
        eq(Remap.merge("304:305,310:311", 304, 304), "310:311", "a button mapped to itself is itself again");
        eq(Remap.merge("304:305", 304, 304), "none", "the last one gone: none");
        eq(Remap.merge(null, 304, 304), "none", "no list");
        eq(Remap.clean("304:305,rubbish,:3,7:"), "304:305", "a malformed list keeps its good pairs");
        eq(Remap.describe("304:305,310:0"), "A is B, L1 is off", "the list in words");
        eq(Remap.describe("none"), "None", "no remaps in words");
        eq(Remap.count("304:305,310:311"), 2, "count");
        // which key is which button: the kernel's code when there is one, else Android's
        eq(Remap.button(Remap.KEY_A, 0), Remap.BTN_A, "A by key code");
        eq(Remap.button(Remap.KEY_A, Remap.BTN_B), Remap.BTN_B, "the scan code wins");
        eq(Remap.button(3, 102), 0, "Home (KEY_HOME, 102) is never a button to remap");
        eq(Remap.button(3, 0), 0, "Home by key code neither");
        eq(Remap.button(0, 194), 0, "the Thor button (KEY_F24, 194) neither");
        eq(Remap.button(19, 0), 0, "the d-pad neither");
        eq(Remap.button(110, 316), 0, "nor the pad's mode button");
        for (int c : Remap.CODES) check(Remap.art(c) != 0 && !Remap.name(c).startsWith("key"), "button " + c + " has a name and a place on the drawing");
    }

    static void navigation() {
        open(HubModel.HUB);
        eq(model.page(), HubModel.HUB, "opens on the list of pages");
        eq(screen.title, HubModel.TITLE, "the hub's title");
        eq(model.rows().size(), HubModel.PAGES.length, "one row per page");
        eq(screen.tabs.length, 0, "the hub has no tabs");
        for (int i = 0; i < HubModel.PAGES.length; i++) {
            Row r = model.rows().get(i);
            check(r.kind == Row.ACTION && r.label.equals(HubModel.PAGES[i]) && !r.help.isEmpty(), "row " + i + " is the page " + HubModel.PAGES[i]);
        }
        eq(row("library").valueText, "412 games", "Library's value");
        eq(row("emulators").valueText, "8 of 10 installed", "Emulators' value");
        eq(row("controller").valueText, "Standard", "Controller's value");
        eq(row("updates").valueText, "24.0-20261208-thor", "Updates' value: the version");
        // A on a row opens its page; B comes back to the same row; B again closes
        for (int p = 0; p < HubModel.PAGES.length; p++) {
            screen.sel = p;
            model.action(model.rows().get(p));
            eq(model.page(), p, "A opens " + HubModel.PAGES[p]);
            eq(screen.title, HubModel.PAGES[p], "its title");
            eq(screen.dir, 1, "it comes in from the right");
            eq(screen.sel, 0, "the focus on its first row");
            check(!hub.left, "still open");
            // a page is never a list of pages: nothing in it opens a third level
            for (Row r : model.rows()) check(Arrays.asList(HubModel.KEYS).indexOf(r.key) < 0, HubModel.PAGES[p] + " has no row that opens a page");
            model.back();
            eq(model.page(), HubModel.HUB, "B goes back from " + HubModel.PAGES[p]);
            eq(screen.sel, p, "to the row it was opened from");
            eq(screen.dir, -1, "from the left");
        }
        model.back();
        check(hub.left, "B on the list of pages closes");
        // the bar: Back, Android settings
        open(HubModel.HUB);
        model.footer(HubModel.ANDROID_SETTINGS);
        eq(hub.opened, Arrays.asList("settings"), "the bar's second button opens Android's Settings");
        model.action(row("about"));
        model.footer(HubModel.BACK);
        eq(model.page(), HubModel.HUB, "the bar's Back is B");
        // opened on a page (the Thor menu's More controller settings): B still leads to the hub, then out
        open(HubModel.CONTROLLER);
        eq(model.page(), HubModel.CONTROLLER, "an intent's page");
        eq(screen.art, MenuView.ART_SIDE, "the Controller page has the pad's drawing beside its rows");
        model.back();
        eq(model.page(), HubModel.HUB, "B from it: the hub");
        eq(screen.art, MenuView.ART_NONE, "no drawing on the hub");
        // Help: three tabs, no rows, the drawing is the page
        open(HubModel.HELP);
        eq(screen.tabs.length, 3, "Help has three tabs");
        eq(screen.art, MenuView.ART_FULL, "Help is the drawing");
        eq(model.rows().size(), 0, "and no rows");
        check(screen.labels == Guide.PAGES[0], "At Home first");
        model.tab(2);
        check(screen.labels == Guide.PAGES[2], "R1 twice: In the Thor menu");
        eq(screen.chip, Guide.NOTE[2], "its note");
    }

    static void controllerLines() {
        open(HubModel.CONTROLLER);
        hub.sent.clear();
        nudge("m1", 1);
        eq(hub.last(), "PAD M1 a", "back button left, one step");
        nudge("m2", -1);
        eq(hub.last(), "PAD M2 brightness_down", "back button right wraps to the last function");
        for (Options.Choice c : HubModel.BACK_FN)
            check(Arrays.asList(("none home select start back a b x y l1 l2 l3 r1 r2 r3 down up left right c z mode assist app_switch dnd "
                + "brightness_down brightness_up volume_down volume_up screenshot power").split(" ")).contains(c.value), "PAD M1 takes " + c.value);
        press("abxy");
        eq(hub.last(), "PAD REMAP SET abxy=1", "swap on");
        press("abxy");
        eq(hub.last(), "PAD REMAP SET abxy=0", "swap off");
        nudge("dpad", 1);
        eq(hub.last(), "PAD REMAP SET dpad=swap", "d-pad swapped");
        nudge("dpad", 1); nudge("dpad", 1);
        eq(hub.last(), "PAD REMAP SET dpad=from_stick", "d-pad: the fourth choice");
        nudge("deadzone", 1);
        eq(hub.last(), "PAD REMAP SET deadzone=2", "dead zone, one step: 2%");
        eq(row("deadzone").valueText, "2%", "shown as hypnos-hwd's percent");
        for (int i = 0; i < 40; i++) nudge("deadzone", 1);
        eq(hub.last(), "PAD REMAP SET deadzone=50", "dead zone stops at 50");
        eq(row("curve").valueText, "100%", "response starts even");
        nudge("curve", 1);
        eq(hub.last(), "PAD REMAP SET curve=110", "response, one step");
        for (int i = 0; i < 40; i++) nudge("curve", -1);
        eq(hub.last(), "PAD REMAP SET curve=50", "response stops at 50");
        press("invert_ly");
        eq(hub.last(), "PAD REMAP SET invert=ly", "one axis inverted");
        press("invert_rx");
        eq(hub.last(), "PAD REMAP SET invert=ly,rx", "two: the whole list each time");
        press("invert_ly"); press("invert_rx");
        eq(hub.last(), "PAD REMAP SET invert=none", "none again");
        nudge("threshold", 1);
        eq(hub.last(), "PAD THRESHOLD three_quarters", "trigger point from half");
        nudge("threshold", 1);
        eq(hub.last(), "PAD THRESHOLD full", "full");
        press("homeguard");
        eq(hub.last(), "PAD REMAP SET home_guard=300", "hold Home");
        press("homeguard");
        eq(hub.last(), "PAD REMAP SET home_guard=0", "hold Home off");
        press("mouse");
        eq(hub.last(), "PAD REMAP SET mouse=1", "mouse mode");
        nudge("combo", 1);
        eq(hub.last(), "PAD REMAP SET mouse_combo=317,318", "its shortcut: L3 + R3");
        eq(row("speed").valueText, "1200 px/s", "pointer speed as hypnos-hwd has it");
        nudge("speed", 1);
        eq(hub.last(), "PAD REMAP SET mouse_speed=1300", "pointer speed, one step");
        // every line is one the daemon's grammar has (PROTOCOL.md): PAD M1|M2|THRESHOLD <word>, PAD REMAP SET <key>=<value>
        for (String s : hub.sent)
            check(s.matches("PAD (M1|M2|THRESHOLD) [a-z_0-9]+") || s.matches("PAD REMAP SET (deadzone|curve|invert|dpad|abxy|home_guard|mouse|mouse_combo|mouse_speed)=[a-z0-9_,]+"),
                "a line of the protocol: " + s);
        // a slider held: only its last value is sent (the layer restarts at each change)
        open(HubModel.CONTROLLER);
        hub.sent.clear();
        hub.hold = true;
        for (int i = 0; i < 5; i++) nudge("deadzone", 1);
        eq(hub.heldJobs(), 1, "five steps of a slider wait as one job");
        hub.runWorker();
        eq(hub.sent, Arrays.asList("PAD REMAP SET deadzone=10"), "and one line");
        hub.hold = false;
        // a line that doesn't take: everything is read again, and the row shows what the daemon has
        open(HubModel.CONTROLLER);
        int loads = hub.loads;
        hub.failNext = true;
        press("abxy");
        check(hub.loads > loads, "a refused change reads the state again");
        check(!row("abxy").on, "and the switch is back off");
        // the values come from what the daemon holds
        hub = new FakeHub();
        hub.remap.put("deadzone", "12"); hub.remap.put("abxy", "1"); hub.remap.put("invert", "lx,ry"); hub.remap.put("dpad", "to_stick");
        hub.remap.put("remap", "304:305"); hub.remap.put("home_guard", "300"); hub.remap.put("mouse", "1"); hub.remap.put("mouse_combo", "314,317");
        hub.pad.put("m1", "screenshot"); hub.pad.put("threshold", "230");
        screen = new Screen();
        model = new HubModel(hub);
        model.attach(screen, HubModel.CONTROLLER);
        eq(row("deadzone").valueText, "12%", "dead zone read");
        check(row("abxy").on && row("invert_lx").on && !row("invert_ly").on && row("invert_ry").on && row("homeguard").on && row("mouse").on, "switches read");
        eq(row("dpad").valueText, "D-pad is the stick", "d-pad read");
        eq(row("m1").valueText, "Screenshot", "back button read");
        eq(row("threshold").valueText, "Full", "trigger point read");
        eq(row("combo").valueText, "Select + L3", "shortcut read");
        eq(row("remap").valueText, "A is B", "remaps read");
        eq(HubModel.thresholdIndex("100"), 1, "a threshold between two names: the nearest");
        // the pad's drawing: each row lights what it is about
        eq(row("m1").lit, PadArt.M1, "back button left lights M1");
        eq(row("abxy").lit, PadArt.FACE, "the swap lights the four face buttons");
        eq(row("deadzone").lit, PadArt.STICKS, "the dead zone lights both sticks");
        eq(row("threshold").lit, PadArt.TRIGGERS, "the trigger point lights L2 and R2");
        eq(row("homeguard").lit, PadArt.HOME, "hold Home lights Home");
    }

    static void remapFlow() {
        open(HubModel.CONTROLLER);
        hub.sent.clear();
        check(!model.key(Remap.KEY_A, 0, true, 0), "outside the flow the keys are the view's");
        press("remap");
        eq(model.remap().state(), Remap.PICK_FROM, "A on Remap a button: waiting for the button to change");
        eq(row("remap").asking, Remap.ASK_FROM, "the row asks");
        check(row("remap").prompt, "as a prompt, not a warning");
        eq(hub.sent.size(), 0, "with no remaps yet nothing is sent to start");
        check(model.key(Remap.KEY_A, 0, false, 0), "the A that started it, let go: the flow's, ignored");
        eq(model.remap().state(), Remap.PICK_FROM, "still waiting");
        check(model.key(19, 0, true, 0), "the d-pad is swallowed while it waits (the focus must not move)");
        eq(model.remap().state(), Remap.PICK_FROM, "and is not a button to remap");
        check(!model.key(3, 0, true, 0), "Home is never taken: it goes Home");
        check(model.key(Remap.KEY_X, 0, true, 2), "a held button's repeat is swallowed");
        eq(model.remap().state(), Remap.PICK_FROM, "and does nothing");
        button(Remap.KEY_X);
        eq(model.remap().state(), Remap.PICK_TO, "X pressed: now what it should be");
        eq(row("remap").asking, "Now press what X should be", "the row names the button");
        eq(screen.lit, PadArt.X, "X is lit on the drawing");
        button(Remap.KEY_L1);
        eq(model.remap().state(), Remap.IDLE, "L1 pressed: done");
        eq(hub.sent("PAD REMAP SET"), Arrays.asList("PAD REMAP SET remap=307:310"), "one line: X is L1");
        eq(row("remap").valueText, "X is L1", "the row says so");
        eq(row("remap").asking, "", "and asks no more");
        eq(screen.lit, 0, "nothing forced on the drawing");

        // a second one: the list is lifted first (the buttons must arrive as themselves), then sent whole
        hub.sent.clear();
        press("remap");
        eq(hub.sent, Arrays.asList("PAD REMAP SET remap=none"), "with remaps, they are lifted while it listens");
        button(Remap.KEY_B);
        button(Remap.KEY_A);
        eq(hub.last(), "PAD REMAP SET remap=307:310,305:304", "the old one and the new");
        eq(row("remap").valueText, "X is L1, B is A", "both shown");
        // the same button twice: it is itself again
        press("remap");
        button(Remap.KEY_X);
        button(Remap.KEY_X);
        eq(hub.last(), "PAD REMAP SET remap=305:304", "X pressed for X: its entry goes");

        // the ways out, each putting the lifted list back
        hub.sent.clear();
        press("remap");
        hub.advance(Remap.TIMEOUT_MS - 100);
        eq(model.remap().state(), Remap.PICK_FROM, "just before the timeout it still waits");
        hub.advance(400);
        eq(model.remap().state(), Remap.IDLE, "8 s without a press: cancelled");
        eq(hub.sent, Arrays.asList("PAD REMAP SET remap=none", "PAD REMAP SET remap=305:304"), "and the list put back");
        eq(row("remap").valueText, "B is A", "unchanged");
        press("remap");
        button(Remap.KEY_Y);
        hub.advance(Remap.TIMEOUT_MS - 100);
        eq(model.remap().state(), Remap.PICK_TO, "a press starts the wait again");
        hub.advance(400);
        eq(model.remap().state(), Remap.IDLE, "then it too runs out");
        hub.sent.clear();
        press("remap");
        check(model.key(4, 0, true, 0), "Back during the flow");
        eq(model.remap().state(), Remap.IDLE, "cancels");
        eq(hub.last(), "PAD REMAP SET remap=305:304", "list back");
        press("remap");
        model.stop();
        eq(model.remap().state(), Remap.IDLE, "the page going away cancels");
        press("remap");
        model.footer(HubModel.BACK);
        eq(model.remap().state(), Remap.IDLE, "the bar's Back (a touch) cancels");
        eq(model.page(), HubModel.CONTROLLER, "and stays on the page");
        // B is a button like the others here: it can be remapped, so it does not cancel
        press("remap");
        button(Remap.KEY_B);
        eq(model.remap().state(), Remap.PICK_TO, "B is taken as the button to change");
        eq(model.page(), HubModel.CONTROLLER, "not as Back");
        button(Remap.KEY_B);
        eq(hub.last(), "PAD REMAP SET remap=none", "B for B: B is itself again");
        // nothing can become Home or Thor, and neither can be given away
        Remap r = new Remap();
        r.start("none", 0);
        check(r.press(102, 1) == null && r.state() == Remap.PICK_FROM, "KEY_HOME is not accepted as the button to change");
        r.press(Remap.BTN_A, 2);
        check(r.press(102, 3) == null && r.state() == Remap.PICK_TO, "nor as a target");
        check(r.press(194, 4) == null && r.state() == Remap.PICK_TO, "nor the Thor button");
    }

    static void reset() {
        open(HubModel.CONTROLLER);
        press("abxy");
        hub.sent.clear();
        press("reset");
        eq(hub.sent.size(), 0, "Reset asks first");
        eq(row("reset").asking, HubModel.ASK_RESET, "on its row");
        hub.advance(Confirm.WINDOW_MS + 100);
        eq(row("reset").asking, "", "the question goes away by itself");
        press("reset");
        hub.advance(500);
        press("reset");
        eq(hub.sent, Arrays.asList("PAD REMAP RESET"), "a second press in time resets");
        check(!row("abxy").on, "and the page shows the defaults");
        eq(row("deadzone").valueText, "0%", "dead zone back to 0");
    }

    static void otherPages() {
        open(HubModel.LIBRARY);
        eq(row("folder").valueText, "SD card/roms", "the games folder as the launcher has it");
        check(row("folder").info, "shown, not pressed");
        eq(row("rescan").valueText, "412 games in 14 systems", "the count");
        press("rescan");
        eq(hub.launcherCalls, Arrays.asList("rescan"), "Rescan asks the launcher");
        eq(row("rescan").valueText, "415 games in 14 systems", "and shows the new count");
        press("backdrop");
        eq(hub.launcherCalls, Arrays.asList("rescan", "backdrop off"), "backdrops off");
        eq(row("covers").valueText, "37 games have none", "games without box art");
        open(HubModel.EMULATORS);
        eq(model.rows().size(), 10, "a row per system");
        for (Row r : model.rows()) check(r.info, "an emulator row is a fact");
        eq(model.rows().get(3).valueText, "Dolphin", "installed: its name");
        eq(model.rows().get(5).valueText, "NetherSX2 · not installed", "not installed: said");
        eq(model.rows().get(9).valueText, "No emulator set", "no entry: said");
        open(HubModel.SCREENS);
        check(!row("navbar").on, "the navigation bar is hidden by default");
        press("navbar");
        eq(hub.navbar, Boolean.TRUE, "the switch sets the property");
        check(row("navbar").help.contains("restart"), "and says it needs a restart");
        open(HubModel.UPDATES);
        check(row("updater") == null && row("how1") != null && row("how3").label.contains("Apply from ADB"), "no feed: how to update, no updater row");
        hub.updater = true;
        model.reload();
        check(row("updater") != null && row("how1") == null, "with a feed: the updater's row instead");
        press("updater");
        eq(hub.opened, Arrays.asList("updater"), "which opens it");
        open(HubModel.ABOUT);
        eq(row("version").valueText, "24.0-20261208-thor", "version");
        eq(row("edition").valueText, "lite", "edition");
        eq(row("storage").valueText, "182 GB free of 235 GB", "storage");
        for (Row r : model.rows()) check(r.info, "About only shows");
    }

    static void missingBackends() {
        // no hypnos-hwd: the Controller page's rows are all dimmed and say why; nothing is sent
        hub = new FakeHub();
        hub.caps = "";
        screen = new Screen();
        model = new HubModel(hub);
        model.attach(screen, HubModel.CONTROLLER);
        for (Row r : model.rows()) {
            check(!r.enabled, r.key + " is dimmed without the daemon");
            eq(r.off, Options.OFF_HWD, r.key + " says the service isn't answering");
            check(r.kind == Row.ACTION || r.valueText.equals("—"), r.key + " shows no made-up value");
        }
        press("remap");
        eq(model.remap().state(), Remap.IDLE, "a dimmed Remap row starts nothing");
        // a pad without back buttons or the remap layer
        hub = new FakeHub();
        hub.caps = "fan perf pad";
        model = new HubModel(hub);
        model.attach(screen, HubModel.CONTROLLER);
        check(!row("m1").enabled && row("m1").off.equals(Options.OFF_DEVICE), "no pad_m1: dimmed, not on this device");
        check(!row("deadzone").enabled && !row("remap").enabled, "no remap layer: its rows dimmed");
        check(row("threshold").enabled, "the trigger point is the driver's: still there");
        // no launcher: Library and Emulators are dimmed on the hub, and say why
        hub = new FakeHub();
        hub.launcher = false;
        model = new HubModel(hub);
        model.attach(screen, HubModel.HUB);
        check(!row("library").enabled && row("library").off.equals(HubModel.OFF_LAUNCHER), "Library dimmed without the launcher");
        check(!row("emulators").enabled && row("controller").enabled, "Emulators too; the rest open");
        // values that can't be read have no row
        hub = new FakeHub();
        hub.navbar = null;
        model = new HubModel(hub);
        model.attach(screen, HubModel.SCREENS);
        check(row("navbar") == null, "an unreadable navigation bar property: no switch");
    }

    static void guide() {
        eq(Guide.PAGES.length, Guide.TABS.length, "a page of labels per tab");
        for (int p = 0; p < Guide.PAGES.length; p++) {
            int seen = 0, lastLeft = -1, lastRight = -1;
            for (Guide.Label g : Guide.PAGES[p]) {
                check(Integer.bitCount(g.control) == 1 && g.control < (1 << PadArt.COUNT), Guide.TABS[p] + ": " + g.key + " names one control");
                check((seen & g.control) == 0, Guide.TABS[p] + ": " + g.key + " once");
                seen |= g.control;
                check(!g.title.isEmpty() && g.title.length() <= 20 && g.sub.length() <= 22, Guide.TABS[p] + ": " + g.key + "'s words fit their column");
            }
            check((seen & PadArt.HOME) != 0 && (seen & PadArt.THOR) != 0, Guide.TABS[p] + " says what Home and Thor do");
        }
        // structure.md 3.2: the OS never takes Start or Select inside a game
        for (Guide.Label g : Guide.PAGES[1])
            if (g.control != PadArt.HOME && g.control != PadArt.THOR) eq(g.title, "The game's", "in a game " + g.key + " is the game's");
    }

    // ---- contrast (WCAG 2: relative luminance) -------------------------------------------------------------------------
    static double lum(int c) {
        double[] v = { (c >> 16 & 255) / 255.0, (c >> 8 & 255) / 255.0, (c & 255) / 255.0 };
        for (int i = 0; i < 3; i++) v[i] = v[i] <= 0.03928 ? v[i] / 12.92 : Math.pow((v[i] + 0.055) / 1.055, 2.4);
        return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2];
    }
    static double ratio(int a, int b) {
        double x = lum(a), y = lum(b);
        return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05);
    }
    static void pair(String what, int fg, int bg) {
        int[] k = Theme17.FALLBACK;
        double r = ratio(k[fg], k[bg]);
        check(r >= 4.5, what + ": " + Math.round(r * 100) / 100.0 + ":1, under 4.5:1");
    }

    /** every text color the hub adds, on what it is drawn over */
    static void contrast() {
        // (the scrim is surfaceDim at 96% over anything: taken as surfaceDim)
        pair("a page's name on the scrim", Theme17.ON_SURFACE, Theme17.SURFACE_DIM);
        pair("the remap prompt's words on its pill", Theme17.ON_PRIMARY, Theme17.PRIMARY);
        pair("Help: a label's words on the container", Theme17.ON_SURFACE, Theme17.SURFACE_CONTAINER);
        pair("Help: a label's second line", Theme17.ON_SURFACE_VARIANT, Theme17.SURFACE_CONTAINER);
        pair("Help: a badge's name on its pill", Theme17.ON_SURFACE, Theme17.SURFACE_CONTAINER_HIGHEST);
        pair("the drawing: a face button's letter at rest", Theme17.ON_SURFACE_VARIANT, Theme17.SURFACE_CONTAINER_LOW);
        pair("the drawing: a face button's letter lit", Theme17.ON_PRIMARY, Theme17.PRIMARY);
        pair("a fact's value on its card", Theme17.ON_SURFACE_VARIANT, Theme17.SURFACE_CONTAINER_HIGH);
        pair("a fact's value on the focused card", Theme17.ON_SECONDARY_CONTAINER, Theme17.SECONDARY_CONTAINER);
        // not text, but what the Controller page turns on: a lit control against the body, and against one at rest
        int[] k = Theme17.FALLBACK;
        check(ratio(k[Theme17.PRIMARY], k[Theme17.SURFACE_CONTAINER_HIGHEST]) >= 3, "a lit control stands out from the pad's body (3:1)");
        check(ratio(k[Theme17.PRIMARY], k[Theme17.SURFACE_CONTAINER_LOW]) >= 3, "and from a control at rest (3:1)");
        check(ratio(k[Theme17.OUTLINE], k[Theme17.SURFACE_CONTAINER_HIGHEST]) >= 3, "a control's outline against the body (3:1)");
    }
}
