package org.hypnos.launcher;

import android.content.Context;
import android.content.SharedPreferences;
import android.text.format.DateUtils;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * What the top screen's game page (TopView, X on a game) knows and changes about a game, and the two tabs' rules
 * that come with it:
 *   facts         when it was played last, its performance profile's value, the emulator it starts with;
 *   Performance   the per-game profile kept by hypnos-hwd (PROFILE GET / PROFILE SET <package> perf=.. gpuboost=..,
 *                 docs/gaming-lineage/gaming.md "Per-game hardware profiles"), the same the Thor menu's performance
 *                 row edits while the game plays. hwd keys a profile by package: it is the game's emulator's, so it
 *                 holds for the other games that emulator starts too;
 *   Emulator      a launch.conf variant ([<system>.<variant>]) whose package is installed, chosen for this game alone
 *                 (the preference "emu.<system>/<file>"; Games.launch reads it before settings.conf's launch.<system>);
 *                 only when its system has more than one installed;
 *   Hide          the preference "hidden" ("<system>/<file>" each); the options sheet's "Show hidden games" clears it;
 *   arrived       the Recently added tab: shown for a week after something new came (more games than before, or a
 *                 newer file than any before), with the 10 newest files.
 * Preferences in "hypnos", as the favourites. hypnos-hwd is asked on a thread; nothing here waits for it on the
 * main thread.
 */
final class GamePage {
    /** the profile's values, in rising order, as the Thor menu names them ("default": no key, the owner's setting) */
    static final String[] PERF = { "default", "powersave", "balanced", "performance", "superdrastic" };
    static final String[] PERF_NAMES = { "Default", "Power saving", "Balanced", "High", "Max" };

    /** each emulator package's profile value as hwd last said (main thread); absent: not asked yet */
    private static final Map<String, String> perf = new HashMap<>();
    /** hypnos-hwd answered no PROFILE request (no daemon, an image without profiles): the pill is left out */
    private static boolean noHwd;

    private static SharedPreferences prefs(Context c) { return c.getSharedPreferences("hypnos", Context.MODE_PRIVATE); }

    static String key(Library.Game g) { return g.sys.id + "/" + g.rel; }

    // ---- facts ---------------------------------------------------------------------------------------------------

    static TopView.Page facts(Context c, TopView v, Library.Game g) {
        TopView.Page p = new TopView.Page();
        p.last = g.last > 0 ? "Last played " + DateUtils.getRelativeTimeSpanString(g.last * 1000, System.currentTimeMillis(),
                DateUtils.DAY_IN_MILLIS, DateUtils.FORMAT_ABBREV_RELATIVE) : "Never played";
        // the emulator: only when there is a choice among installed ones
        List<String[]> ways = installed(c, g);
        if (ways.size() > 1) p.emulator = label(c, ways.get(index(ways, chosen(c, g)))[1]);
        String pkg = pkgOf(c, g);
        if (pkg != null && !noHwd) {
            String now = perf.get(pkg);
            p.perf = name(now == null ? "default" : now);
            if (now == null) ask(c, v, g, pkg);
        }
        return p;
    }

    /** the page is open on this game (an answer from hwd may come after it closed, or moved on) */
    private static boolean showing(TopView v, Library.Game g) {
        Tile t = v.pageTile();
        return t != null && t.payload instanceof Library.Game && key((Library.Game) t.payload).equals(key(g));
    }

    private static String name(String value) {
        for (int i = 0; i < PERF.length; i++) if (PERF[i].equals(value)) return PERF_NAMES[i];
        return PERF_NAMES[0];
    }

    /** the profile's value from hwd, on a thread; the page told again if it still shows this game */
    private static void ask(Context c, TopView v, Library.Game g, String pkg) {
        new Thread(() -> {
            String r = Hwd.request("PROFILE GET " + pkg);
            String value = "default";
            if (r != null) for (String w : r.split("\\s+")) if (w.startsWith("perf=")) value = w.substring(5);
            final String got = value;
            final boolean none = r == null;
            Core.ui.post(() -> {
                if (none) noHwd = true; else perf.put(pkg, got);
                if (showing(v, g)) v.setPage(facts(c, v, g));
            });
        }, "hypnos-profile").start();
    }

    /** A on Performance: the next value, kept by hwd for the emulator's package (PROFILE SET), the page told */
    static void nextPerf(Context c, TopView v, Library.Game g) {
        String pkg = pkgOf(c, g);
        if (pkg == null) return;
        String now = perf.get(pkg);
        int i = 0;
        for (int k = 0; k < PERF.length; k++) if (PERF[k].equals(now)) i = k;
        final String next = PERF[(i + 1) % PERF.length];
        perf.put(pkg, next);
        v.setPage(facts(c, v, g));
        // (Max is the menu's superdrastic with the GPU boost, as the Thor menu's performance row sets it)
        final String line = "PROFILE SET " + pkg + " perf=" + next + " gpuboost=" + (next.equals("superdrastic") ? "on" : "default");
        new Thread(() -> {
            if (Hwd.request(line) != null) return;
            Core.ui.post(() -> { perf.remove(pkg); noHwd = true; if (showing(v, g)) v.setPage(facts(c, v, g)); });
        }, "hypnos-profile").start();
    }

    // ---- the emulator --------------------------------------------------------------------------------------------

    /** the game's own choice ("" its system's entry, else a variant), or null: none (the card's settings.conf decides) */
    static String emulatorOf(Context c, Library.Game g) {
        return prefs(c).getString("emu." + key(g), null);
    }

    private static String chosen(Context c, Library.Game g) {
        String own = emulatorOf(c, g);
        return own != null ? own : Core.setting("launch." + g.sys.id);
    }

    /** the system's ways to start (launch.conf: its entry and its variants) whose package is installed */
    private static List<String[]> installed(Context c, Library.Game g) {
        List<String[]> out = new ArrayList<>();
        if (Core.table == null) return out;
        Set<String> apps = new HashSet<>();
        for (Apps.Entry e : Apps.list()) apps.add(e.pkg);
        for (String[] w : Core.table.variants(g.sys.id)) if (apps.contains(w[1])) out.add(w);
        return out;
    }

    private static int index(List<String[]> ways, String variant) {
        for (int i = 0; i < ways.size(); i++) if (ways.get(i)[0].equals(variant == null ? "" : variant)) return i;
        return 0;
    }

    private static String label(Context c, String pkg) {
        for (Apps.Entry e : Apps.list()) if (e.pkg.equals(pkg)) return e.label;
        return pkg;
    }

    /** A on Emulator: the next installed one, for this game alone */
    static void nextEmulator(Context c, TopView v, Library.Game g) {
        List<String[]> ways = installed(c, g);
        if (ways.size() < 2) return;
        String next = ways.get((index(ways, chosen(c, g)) + 1) % ways.size())[0];
        prefs(c).edit().putString("emu." + key(g), next).apply();
        v.setPage(facts(c, v, g));
    }

    /** the package the game starts with (its profile's key), or null: none, or one that depends on the file */
    static String pkgOf(Context c, Library.Game g) {
        LaunchTable t = Core.table;
        if (t == null) return null;
        LaunchTable.Entry e = t.find(g.sys.id, chosen(c, g));
        if (e == null || !e.page().isEmpty() || e.pkg.contains("%ROM")) return null;
        String core = LaunchTable.coreOf(g.sys.run, Core.setting("core." + g.sys.id), e.core);
        return LaunchTable.expand(e.pkg, g.file.getPath(), core);
    }

    // ---- hidden games --------------------------------------------------------------------------------------------

    /** the hidden games ("<system>/<file>"): a copy */
    static Set<String> hidden(Context c) {
        return new HashSet<>(prefs(c).getStringSet("hidden", new HashSet<>()));
    }

    static void hide(Context c, Library.Game g, boolean hide) {
        Set<String> h = hidden(c);
        if (hide) h.add(key(g)); else h.remove(key(g));
        prefs(c).edit().putStringSet("hidden", h).apply();
    }

    static void unhideAll(Context c) { prefs(c).edit().remove("hidden").apply(); }

    // ---- Recently added ------------------------------------------------------------------------------------------

    /** how long the Recently added tab stays after something new came */
    static final long ADDED_FOR_MS = 7 * DateUtils.DAY_IN_MILLIS;

    /**
     * Something new came (more games than the last read, or a file newer than any before; the first read counts):
     * the time is kept. True while that was less than a week ago.
     */
    static boolean arrived(Context c, Library lib) {
        long[] now = lib.arrivals();
        if (now[0] == 0) return false;
        SharedPreferences p = prefs(c);
        long count = p.getLong("addedCount", -1), top = p.getLong("addedTop", 0), at = p.getLong("addedAt", 0);
        long wall = System.currentTimeMillis();
        if (now[0] > count || now[1] > top) {
            at = wall;
            p.edit().putLong("addedCount", now[0]).putLong("addedTop", Math.max(top, now[1])).putLong("addedAt", at).apply();
        } else if (now[0] < count) p.edit().putLong("addedCount", now[0]).apply();	// (games removed: nothing new)
        return at > 0 && wall - at < ADDED_FOR_MS && wall >= at;
    }

    private GamePage() { }
}
