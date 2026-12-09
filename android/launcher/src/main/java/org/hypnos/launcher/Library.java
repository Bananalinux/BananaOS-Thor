package org.hypnos.launcher;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.Reader;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * The games on the card, as BananaOS's menu sees them: the Thor's systems.conf (buildroot/board/thor/systems.conf,
 * the APK's copy) with the card's banana/systems.conf merged over it per key, each system's games found in
 * roms/<folder> by extension, covers in <folder>/media/box/<name>.png|jpg (screenshots in media/snap, title screens in media/title), and play history from the card's
 * banana/playstats.tsv (the same file the Linux image's menu keeps: "<system>/<rel>\tplays\tseconds\tlast").
 * Plain Java (no Android classes): scanned on a worker thread, tested on a PC (tests/java).
 */
final class Library {
    static final class Sys {
        String id, name = "", maker = "", folder = "", run = "", perf = "";
        String[] exts = new String[0];
        boolean always, flat;
        final List<Game> games = new ArrayList<>();
    }

    static final class Game {
        Sys sys;
        File file;
        String rel, title;
        File cover;
        int plays;
        long seconds, last;
        /** the file's time (ms) as the scan found it: the Recently added tab's order */
        long added;
    }

    final List<Sys> systems = new ArrayList<>();
    /** the roms folder scanned (null: not scanned yet) and the folders the scan read, for stamp() */
    File scanned;
    final List<File> dirs = new ArrayList<>();
    /** the folders' times as the scan found them (each read before its folder was listed) */
    long stamped;
    final Map<String, long[]> stats = new HashMap<>();	// "<system>/<rel>" -> {plays, seconds, last}

    // ---- systems.conf --------------------------------------------------------------------------------------------

    /** sections in order; the card's file changes only the keys it sets ("key =" with nothing removes one) */
    static LinkedHashMap<String, LinkedHashMap<String, String>> readConf(Reader r, LinkedHashMap<String, LinkedHashMap<String, String>> into)
            throws IOException {
        BufferedReader in = new BufferedReader(r);
        LinkedHashMap<String, String> cur = null;
        for (String line; (line = in.readLine()) != null;) {
            String l = line.trim();
            if (l.isEmpty() || l.charAt(0) == '#' || l.charAt(0) == ';') continue;
            if (l.charAt(0) == '[') {
                int e = l.indexOf(']');
                String id = e < 0 ? "" : l.substring(1, e).trim();
                if (id.isEmpty()) { cur = null; continue; }
                cur = into.computeIfAbsent(id, k -> new LinkedHashMap<>());
                continue;
            }
            int eq = l.indexOf('=');
            if (eq < 0 || cur == null) continue;
            String k = l.substring(0, eq).trim(), v = l.substring(eq + 1).trim();
            if (v.isEmpty()) cur.remove(k); else cur.put(k, v);
        }
        return into;
    }

    /** the systems from the image's list and the card's, the ones the launch table hides left out */
    void loadSystems(InputStream image, File card, LaunchTable table) throws IOException {
        LinkedHashMap<String, LinkedHashMap<String, String>> conf = new LinkedHashMap<>();
        try (Reader r = new InputStreamReader(image)) { readConf(r, conf); }
        if (card != null && card.isFile()) try (Reader r = new FileReader(card)) { readConf(r, conf); }
        systems.clear();
        for (Map.Entry<String, LinkedHashMap<String, String>> e : conf.entrySet()) {
            Map<String, String> m = e.getValue();
            Sys s = new Sys();
            s.id = e.getKey();
            s.name = m.getOrDefault("name", s.id);
            s.maker = m.getOrDefault("maker", "");
            s.folder = m.getOrDefault("folder", s.id);
            s.run = m.getOrDefault("run", "");
            s.perf = m.getOrDefault("perf", "");
            s.always = "yes".equals(m.get("always"));
            s.flat = "yes".equals(m.get("flat"));
            List<String> ex = new ArrayList<>();
            for (String x : m.getOrDefault("ext", "").split("\\s+"))
                if (!x.isEmpty()) ex.add((x.startsWith(".") ? x.substring(1) : x).toLowerCase(Locale.ROOT));
            s.exts = ex.toArray(new String[0]);
            // (on Android: no Linux programs. A system the table hides, and the image's own apps under
            // /usr/share/banana/apps, whose pages the native menu drew, are not shelves here)
            if (table != null && table.hidden(s.id)) continue;
            if (s.folder.startsWith("/")) continue;
            systems.add(s);
        }
    }

    /**
     * The scanned folders' times now: different from stamped once a game was added to or taken from any folder the
     * scan read (a file or a folder made or removed changes its parent folder's time), so the launcher can look for new
     * games cheaply, two stats per folder (it and its media/box), and read the library again only when something
     * changed: a game, or a cover. Screenshots (media/snap, media/title) are looked for when a game is focused.
     */
    long stamp() {
        long h = 0;
        for (File d : dirs) h = h * 31 + d.lastModified();
        return h;
    }

    // ---- the games -----------------------------------------------------------------------------------------------

    /** each system's games under roms (2 folders deep unless flat), sorted by title; covers and play stats joined */
    void scan(File roms) {
        scanned = roms;
        dirs.clear();
        dirs.add(roms);
        stamped = roms.lastModified();
        for (Sys s : systems) {
            s.games.clear();
            File dir = new File(roms, s.folder);
            list(s, dir, "", 0, s.flat ? 0 : 2);
            Collections.sort(s.games, (a, b) -> a.title.compareToIgnoreCase(b.title));
        }
    }

    private void list(Sys s, File dir, String rel, int depth, int max) {
        // (a folder that isn't there is kept too: making it changes its time from 0; its media/box too, where the
        // covers are looked for, so covers added later are seen)
        File box = new File(dir, "media/box");
        dirs.add(dir);
        dirs.add(box);
        stamped = (stamped * 31 + dir.lastModified()) * 31 + box.lastModified();
        String[] names = dir.list();
        if (names == null) return;
        Arrays.sort(names);
        Map<String, String> covers = null;	// (media/box's names, listed once the folder has a game)
        for (String n : names) {
            if (n.startsWith(".")) continue;
            File f = new File(dir, n);
            if (f.isDirectory()) {
                if (depth < max && !n.equals("media") && !n.equals("images") && !n.equals("videos") && !n.equals("manuals"))
                    list(s, f, rel + n + "/", depth + 1, max);
                continue;
            }
            int dot = n.lastIndexOf('.');
            if (dot <= 0) continue;
            String ext = n.substring(dot + 1).toLowerCase(Locale.ROOT);
            boolean ok = false;
            for (String x : s.exts) if (x.equals(ext)) { ok = true; break; }
            if (!ok) continue;
            Game g = new Game();
            g.sys = s;
            g.file = f;
            g.rel = rel + n;
            g.added = f.lastModified();
            String stem = n.substring(0, dot);
            g.title = title(stem);
            if (covers == null) covers = names(box);
            g.cover = cover(box, covers, stem);
            long[] st = stats.get(s.id + "/" + g.rel);
            if (st != null) { g.plays = (int) st[0]; g.seconds = st[1]; g.last = st[2]; }
            s.games.add(g);
        }
    }

    /** a file name as a title: "(USA, Europe)", "[!]" and the like taken off, underscores as spaces */
    static String title(String stem) {
        StringBuilder b = new StringBuilder();
        int depth = 0;
        for (char c : stem.toCharArray()) {
            if (c == '(' || c == '[') depth++;
            else if ((c == ')' || c == ']') && depth > 0) depth--;
            else if (depth == 0) b.append(c == '_' ? ' ' : c);
        }
        String t = b.toString().replaceAll("\\s+", " ").trim();
        return t.isEmpty() ? stem : t;
    }

    /**
     * The game's screenshot for the hero's backdrop, or null: media/snap/<name> beside its file (where media/box has
     * its cover), else media/title/<name> (its title screen). Looked for when the game is focused, not at the scan:
     * a library of thousands pays nothing for it. Off the main thread.
     */
    static File snap(Game g) {
        File dir = g.file.getParentFile();
        String n = g.file.getName();
        int dot = n.lastIndexOf('.');
        String stem = dot > 0 ? n.substring(0, dot) : n;
        File f = cover(new File(dir, "media/snap"), stem);
        return f != null ? f : cover(new File(dir, "media/title"), stem);
    }

    /**
     * a folder's names by their lower case (each name's own spelling kept): the covers looked up in it without a stat
     * per game and extension (four, through the card's FUSE layer, for each of thousands of games), and matched as the
     * card's FAT or exFAT matches a name, whatever its case ("Game.PNG" for "Game"). Empty for no folder.
     */
    static Map<String, String> names(File dir) {
        Map<String, String> m = new HashMap<>();
        String[] l = dir.list();
        if (l == null) return m;
        Arrays.sort(l);
        for (String n : l) if (!n.startsWith(".")) m.putIfAbsent(n.toLowerCase(Locale.ROOT), n);
        return m;
    }

    private static final String[] COVER_EXTS = { ".png", ".jpg", ".jpeg", ".webp" };

    /** the game's box art in media/box (names: names(box)), png first, or null */
    private static File cover(File box, Map<String, String> names, String stem) {
        if (names.isEmpty()) return null;
        String s = stem.toLowerCase(Locale.ROOT);
        for (String x : COVER_EXTS) {
            String n = names.get(s + x);
            if (n != null) return new File(box, n);
        }
        return null;
    }

    private static File cover(File box, String stem) {
        for (String x : COVER_EXTS) {
            File f = new File(box, stem + x);
            if (f.isFile()) return f;
        }
        return null;
    }

    /**
     * This library with the play stats read again and nothing else: the same systems and games (copied, so the one
     * the screens show is never changed under them), each game's counters from the file. After a game, when no folder
     * changed (stamp), instead of a whole scan of the card for three numbers.
     */
    Library withStats(File statsFile) {
        Library l = new Library();
        l.scanned = scanned;
        l.dirs.addAll(dirs);
        l.stamped = stamped;
        l.loadStats(statsFile);
        for (Sys s : systems) {
            Sys c = new Sys();
            c.id = s.id; c.name = s.name; c.maker = s.maker; c.folder = s.folder; c.run = s.run; c.perf = s.perf;
            c.exts = s.exts; c.always = s.always; c.flat = s.flat;
            for (Game g : s.games) {
                Game n = new Game();
                n.sys = c; n.file = g.file; n.rel = g.rel; n.title = g.title; n.cover = g.cover; n.added = g.added;
                long[] st = l.stats.get(s.id + "/" + g.rel);
                if (st != null) { n.plays = (int) st[0]; n.seconds = st[1]; n.last = st[2]; }
                c.games.add(n);
            }
            l.systems.add(c);
        }
        return l;
    }

    /** the games played last, newest first */
    List<Game> recent(int max) {
        List<Game> all = new ArrayList<>();
        for (Sys s : systems) for (Game g : s.games) if (g.last > 0) all.add(g);
        Collections.sort(all, (a, b) -> Long.compare(b.last, a.last));
        return all.size() > max ? new ArrayList<>(all.subList(0, max)) : all;
    }

    /** the newest files (by their time on the card), newest first: the Recently added tab */
    List<Game> newest(int max) {
        List<Game> all = new ArrayList<>();
        for (Sys s : systems) all.addAll(s.games);
        Collections.sort(all, (a, b) -> Long.compare(b.added, a.added));
        return all.size() > max ? new ArrayList<>(all.subList(0, max)) : all;
    }

    /** how many games, and the newest file's time: what HomeActivity compares to see that something new arrived */
    long[] arrivals() {
        long n = 0, top = 0;
        for (Sys s : systems) for (Game g : s.games) { n++; top = Math.max(top, g.added); }
        return new long[] { n, top };
    }

    Sys system(String id) {
        for (Sys s : systems) if (s.id.equals(id)) return s;
        return null;
    }

    // ---- play stats (shared with the Linux image's menu) -----------------------------------------------------------

    void loadStats(File f) {
        stats.clear();
        try (BufferedReader in = new BufferedReader(new FileReader(f))) {
            for (String l; (l = in.readLine()) != null;) {
                String[] c = l.split("\t");
                if (c.length < 4) continue;
                try { stats.put(c[0], new long[] { Long.parseLong(c[1]), Long.parseLong(c[2]), Long.parseLong(c[3]) }); }
                catch (NumberFormatException ignored) { }
            }
        } catch (IOException ignored) { }
    }

    /**
     * A play recorded: plays + 1 and last = now at the start, seconds added when the launcher comes back. Rewrites the
     * file whole through a temporary (as the menu's writeAtomic), keeping the columns this doesn't know (achievements).
     * One writer at a time (a game's start and the previous one's play time can be recorded from two threads at once,
     * through the same temporary); a file that exists but cannot be read whole (the card going away) is left as it is
     * rather than rewritten with what was read of it. Negative seconds (a clock that went back) count as none.
     */
    static synchronized void record(File f, String key, int addPlays, long addSeconds, long now) {
        if (addSeconds < 0) addSeconds = 0;
        List<String> out = new ArrayList<>();
        boolean found = false;
        if (f.exists()) try (BufferedReader in = new BufferedReader(new FileReader(f))) {
            for (String l; (l = in.readLine()) != null;) {
                String[] c = l.split("\t", -1);
                if (c.length >= 4 && c[0].equals(key)) {
                    found = true;
                    try {
                        c[1] = Long.toString(Long.parseLong(c[1]) + addPlays);
                        c[2] = Long.toString(Long.parseLong(c[2]) + addSeconds);
                        if (addPlays > 0) c[3] = Long.toString(now);
                    } catch (NumberFormatException ignored) { }
                    l = String.join("\t", c);
                }
                out.add(l);
            }
        } catch (IOException e) { return; }
        if (!found) out.add(key + "\t" + addPlays + "\t" + addSeconds + "\t" + now);
        File tmp = new File(f.getPath() + ".tmp");
        try (FileOutputStream o = new FileOutputStream(tmp)) {
            for (String l : out) o.write((l + "\n").getBytes());
            o.getFD().sync();	// (on the card before the rename: a battery pulled after it never leaves an empty file)
        } catch (IOException e) { tmp.delete(); return; }
        if (!tmp.renameTo(f)) tmp.delete();
    }
}
