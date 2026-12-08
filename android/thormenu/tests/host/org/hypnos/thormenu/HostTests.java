package org.hypnos.thormenu;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * ThorMenu's logic without a Thor or an emulator: the key's tap/hold machine with both sources, the backend name
 * tables, hwd's reply parsing, the rows' stepping, the per-game profile events, the PROFILE FOREGROUND line and the
 * statistics line. Run by tests/build.sh on the host JVM (android.jar on the classpath only so the classes resolve;
 * nothing here calls into it). No test framework: a failed check prints and exits 1.
 */
public final class HostTests {
    private static int checks, failed;

    static void check(boolean ok, String what) {
        checks++;
        if (!ok) { failed++; System.out.println("FAIL: " + what); }
    }

    static void eq(Object want, Object got, String what) {
        check(want == null ? got == null : want.equals(got), what + ": want <" + want + "> got <" + got + ">");
    }

    /** a clock and a timer list that the test moves by hand */
    static final class FakeTime implements ThorKey.Scheduler {
        long now;
        final List<long[]> due = new ArrayList<>();
        final List<Runnable> runs = new ArrayList<>();
        @Override public void schedule(Runnable r, long ms) { runs.add(r); due.add(new long[] { now + ms }); }
        @Override public void cancel(Runnable r) {
            for (int i = runs.size() - 1; i >= 0; i--) if (runs.get(i) == r) { runs.remove(i); due.remove(i); }
        }
        void advance(long ms) {
            now += ms;
            for (int i = 0; i < runs.size();) {
                if (due.get(i)[0] <= now) { Runnable r = runs.remove(i); due.remove(i); r.run(); } else i++;
            }
        }
    }

    static final class Log implements ThorKey.Listener {
        final List<String> got = new ArrayList<>();
        @Override public void onTap() { got.add("tap"); }
        @Override public void onHold() { got.add("hold"); }
    }

