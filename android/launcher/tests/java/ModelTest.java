package org.hypnos.launcher;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileWriter;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;

/**
 * The launcher's model on a PC: the launch table (LaunchTable, the Java port of ui/src/android_launch.cpp, with the
 * checks the C++ reader's launch-test had), the library (Library: systems.conf merged with the card's, the scan,
 * covers, play stats), against fixtures and against the repository's real android/system/launch.conf and
 * buildroot/board/thor/systems.conf.  java ... org.hypnos.launcher.ModelTest <tests dir> <repo>
 */
public final class ModelTest {
    private static int failed;

    private static void check(boolean ok, String what) {
        System.out.println((ok ? "ok   " : "FAIL ") + what);
        if (!ok) failed++;
    }

    private static void write(File f, String s) throws IOException {
        f.getParentFile().mkdirs();
        try (FileWriter w = new FileWriter(f)) { w.write(s); }
    }

    public static void main(String[] a) throws Exception {
        File dir = new File(a[0]), repo = new File(a[1]);

        // ---- the launch table ----
        LaunchTable t = new LaunchTable();
        check(t.load(new File(dir, "sample-launch.conf")) & t.load(new File(dir, "card-launch.conf")), "two layers read");
        check(t.entries.size() == 8, "eight sections ([broken] has no package and is left out)");
        boolean warnedPkg = false, warnedData = false;
        for (String w : t.warnings) { warnedPkg |= w.contains("[broken] has no package"); warnedData |= w.contains("bogus"); }
        check(warnedPkg, "a section with no package is warned about");
        check(warnedData, "a bad data value is warned about");
        LaunchTable.Entry gba = t.find("gba", "");
        check(gba != null && gba.pkg.equals("com.retroarch.aarch64") && gba.action.equals("android.intent.action.MAIN"), "gba: package and action");
        check(gba != null && gba.flags.size() == 2 && gba.flags.get(1).equals("FLAG_ACTIVITY_CLEAR_TASK"), "gba: flags split");
        check(gba != null && gba.extras.size() == 3 && gba.extras.get(0)[0].equals("ROM"), "gba: extras in the file's order");
        String core = LaunchTable.coreOf("/usr/libexec/banana/run-retroarch mgba %ROM%", "", "");
        check(core.equals("mgba"), "the core from the run line");
        check(LaunchTable.coreOf("/usr/libexec/banana/run-retroarch mgba %ROM%", "gpsp", "").equals("gpsp"), "the card's core.<id> wins");
        check(LaunchTable.coreOf("/usr/libexec/banana/run-ppsspp %ROM%", "", "").isEmpty(), "no core for a standalone emulator");
        String rom = "/storage/ABCD-1234/roms/gba/Game (USA).gba";
        check(LaunchTable.expand(gba.extras.get(0)[1], rom, core).equals(rom), "%ROM% put in");
        boolean lib = false;
        for (String[] x : gba.extras) lib |= LaunchTable.expand(x[1], rom, core).equals("/data/data/com.retroarch.aarch64/cores/mgba_libretro_android.so");
        check(lib, "%CORE% put in");
        LaunchTable.Entry psp = t.find("psp", "");
        check(psp != null && psp.pkg.equals("org.ppsspp.ppssppgold") && psp.activity.isEmpty(), "the card's [psp] replaces the ROM's whole");
        check(psp != null && psp.data.equals("none"), "a bad data value leaves the default");
        check(t.find("snes", "") == null, "a system with no entry: none");
        File tmp = Files.createTempDirectory("launcher-model").toFile();
        File pc = new File(tmp, "Game.pc"), sv = new File(tmp, "monkey.scummvm");
        write(pc, "exe = Game.exe\nsteam = 1145360\n");
        write(sv, "\n  monkey1  \n");
        check(LaunchTable.expand(t.find("pc", "").data, pc.getPath(), "").equals("gamenative://run?appid=1145360&gamesource=STEAM"), "%ROMKEY:steam% from a .pc file");
        LaunchTable.Entry st = t.find("scummvm", "standalone");
        check(st != null && st.pkg.equals("org.scummvm.scummvm"), "a variant: [scummvm.standalone]");
        check(t.find("scummvm", "nope") == t.find("scummvm", ""), "an unknown variant: the plain section");
        check(LaunchTable.expand(st.data, sv.getPath(), "").equals("scummvm:monkey1"), "%ROMTEXT%: the first non-empty line, trimmed");
        {
            // a big file with no line ends: read no further than ROM_TEXT_MAX (on the main thread, as a game starts)
            File big = new File(sv.getParentFile(), "big.scummvm");
            try (java.io.FileOutputStream o = new java.io.FileOutputStream(big)) {
                byte[] x = new byte[1 << 20];
                java.util.Arrays.fill(x, (byte) 'x');
                for (int k = 0; k < 4; k++) o.write(x);
            }
            check(LaunchTable.romText(big.getPath()).length() == LaunchTable.ROM_TEXT_MAX, "%ROMTEXT%: a big file read no further than its head");
            big.delete();
        }
        check(t.find("files", "").page().equals("files") && t.find("scummvm", "").page().isEmpty(), "banana:<page>");
        check(t.find("ports", "") == null && t.hidden("ports") && !t.hidden("files"), "package = none: hidden, no entry");

        // ---- the library on a made-up card ----
        File roms = new File(tmp, "roms"), data = new File(tmp, "banana");
        write(new File(roms, "gba/Monkey Puzzle League (USA).gba"), "x");
        write(new File(roms, "gba/sub/Fruit Fighters [!].gba"), "x");
        write(new File(roms, "gba/readme.txt"), "x");
        write(new File(roms, "gba/media/box/Monkey Puzzle League (USA).png"), "x");
        write(new File(roms, "gba/media/snap/Monkey Puzzle League (USA).jpg"), "x");
        write(new File(roms, "gba/media/title/Monkey Puzzle League (USA).png"), "x");
        write(new File(roms, "gba/sub/media/title/Fruit Fighters [!].png"), "x");
        write(new File(roms, "psp/Peel Quest.iso"), "x");
        write(new File(data, "systems.conf"), "[psp]\nname = PSP (card)\n[gba]\next = gba\n");
        write(new File(data, "playstats.tsv"), "gba/Monkey Puzzle League (USA).gba\t3\t600\t1700000000\t1\t9\n");
        String sys = "[gba]\nname = Game Boy Advance\next = gba zip\n[psp]\nname = PSP\next = iso cso\nperf = performance\n"
                + "[ports]\nname = Ports\next = sh\n[files]\nname = Files\nfolder = /usr/share/banana/apps/files\next = app\n";
        Library l = new Library();
        try (InputStream in = new java.io.ByteArrayInputStream(sys.getBytes())) { l.loadSystems(in, new File(data, "systems.conf"), t); }
        check(l.systems.size() == 2 && l.systems.get(0).id.equals("gba"), "systems in order; hidden ports and the image's own apps left out");
        check(l.system("psp").name.equals("PSP (card)") && l.system("psp").perf.equals("performance"), "the card's systems.conf changes only its keys");
        check(l.system("gba").exts.length == 1, "the card's ext replaces the image's");
        l.loadStats(new File(data, "playstats.tsv"));
        l.scan(roms);
        Library.Sys g = l.system("gba");
        check(g.games.size() == 2, "games found by extension, one folder down too; other files left out");
        check(g.games.get(0).title.equals("Fruit Fighters") && g.games.get(1).title.equals("Monkey Puzzle League"), "titles without tags, sorted");
        check(g.games.get(1).cover != null && g.games.get(0).cover == null, "the box art in media/box by the file's name");
        check(l.recent(5).size() == 1 && l.recent(5).get(0).plays == 3, "the recent games from playstats.tsv");
        File snap = Library.snap(g.games.get(1)), title = Library.snap(g.games.get(0));
        check(snap != null && snap.getPath().endsWith("gba/media/snap/Monkey Puzzle League (USA).jpg"), "the backdrop: media/snap by the file's name, before media/title");
        check(title != null && title.getPath().endsWith("gba/sub/media/title/Fruit Fighters [!].png"), "the backdrop: media/title when there is no snap");
        check(Library.snap(l.system("psp").games.get(0)) == null, "the backdrop: none (the color tint alone)");
        // the rescan's stamp: unchanged folders say so; a game added in a subfolder, or a system's folder made, doesn't
        check(l.stamp() == l.stamped, "the stamp: unchanged folders, no read");
        File sub = new File(roms, "gba/sub");
        long was = sub.lastModified();
        write(new File(sub, "New Game.gba"), "x");
        sub.setLastModified(was + 2000);	// (a file system's time may be coarse: the copy is seconds later)
        check(l.stamp() != l.stamped, "the stamp: a game added one folder down is seen");
        l.scan(roms);
        check(l.system("gba").games.size() == 3 && l.stamp() == l.stamped, "the stamp: read again, settled");
        new File(roms, "psp").setLastModified(new File(roms, "psp").lastModified() - 5000);
        check(l.stamp() != l.stamped, "the stamp: a system folder's change is seen");
        l.scan(roms);
        new File(sub, "New Game.gba").delete();
        sub.setLastModified(was + 4000);
        check(l.stamp() != l.stamped, "the stamp: a game removed is seen");
        l.scan(roms);
        check(l.system("gba").games.size() == 2, "the stamp: and gone after the read");
        File box = new File(roms, "psp/media/box");
        write(new File(box, "Peel Quest.png"), "x");
        check(l.stamp() != l.stamped, "the stamp: a cover added (its media/box made) is seen");
        l.scan(roms);
        check(l.system("psp").games.get(0).cover != null, "the stamp: and the cover joined after the read");
        write(new File(roms, "gba/sub/media/box/FRUIT FIGHTERS [!].JPG"), "x");
        l.scan(roms);
        File ff = l.system("gba").games.get(0).cover;
        check(ff != null && ff.getName().equals("FRUIT FIGHTERS [!].JPG"), "a cover whose name differs in case only (as the card's FAT matches it)");
        new File(roms, "gba/sub/media/box/FRUIT FIGHTERS [!].JPG").delete();
        l.scan(roms);
        Library.record(new File(data, "playstats.tsv"), "gba/Monkey Puzzle League (USA).gba", 1, 0, 1800000000L);
        Library.record(new File(data, "playstats.tsv"), "psp/Peel Quest.iso", 1, 0, 1800000001L);
        Library.record(new File(data, "playstats.tsv"), "psp/Peel Quest.iso", 0, 120, 1800000100L);
        String stats = new String(Files.readAllBytes(new File(data, "playstats.tsv").toPath()));
        check(stats.contains("gba/Monkey Puzzle League (USA).gba\t4\t600\t1800000000\t1\t9"), "a play recorded; the achievements columns kept");
        check(stats.contains("psp/Peel Quest.iso\t1\t120\t1800000001"), "a new game's line; its play time added later");
        Library.record(new File(data, "playstats.tsv"), "psp/Peel Quest.iso", 0, -5000, 1800000200L);
        stats = new String(Files.readAllBytes(new File(data, "playstats.tsv").toPath()));
        check(stats.contains("psp/Peel Quest.iso\t1\t120\t1800000001"), "negative seconds (a clock gone back) add nothing");
        // after a game: the stats alone read again, the games kept (copied: the one on screen is never changed)
        Library.record(new File(data, "playstats.tsv"), "psp/Peel Quest.iso", 1, 30, 1800000300L);
        Library.Game before = l.system("psp").games.get(0);
        Library ws2 = l.withStats(new File(data, "playstats.tsv"));
        Library.Game after = ws2.system("psp").games.get(0);
        check(after != before && after.plays == 2 && after.seconds == 150 && after.last == 1800000300L && before.plays != 2,
                "withStats: the new counters on a copy (" + after.plays + ", " + after.seconds + ")");
        check(ws2.system("gba").games.size() == 2 && after.sys == ws2.system("psp") && after.file.equals(before.file),
                "withStats: the same games, in their own systems");
        check(ws2.stamp() == ws2.stamped && ws2.scanned.equals(l.scanned), "withStats: the folders' stamp carried over");
        check(ws2.recent(5).get(0).title.equals("Peel Quest"), "withStats: the recent row follows the new play");
        // Recently added: the newest files first, their times carried over by withStats; how many and the newest
        Library.Game older = ws2.system("gba").games.get(0), newer = ws2.system("gba").games.get(1);
        older.added = 1000; newer.added = 5000; after.added = 3000;
        java.util.List<Library.Game> nw = ws2.newest(2);
        check(nw.size() == 2 && nw.get(0) == newer && nw.get(1) == after, "newest: the newest files first, at most the number asked");
        long[] arr = ws2.arrivals();
        check(arr[0] == 3 && arr[1] == 5000, "arrivals: how many games, and the newest file's time");
        check(l.withStats(new File(data, "playstats.tsv")).system("gba").games.get(0).added == l.system("gba").games.get(0).added,
                "withStats: the files' times carried over");
        // two threads recording at once (a start and the last game's play time): every play counted, no line lost
        File race = new File(data, "race.tsv");
        Thread[] ws = new Thread[4];
        for (int i = 0; i < ws.length; i++) {
            final String key = "gba/game" + i + ".gba";
            ws[i] = new Thread(() -> { for (int n = 0; n < 25; n++) Library.record(race, key, 1, 10, 1800000000L + n); });
            ws[i].start();
        }
        for (Thread w : ws) w.join();
        String rs = new String(Files.readAllBytes(race.toPath()));
        boolean all = true;
        for (int i = 0; i < ws.length; i++) all &= rs.contains("gba/game" + i + ".gba\t25\t250\t");
        check(all && rs.split("\n").length == ws.length, "records from four threads at once: none lost");
        File unreadable = new File(data, "dir.tsv");
        unreadable.mkdirs();
        Library.record(unreadable, "gba/x.gba", 1, 0, 1L);
        check(unreadable.isDirectory() && !new File(data, "dir.tsv.tmp").exists(), "a file that can't be read is not rewritten");

        // ---- the repository's real files ----
        LaunchTable real = new LaunchTable();
        File lc = new File(repo, "android/system/launch.conf"), sc = new File(repo, "buildroot/board/thor/systems.conf");
        if (real.load(lc) && sc.isFile()) {
            for (String w : real.warnings) System.out.println("     warning: " + w);
            check(real.warnings.isEmpty(), "android/system/launch.conf reads with no warnings");
            Library rl = new Library();
            try (InputStream in = new FileInputStream(sc)) { rl.loadSystems(in, null, real); }
            StringBuilder none = new StringBuilder();
            for (Library.Sys s : rl.systems) if (real.find(s.id, "") == null) none.append(' ').append(s.id);
            System.out.println("     " + rl.systems.size() + " systems on Android's shelves" + (none.length() > 0 ? ", with no entry:" + none : ""));
            check(rl.systems.size() > 40 && none.length() == 0, "every system on the shelves has an entry");
            // a game page's Emulator: the system's entry first, then its variants, with their packages
            java.util.List<String[]> nds = real.variants("nds");
            check(nds.size() >= 2 && nds.get(0)[0].isEmpty() && nds.get(1)[0].equals("drastic") && !nds.get(1)[1].isEmpty(),
                    "variants: nds's own entry, then [nds.drastic] (" + nds.size() + ")");
            check(real.variants("no-such-system").isEmpty(), "variants: none for a system without an entry");
        } else System.out.println("     (the repository's launch.conf or systems.conf not there: skipped)");

        System.out.println(failed > 0 ? "ModelTest: " + failed + " FAILED" : "ModelTest: all passed");
        System.exit(failed > 0 ? 1 : 0);
    }
}