    static void thorKey() {
        // a tap from the key handler
        FakeTime t = new FakeTime(); Log l = new Log();
        ThorKey k = new ThorKey(t, l, 2000);
        k.edge(true, ThorKey.KEY_HANDLER); t.advance(150); k.edge(false, ThorKey.KEY_HANDLER);
        eq(Arrays.asList("tap"), l.got, "key handler tap");

        // a hold fires at 2 s while still down; the release afterwards is nothing
        l.got.clear();
        k.edge(true, ThorKey.KEY_HANDLER); t.advance(1999);
        eq(0, l.got.size(), "nothing before the hold time");
        t.advance(1);
        eq(Arrays.asList("hold"), l.got, "hold at 2 s, held");
        t.advance(3000); k.edge(false, ThorKey.KEY_HANDLER);
        eq(Arrays.asList("hold"), l.got, "release after a hold is not a tap");

        // both sources for one press before the key handler has spoken: one tap
        t = new FakeTime(); l = new Log(); k = new ThorKey(t, l, 2000);
        check(k.hwdLine("EVENT home down"), "hwd down taken");
        check(!k.edge(true, ThorKey.KEY_HANDLER), "key handler's down is the same press");
        t.advance(100);
        check(k.edge(false, ThorKey.KEY_HANDLER), "key handler's up ends it");
        check(!k.hwdLine("EVENT home tap"), "hwd's tap is the echo");
        eq(Arrays.asList("tap"), l.got, "two sources, one tap");

        // once the key handler has spoken, hwd is ignored: a late hwd pair after a short press is no second tap
        l.got.clear();
        k.edge(true, ThorKey.KEY_HANDLER); t.advance(40); k.edge(false, ThorKey.KEY_HANDLER);
        check(!k.hwdLine("EVENT home down"), "late hwd down ignored");
        check(!k.hwdLine("EVENT home tap"), "late hwd tap ignored");
        eq(Arrays.asList("tap"), l.got, "short press with late echoes: one tap");

        // hwd alone (no key handler in the ROM): tap and hold; hwd's own 3 s "hold" line is not ours
        t = new FakeTime(); l = new Log(); k = new ThorKey(t, l, 2000);
        k.hwdLine("EVENT home down"); t.advance(300); k.hwdLine("EVENT home tap");
        k.hwdLine("EVENT home down"); t.advance(2500);
        check(!k.hwdLine("EVENT home hold"), "hwd's hold line ignored");
        t.advance(600); k.hwdLine("EVENT home release");
        eq(Arrays.asList("tap", "hold"), l.got, "hwd only: tap then hold");
        check(!k.hwdLine("EVENT leds whatever"), "other events aren't the key's");
        check(!k.keyHandlerSeen(), "no key handler seen");

        // hwd alone, and the daemon restarts mid-press: no hold for a key that may be up, and the next press counts
        l.got.clear();
        k.hwdLine("EVENT home down"); t.advance(500); k.forget(); t.advance(3000);
        eq(0, l.got.size(), "a press cut off by the daemon's restart: no hold");
        check(!k.isDown(), "forgotten");
        check(k.hwdLine("EVENT home down"), "the next press is taken");
        t.advance(100); k.hwdLine("EVENT home tap");
        eq(Arrays.asList("tap"), l.got, "and taps");

        // hwd alone, the screen off: the press that wakes the Thor is not a press of the menu's
        l.got.clear();
        check(!k.hwdLine("EVENT home down", false), "a press with the screen off is not taken");
        t.advance(200);
        check(!k.hwdLine("EVENT home tap", true), "nor its release, though the screen is on by then");
        eq(0, l.got.size(), "waking opens no menu");
        check(!k.hwdLine("EVENT home down", false), "held with the screen off");
        t.advance(3000);
        k.hwdLine("EVENT home release", true);
        eq(0, l.got.size(), "and no hold either (the bottom screen stays as it is)");
        check(k.hwdLine("EVENT home down", true), "the next press, screen on, is taken");
        t.advance(100); k.hwdLine("EVENT home tap", true);
        eq(Arrays.asList("tap"), l.got, "and opens the menu");

        // with the key handler, its own press is not touched
        t = new FakeTime(); l = new Log(); k = new ThorKey(t, l, 2000);
        k.edge(true, ThorKey.KEY_HANDLER); k.forget(); t.advance(2000);
        eq(Arrays.asList("hold"), l.got, "the key handler's press holds through hwd's restart");
    }

    static void options() {
        eq(1, Options.stateAfterHold(Options.STATE_DUAL), "hold from dual: top only");
        eq(0, Options.stateAfterHold(Options.STATE_TOP_ONLY), "hold from top only: dual");
        eq(0, Options.stateAfterHold(Options.STATE_BOTTOM_ONLY), "hold from bottom only: dual");
        eq(0, Options.stateAfterHold(3), "hold from docked: dual");
        check(Options.menuOnBottom(Options.STATE_DUAL) && Options.menuOnBottom(Options.STATE_BOTTOM_ONLY), "menu on the bottom");
        check(!Options.menuOnBottom(Options.STATE_TOP_ONLY), "menu on top when the bottom is off");
        eq(3, Options.screenChoices(false).length, "three screen modes");
        eq(4, Options.screenChoices(true).length, "four with dock");
        eq(3, Options.screenIndex(7, 7), "docked state as index 3");
        eq(-1, Options.screenIndex(7, -1), "unknown state");
        eq("[true, true]", Arrays.toString(Options.touchFor(0, -1)), "dual: both touch");
        eq("[true, false]", Arrays.toString(Options.touchFor(1, -1)), "top only: bottom touch off");
        eq("[false, true]", Arrays.toString(Options.touchFor(2, -1)), "bottom only: top touch off");
        eq("[false, false]", Arrays.toString(Options.touchFor(3, 3)), "docked: both off");
        eq("[true, true]", Arrays.toString(Options.touchFor(3, -1)), "an unknown state never darkens touch");
        eq(2, Options.padStyleIndex(Options.kv("layout=xbox ignore=fffff remap=off")), "hwd's PAD reply: ignore=");

        Map<String, String> m = Options.kv("profile=balanced gpu_boost=0 policy0=walt:2016/2016 junk = =x y=");
        eq("balanced", m.get("profile"), "kv profile");
        eq("walt:2016/2016", m.get("policy0"), "kv value with colon and slash");
        check(!m.containsKey("y") && !m.containsKey(""), "kv: empty keys/values left out");
        eq(0, Options.kv(null).size(), "kv of null");
        eq(1, Options.perfIndex(Options.kv("profile=ui")), "hwd's ui profile shows as Standard");
        eq(3, Options.perfIndex(Options.kv("profile=superdrastic")), "superdrastic is High");
        check(Options.PERF[3].extra && !Options.PERF[1].extra, "High raises the GPU");
        eq(1, Options.perfIndex(Options.kv("profile=steady")), "steady (a per-game profile's word) shows as Balanced, like ui");
        eq(-1, Options.perfIndex(Options.kv("profile=whatever")), "a profile nobody names");
        // the lights: "Follow the screen" is a choice, so a state left on screen shows as chosen
        eq("screen", Options.LEDS[Options.indexOf(Options.LEDS, "screen")].value, "LEDS MODE screen has a row choice");
        eq("LEDS FOLLOW 0", Options.ledsFollow(0f), "LEDS FOLLOW at the dimmest");
        eq("LEDS FOLLOW 128", Options.ledsFollow(0.5f), "LEDS FOLLOW at half");
        eq("LEDS FOLLOW 255", Options.ledsFollow(1.4f), "LEDS FOLLOW never over 255");
        // the fan row: the profiled game's own fan when its profile sets one, else the system's
        eq("FAN MODE quiet", Options.fanLine("quiet", null, false), "no game: the global fan");
        eq("FAN MODE quiet", Options.fanLine("quiet", "org.dolphinemu", false), "a profile that leaves the fan alone: global");
        eq("PROFILE SET org.dolphinemu fan=max", Options.fanLine("max", "org.dolphinemu", true), "a profile that sets the fan: edited");
        eq("FAN MODE max", Options.fanLine("max", null, true), "no active game: never a PROFILE SET");
        // hypnos-hwd's event connection: again at once after one that was up, every 10 s otherwise
        eq(Options.HWD_RETRY_NOW_MS, Options.hwdRetryMs(true, 60_000), "the daemon restarted: reconnect at once");
        eq(Options.HWD_RETRY_MS, Options.hwdRetryMs(false, 0), "no daemon: back off");
        eq(Options.HWD_RETRY_MS, Options.hwdRetryMs(true, 50), "accepted and closed at once (the 17th client): back off");
        check(Options.HWD_RETRY_NOW_MS < 1000, "at once is under a second");
        eq(1, Options.indexOf(Options.FAN, "stock"), "Smart is the kernel's own curve");
        eq(2, Options.padStyleIndex(Options.kv("layout=xbox ignore_mask=fffff")), "everything ignored is Ban on use");
        eq(1, Options.padStyleIndex(Options.kv("layout=nintendo ignore_mask=0")), "nintendo is Standard layout");
        // the lock is a switch of its own: the layout row never holds it, and a locked pad still shows its layout
        eq(2, Options.PAD_LAYOUTS, "two layouts to pick between");
        eq(0, Options.padLayoutIndex(Options.kv("layout=xbox ignore=fffff")), "a locked pad's layout is still its layout");
        eq(1, Options.padLayoutIndex(Options.kv("layout=nintendo ignore=0")), "nintendo layout");
        eq(-1, Options.padLayoutIndex(Options.kv("ignore=0")), "no layout: unknown");
        check(Options.padLocked(Options.kv("layout=xbox ignore=fffff")), "everything ignored: locked");
        check(!Options.padLocked(Options.kv("layout=xbox ignore=0")), "nothing ignored: not locked");
        // a row's group heading and help are data (drawn by MenuView); stepping a two-choice row never reaches a third
        Row faces = Row.choice("pad", "Face buttons", new String[] { Options.PAD_STYLE[0].label, Options.PAD_STYLE[1].label }, 0);
        faces.nudge(-1);
        eq(1, faces.index, "left from the first layout is the second, not the lock");
        eq("", faces.section, "no heading unless given");
        // a dimmed row says why at the foot (T11): the daemon missing, or the part; enabled rows keep their help
        eq(Options.OFF_HWD, Options.offReason("perf", ""), "perf dimmed with no daemon: the daemon");
        eq(Options.OFF_DEVICE, Options.offReason("leds", "fan perf"), "lights dimmed with a daemon: the device");
        eq(Options.OFF_RATE, Options.offReason("rate", "fan"), "one refresh rate");
        eq(Options.OFF_SYSTEM, Options.offReason("wifi", ""), "a system setting");
        Row dim = Row.toggle("bypass", "Charge bypass", null);
        dim.help = "what it does";
        dim.off = Options.offReason(dim.key, "");
        eq(Options.OFF_HWD, dim.footLine(), "a dimmed row's foot line is its reason");
        // ...and in short, on the line under its label, always (not only while focused)
        dim.offShort = Options.offShort(dim.key, "");
        eq(Options.SHORT_HWD, dim.subLine(), "a dimmed row's line under the label: the daemon, short");
        eq(Options.SHORT_DEVICE, Options.offShort("leds", "fan perf"), "short: the device");
        eq(Options.SHORT_SCREEN, Options.offShort("top", "fan"), "short: a screen off");
        eq(Options.SHORT_RATE, Options.offShort("rate", "fan"), "short: one refresh rate");
        eq(Options.SHORT_SYSTEM, Options.offShort("wifi", ""), "short: a system setting");
        for (String k : new String[] { "perf", "fan", "pad", "triggers", "padlock", "leds", "ledlevel", "bypass", "top",
                "bottom", "rate", "wifi", "bt", "usb", "haptics", "landscape", "autolock" })
            for (String caps : new String[] { "", "fan perf" })
                check(Options.offShort(k, caps).length() <= 32, "short reason fits under a label: " + k);
        dim.enabled = true;
        eq("what it does", dim.footLine(), "an enabled row's foot line is its help");
        eq("", dim.subLine(), "an enabled row has no line under its label");
        // a row asking (X on an app's row): its question is the foot line, whatever else
        Row app = Row.action("task", "RetroArch", "Top screen");
        app.help = "Go to this app";
        app.asking = "Press X again";
        app.askingHelp = "Press X once more to close RetroArch";
        eq("Press X once more to close RetroArch", app.footLine(), "the asking row's foot line is its question");
        app.asking = "";
        eq("Go to this app", app.footLine(), "the question withdrawn: its help again");
        // asked once: a second press on the same thing within the window does it; anything else asks anew
        Confirm q = new Confirm();
        check(!q.press("game", 1000), "first press asks");
        check(q.asking("game", 1500), "it is asking");
        check(q.press("game", 1000 + Confirm.WINDOW_MS), "second press within the window: do it");
        check(!q.asking("game", 5000), "done: no longer asking");
        check(!q.press(7, 10_000), "another subject asks");
        check(!q.press(8, 10_100), "a third one replaces it, asks");
        check(!q.press(7, 10_200), "the first is no longer asked: asks again");
        check(q.press(7, 10_300), "...then does it");
        check(!q.press(9, 20_000) && !q.press(9, 20_001 + Confirm.WINDOW_MS), "too late: asks again");
        q.clear();
        check(!q.press(9, 20_002 + Confirm.WINDOW_MS), "cleared: asks again");
        check(Options.hasCap("fan fan_trips leds perf home", "leds") && !Options.hasCap("fan_trips", "fan") && !Options.hasCap(null, "x"), "caps");
        eq(0, Options.step(-1, 1, 4), "unknown, right: first");
        eq(3, Options.step(-1, -1, 4), "unknown, left: last");
        eq(0, Options.step(3, 1, 4), "wraps right");
        eq(3, Options.step(0, -1, 4), "wraps left");
        eq(-1, Options.step(0, 1, 0), "no choices");
        eq(50, Options.pct(0.5f), "pct");
        eq(100, Options.pct(1.7f), "pct clamps");
    }

    static void rows() {
        Row s = Row.slider("v", "Volume", 0.5f, 0.1f);
        check(s.nudge(1), "slider up");
        eq("60%", s.valueText, "slider text");
        for (int i = 0; i < 10; i++) s.nudge(1);
        eq(1.0f, s.value, "slider stops at 100%");
        check(!s.nudge(1), "no change past the top");
        check(s.setFraction(0.04f) || s.value == 0f, "touch near 0");
        eq("0%", s.valueText, "slider bottom");
        Row u = Row.slider("b", "Bottom", -1, 0.05f);
        check(!u.enabled && !u.nudge(1), "unknown slider is unavailable");
        eq("—", u.valueText, "unavailable shows a dash");

        Row c = Row.choice("fan", "Fan", new String[] { "Quiet", "Smart", "Sports" }, -1);
        eq("—", c.valueText, "unknown choice");
        check(c.press(), "A moves a choice on");
        eq("Quiet", c.valueText, "first");
        c.nudge(-1);
        eq("Sports", c.valueText, "left wraps");

        Row t = Row.toggle("wifi", "Wi-Fi", Boolean.FALSE);
        check(t.press(), "A flips a switch");
        eq("On", t.valueText, "on");
        Row na = Row.toggle("bt", "Bluetooth", null);
        check(!na.enabled && !na.press(), "no adapter: unavailable");
        Row a = Row.action("clean", "Clean memory", "");
        check(!a.press() && !a.nudge(1), "an action has no value");
    }

    static void profiles() {
        Profiles.Event e = Profiles.parse("EVENT profile com.retroarch.aarch64 perf=performance fps=60 dnd=on");
        check(e != null, "profile event parsed");
        eq("com.retroarch.aarch64", e.pkg, "its package");
        eq(60, Profiles.fps(e.keys), "fps");
        eq("on", e.keys.get("dnd"), "dnd");
        Profiles.Event n = Profiles.parse("EVENT profile none");
        check(n != null && n.pkg == null && n.keys.isEmpty(), "none");
        check(Profiles.parse("EVENT home down") == null, "not a profile event");
        check(Profiles.parse("EVENT profile ") == null, "empty profile event");
        // the owner's own rates: a setting never set is recorded as unset and put back by clearing it, never as 0
        eq(Profiles.UNSET, Profiles.recorded(null), "never set: recorded as unset");
        eq("90.0", Profiles.recorded("90.0"), "a set rate recorded as it is");
        eq(null, Profiles.restored(Profiles.recorded(null)), "unset goes back as a cleared setting");
        eq("90.0", Profiles.restored(Profiles.recorded("90.0")), "a set rate goes back as it was");
        eq("0", Profiles.restored(Profiles.recorded("0")), "a real 0 that was set goes back as 0");
        eq(Profiles.UNSET, Profiles.legacy(0f), "an older record's 0 is taken as unset");
        eq("120.0", Profiles.legacy(120f), "an older record's rate is kept");
        Map<String, String> bad = new HashMap<>();
        bad.put("fps", "500");
        eq(-1, Profiles.fps(bad), "fps out of range");
        bad.put("fps", "x");
        eq(-1, Profiles.fps(bad), "fps not a number");
        eq(-1, Profiles.fps(new HashMap<>()), "no fps");

        eq("PROFILE FOREGROUND", Foreground.line(new ArrayList<>()), "nothing resumed");
        eq("PROFILE FOREGROUND org.dolphinemu.dolphinemu com.example.launcher",
            Foreground.line(Arrays.asList("org.dolphinemu.dolphinemu", "com.example.launcher")), "top screen first");
    }

    static void stats() {
        Map<String, String> m = Options.kv("cpu=34 cpu_mhz=2016 cpu_c=52 gpu=20 mem_used_mb=3174 mem_total_mb=11873 fan_pct=30 power_mw=-6200 battery=82");
        eq("CPU 34% 52°C · GPU 20% · RAM 3.1/12 GB · Fan 30% · -6.2 W · Battery 82%", Menu.statsLine(m), "stats line");
        eq("", Menu.statsLine(new HashMap<>()), "no stats");
        eq("Battery 82%", Menu.statsLine(Options.kv("battery=82")), "battery only");
        eq("Fan 3%", Menu.statsLine(Options.kv("mem_used_mb=lots power_mw=? fan_pct=3")), "garbage numbers left out");
    }

    /** where the menu opens: never on a dark panel (top 0, bottom 2, external 5; dock state 3) */
    static void displays() {
        final int T = Options.SCREEN_TOP, B = Options.SCREEN_BOTTOM, E = Options.SCREEN_EXTERNAL;
        int[] ids = { 0, 2 }, kinds = { T, B };
        eq(2, Options.menuDisplay(Options.STATE_DUAL, -1, ids, kinds, new boolean[] { true, true }), "dual: the bottom (stock)");
        eq(0, Options.menuDisplay(Options.STATE_TOP_ONLY, -1, ids, kinds, new boolean[] { true, false }), "top only: the top");
        eq(0, Options.menuDisplay(Options.STATE_TOP_ONLY, -1, new int[] { 0 }, new int[] { T }, new boolean[] { true }), "top only, the bottom display gone from the list: the top");
        eq(0, Options.menuDisplay(Options.STATE_TOP_ONLY, -1, ids, kinds, new boolean[] { true, true }), "top only while the bottom still powers down: the top");
        eq(2, Options.menuDisplay(Options.STATE_BOTTOM_ONLY, -1, ids, kinds, new boolean[] { false, true }), "bottom only: the bottom");
        eq(0, Options.menuDisplay(Options.STATE_DUAL, -1, ids, kinds, new boolean[] { true, false }), "dual, the bottom panel dark anyway: the top");
        eq(2, Options.menuDisplay(Options.STATE_BOTTOM_ONLY, -1, ids, kinds, new boolean[] { false, true }), "bottom only, top dark: the bottom");
        int[] ids3 = { 0, 2, 5 }, kinds3 = { T, B, E };
        eq(5, Options.menuDisplay(3, 3, ids3, kinds3, new boolean[] { false, false, true }), "docked: the external display");
        eq(5, Options.menuDisplay(3, 3, new int[] { 5 }, new int[] { E }, new boolean[] { true }), "docked, panels gone from the list: the external display");
        eq(0, Options.menuDisplay(3, 3, ids3, kinds3, new boolean[] { true, false, false }), "docked but no external lit (unplugged): a lit panel");
        eq(2, Options.menuDisplay(Options.STATE_DUAL, -1, ids3, kinds3, new boolean[] { true, true, true }), "not docked, a monitor attached: still the bottom");
        eq(5, Options.menuDisplay(Options.STATE_DUAL, -1, ids3, kinds3, new boolean[] { false, false, true }), "both panels dark, a monitor lit: the monitor");
        eq(0, Options.menuDisplay(Options.STATE_DUAL, -1, ids3, kinds3, new boolean[] { false, false, false }), "nothing lit: the default display");
        eq(0, Options.menuDisplay(9, -1, ids, kinds, new boolean[] { true, false }), "unknown state, bottom dark: the top");
        eq(T, Options.panelKind("local:4630946441858561667"), "the top panel by its physical address");
        eq(B, Options.panelKind("local:4630946482288158084"), "the bottom panel by its physical address (display 0 in bottom-only)");
        eq(-1, Options.panelKind("local:1234"), "another display");
        eq(-1, Options.panelKind(null), "no unique id");
        check(Options.dockOffered(3, true, 0), "dock offered: the state and a TV");
        check(!Options.dockOffered(3, false, 0), "no TV: no dock");
        check(Options.dockOffered(3, false, 3), "docked, the TV gone a moment: still shown (to leave)");
        check(!Options.dockOffered(-1, true, 0), "no DOCKED state in the ROM: no dock");
        eq("[1080, 1920]", Arrays.toString(Options.recordSize(1080, 1920, 1920)), "record: the top panel as it is");
        eq("[1920, 1080]", Arrays.toString(Options.recordSize(3840, 2160, 1920)), "record: a 4K TV scaled to 1080p");
        eq("[1240, 1080]", Arrays.toString(Options.recordSize(1240, 1080, 1920)), "record: the bottom panel");
        int[] odd = Options.recordSize(1921, 1083, 960);
        check(odd[0] % 2 == 0 && odd[1] % 2 == 0, "record: sizes stay even (" + Arrays.toString(odd) + ")");
        eq(14929920, Options.recordBitrate(1920, 1080), "record: 1080p60 about 15 Mbit/s");
        eq(20000000, Options.recordBitrate(3840, 2160), "record: capped at 20 Mbit/s");
    }

    /** the motion tokens' rules (Theme17) and the shape library (Shapes) */
    static void motion() {
        // effects springs never overshoot; spatial ones may, a little; the standard spatial set barely
        Theme17.Spring[] effects = { Theme17.EFFECTS_FAST, Theme17.EFFECTS_DEFAULT, Theme17.EFFECTS_SLOW };
        Theme17.Spring[] spatial = { Theme17.SPATIAL_FAST, Theme17.SPATIAL_DEFAULT, Theme17.SPATIAL_SLOW };
        Theme17.Spring[] standard = { Theme17.STANDARD_SPATIAL_FAST, Theme17.STANDARD_SPATIAL_DEFAULT, Theme17.STANDARD_SPATIAL_SLOW };
        for (Theme17.Spring sp : effects) check(peak(sp) <= 1f, "effects spring (" + sp.damping + ", " + sp.stiffness + ") never overshoots: " + peak(sp));
        for (Theme17.Spring sp : spatial) check(peak(sp) > 1f && peak(sp) < 1.2f, "spatial spring (" + sp.damping + ", " + sp.stiffness + ") overshoots a little: " + peak(sp));
        for (Theme17.Spring sp : standard) check(peak(sp) < 1.005f, "standard spatial spring (" + sp.damping + ", " + sp.stiffness + ") has no visible overshoot: " + peak(sp));
        check(peak(Theme17.MORPH) > 1.05f, "the morph spring's progress passes 1: " + peak(Theme17.MORPH));
        eq(0.6f, Theme17.MORPH.damping, "morph spring damping (LoadingIndicator)");
        eq(200f, Theme17.MORPH.stiffness, "morph spring stiffness");
        eq(650L, Theme17.MORPH_MS, "a morph every 650 ms");
        eq(4666L, Theme17.TURN_MS, "a global turn every 4666 ms");
        long exit = Theme17.EFFECTS_DEFAULT.settleMs;
        check(exit >= 200 && exit <= 250, "the exit's spring (effects default) rests in 200 to 250 ms: " + exit);
        check(Theme17.STANDARD_SPATIAL_FAST.settleMs <= exit, "the exit's movement rests before its fade: " + Theme17.STANDARD_SPATIAL_FAST.settleMs);

        // a speed carried into a new target: kick starts at 0 rising at 1 a second and dies out; speed is the
        // derivative of p1 + (p0 - p1)(1 - value) + v0 kick (numerically), and the speed at the start is v0
        for (Theme17.Spring sp : new Theme17.Spring[] { Theme17.SPATIAL_FAST, Theme17.STANDARD_SPATIAL_DEFAULT, Theme17.EFFECTS_FAST }) {
            final String n = "(" + sp.damping + ", " + sp.stiffness + ")";
            check(sp.kick(0) == 0 && Math.abs(sp.kick(0.2f) / 0.0002f - 1) < 0.02f, n + " kick: 0 at the start, rising at 1/s");
            check(Math.abs(sp.kick(sp.settleMs - 1)) * 5000 < 1.5f, n + " kick: under 1.5 px by the end at 5000 px/s");
            check(Math.abs(sp.speed(0, 0, 100, 700) - 700) < 1, n + " speed: v0 at the start");
            float worst = 0;
            for (float t = 5; t < sp.settleMs - 5; t += 7) {
                final float x0 = 100 * (1 - (1 - sp.value(t - 0.5f))) + 700 * sp.kick(t - 0.5f);
                final float x1 = 100 * (1 - (1 - sp.value(t + 0.5f))) + 700 * sp.kick(t + 0.5f);
                worst = Math.max(worst, Math.abs((x1 - x0) * 1000 - sp.speed(t, 0, 100, 700)));
            }
            check(worst < 20, n + " speed: the derivative of the motion (worst " + worst + " px/s off)");
        }

        // shapes: the largest radius 1, nothing inside out, the cookie the logo's, the morph's ends its shapes
        for (int sh = 0; sh < Shapes.NAMES.length; sh++) {
            float max = 0, min = 2;
            for (int i = 0; i < Shapes.N; i++) { max = Math.max(max, Shapes.radius(sh, i)); min = Math.min(min, Shapes.radius(sh, i)); }
            check(Math.abs(max - 1) < 1e-4, Shapes.NAMES[sh] + ": largest radius 1 (" + max + ")");
            check(min > 0.45f, Shapes.NAMES[sh] + ": smallest radius " + min);
        }
        int up = Shapes.N * 3 / 4; // (-90 degrees, screen y down: straight up)
        check(Math.abs(Shapes.radius(Shapes.COOKIE9, up) - 1) < 1e-4, "cookie9: a tip points up (make-logo.py COOKIE_ROT)");
        int valley = up + Shapes.N / 18; // (20 degrees on: between two of nine tips)
        float want = (float) (1 - 0.11 * (1 - Math.sqrt(0.06 / 1.06)));
        check(Math.abs(Shapes.radius(Shapes.COOKIE9, valley) - want) < 1e-3, "cookie9: valleys at 1 - 0.11 (rounded by 0.06): " + Shapes.radius(Shapes.COOKIE9, valley));
        float rmin = 2, rmax = 0;
        for (int i = 0; i < Shapes.N; i++) { rmin = Math.min(rmin, Shapes.radius(Shapes.CIRCLE, i)); rmax = Math.max(rmax, Shapes.radius(Shapes.CIRCLE, i)); }
        check(rmin == 1 && rmax == 1, "circle: radius 1 all round");
        check(Shapes.radius(Shapes.PENTAGON, up) > 0.95f && Shapes.radius(Shapes.PENTAGON, up + Shapes.N / 10) < 0.9f, "pentagon: a corner up, an edge 36 degrees on");
        boolean ends = true, over = false;
        for (int i = 0; i < Shapes.N; i++) {
            ends &= Shapes.mix(Shapes.COOKIE9, Shapes.SOFTBURST, 0, i) == Shapes.radius(Shapes.COOKIE9, i);
            ends &= Math.abs(Shapes.mix(Shapes.COOKIE9, Shapes.SOFTBURST, 1, i) - Shapes.radius(Shapes.SOFTBURST, i)) < 1e-6;
            float b = Shapes.radius(Shapes.SOFTBURST, i), a0 = Shapes.radius(Shapes.COOKIE9, i);
            if (b != a0) over |= Math.abs(Shapes.mix(Shapes.COOKIE9, Shapes.SOFTBURST, 1.1f, i) - (b + 0.1f * (b - a0))) < 1e-5;
        }
        check(ends, "morph: progress 0 is the first shape, 1 the second");
        check(over, "morph: progress past 1 goes on past the second shape (overshoot)");
        eq(7, Shapes.LOADING.length, "the loading indicator's seven shapes");
        eq(Shapes.SOFTBURST, Shapes.LOADING[0], "loading: soft burst first");
        eq(Shapes.COOKIE9, Shapes.LOADING[1], "loading: then the 9-sided cookie");
        eq(Shapes.OVAL, Shapes.LOADING[6], "loading: oval last");
    }

    /** a spring's highest value, ms by ms */
    static float peak(Theme17.Spring s) {
        float p = 0;
        for (int t = 0; t <= 3000; t++) p = Math.max(p, s.value(t));
        return p;
    }

    public static void main(String[] args) {
        thorKey();
        options();
        displays();
        rows();
        profiles();
        stats();
        motion();
        System.out.println(checks + " checks, " + failed + " failed");
        System.exit(failed == 0 ? 0 : 1);
    }
}
