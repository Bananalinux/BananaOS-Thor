package org.hypnos.launcher;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileReader;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.Reader;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * The launch table: how a game of each system starts on Android (android/system/launch.conf, whose header documents
 * the keys). A Java port of ui/src/android_launch.cpp (the native menu's reader), same rules:
 *   layers, each replacing a whole [section]: the APK's copy, /vendor/etc/hypnos/launch.conf,
 *   /system_ext/etc/hypnos/launch.conf, then banana/launch.conf on the card;
 *   [<id>.<variant>] for settings.conf's launch.<id> = <variant>; package = none hides the system;
 *   placeholders %ROM% %CORE% %ROMTEXT% %ROMKEY:<k>% (and %ROMURI%, filled in by Games).
 * Plain Java (no Android classes), so it is tested on a PC: tests/java.
 */
final class LaunchTable {
    static final class Entry {
        String system, file, pkg = "", activity = "", action = "android.intent.action.VIEW", data = "none", mime = "", core = "";
        final List<String> flags = new ArrayList<>();
        final List<String[]> extras = new ArrayList<>();

        /** banana:<page>: one of the launcher's own pages; "" for an app */
        String page() { return pkg.startsWith("banana:") ? pkg.substring(7) : ""; }
    }

    final Map<String, Entry> entries = new HashMap<>();
    final List<String> warnings = new ArrayList<>();

    boolean load(File f) {
        try (Reader r = new FileReader(f)) { load(r, f.getPath()); return true; } catch (IOException e) { return false; }
    }

    boolean load(InputStream in, String name) {
        try (Reader r = new InputStreamReader(in)) { load(r, name); return true; } catch (IOException e) { return false; }
    }

    private void load(Reader reader, String path) throws IOException {
        Map<String, Entry> got = new HashMap<>();
        List<String> order = new ArrayList<>();
        Entry cur = null;
        int n = 0;
        BufferedReader in = new BufferedReader(reader);
        for (String line; (line = in.readLine()) != null;) {
            n++;
            String l = line.trim();
            if (l.isEmpty() || l.charAt(0) == '#' || l.charAt(0) == ';') continue;
            if (l.charAt(0) == '[') {
                int e = l.indexOf(']');
                String id = e < 0 ? "" : l.substring(1, e).trim();
                if (id.isEmpty()) { warnings.add(path + ":" + n + ": a section with no name"); cur = null; continue; }
                cur = new Entry();
                cur.system = id;
                cur.file = path;
                if (!got.containsKey(id)) order.add(id);
                got.put(id, cur);
                continue;
            }
            int eq = l.indexOf('=');
            if (eq < 0) { warnings.add(path + ":" + n + ": no '=' in \"" + l + "\""); continue; }
            if (cur == null) { warnings.add(path + ":" + n + ": a key before any [system]"); continue; }
            String k = l.substring(0, eq).trim(), v = l.substring(eq + 1).trim();
            switch (k) {
                case "package": cur.pkg = v; break;
                case "activity": cur.activity = v; break;
                case "action": cur.action = v.isEmpty() ? "android.intent.action.VIEW" : v; break;
                case "data":
                    if (v.isEmpty() || v.equals("none") || v.equals("file") || v.equals("content")) cur.data = v.isEmpty() ? "none" : v;
                    else if (v.indexOf(':') > 0) cur.data = v;
                    else warnings.add(path + ":" + n + ": data is none, file, content or a URI, not \"" + v + "\"");
                    break;
                case "mime": cur.mime = v; break;
                case "core": cur.core = v; break;
                case "flags":
                    cur.flags.clear();
                    for (String w : v.split("\\s+")) if (!w.isEmpty()) cur.flags.add(w);
                    break;
                default:
                    if (k.startsWith("extra.") && k.length() > 6) cur.extras.add(new String[] { k.substring(6), v });
                    else warnings.add(path + ":" + n + ": unknown key \"" + k + "\"");
            }
        }
        for (String id : order) {
            Entry e = got.get(id);
            if (e.pkg.isEmpty()) { warnings.add(path + ": [" + id + "] has no package: left out"); continue; }
            entries.put(id, e);
        }
    }

    /** the system's entry (its variant's if there is one), or null: none, or package = none */
    Entry find(String system, String variant) {
        Entry e = variant == null || variant.isEmpty() ? null : entries.get(system + "." + variant);
        if (e == null) e = entries.get(system);
        return e == null || e.pkg.equals("none") ? null : e;
    }

    /**
     * The ways a system can start: "" (its own [system] entry) and each [system.variant]'s variant, sorted, with
     * their packages: what a game's page offers as Emulator (those installed). package = none is left out.
     */
    List<String[]> variants(String system) {
        List<String[]> out = new ArrayList<>();
        Entry base = entries.get(system);
        if (base != null && !base.pkg.equals("none")) out.add(new String[] { "", base.pkg });
        List<String> keys = new ArrayList<>();
        for (String k : entries.keySet()) if (k.startsWith(system + ".") && k.length() > system.length() + 1) keys.add(k);
        java.util.Collections.sort(keys);
        for (String k : keys) {
            Entry e = entries.get(k);
            if (!e.pkg.equals("none")) out.add(new String[] { k.substring(system.length() + 1), e.pkg });
        }
        return out;
    }

    boolean hidden(String system) {
        Entry e = entries.get(system);
        return e != null && e.pkg.equals("none");
    }

    /** the core: the card's choice, else the table's, else the word after a RetroArch runner in systems.conf's run */
    static String coreOf(String run, String chosen, String table) {
        if (chosen != null && !chosen.isEmpty()) return chosen;
        if (table != null && !table.isEmpty()) return table;
        String[] w = run == null ? new String[0] : run.trim().split("\\s+");
        for (int i = 0; i + 1 < w.length; i++) {
            String base = w[i].substring(w[i].lastIndexOf('/') + 1);
            if ((base.equals("run-retroarch") || base.equals("run-bananafront") || base.equals("run-ps1"))
                    && w[i + 1].indexOf('%') < 0 && !w[i + 1].startsWith("-"))
                return w[i + 1];
        }
        return "";
    }

    static String expand(String v, String rom, String core) {
        StringBuilder r = new StringBuilder();
        for (int i = 0; i < v.length();) {
            if (v.startsWith("%ROM%", i)) { r.append(rom); i += 5; }
            else if (v.startsWith("%CORE%", i)) { r.append(core); i += 6; }
            else if (v.startsWith("%ROMTEXT%", i)) { r.append(romText(rom)); i += 9; }
            else if (v.startsWith("%ROMKEY:", i) && v.indexOf('%', i + 8) >= 0) {
                int e = v.indexOf('%', i + 8);
                r.append(romKey(rom, v.substring(i + 8, e)));
                i = e + 1;
            } else r.append(v.charAt(i++));
        }
        return r.toString();
    }

    /**
     * the first ROM_TEXT_MAX characters of a ROM file named by a %ROMTEXT% or %ROMKEY% entry, which is a few short
     * lines. The read is bounded because it happens on the main thread as the game starts: a big file given that
     * extension (a binary with no line ends) would otherwise be read whole into one line, until the launcher ran out of
     * memory.
     */
    static final int ROM_TEXT_MAX = 64 * 1024;

    private static BufferedReader romHead(String rom) throws IOException {
        char[] buf = new char[ROM_TEXT_MAX];
        int n = 0;
        try (Reader in = new FileReader(rom)) {
            for (int r; n < buf.length && (r = in.read(buf, n, buf.length - n)) > 0; ) n += r;
        }
        return new BufferedReader(new java.io.CharArrayReader(buf, 0, n));
    }

    /** the ROM file's first non-empty line, trimmed (a Vita game's title id, a ScummVM game's id) */
    static String romText(String rom) {
        try (BufferedReader in = romHead(rom)) {
            for (String l; (l = in.readLine()) != null;) if (!l.trim().isEmpty()) return l.trim();
        } catch (IOException ignored) { }
        return "";
    }

    /** "k = v" in the ROM file (a PC game's .pc: steam = 1145360) */
    static String romKey(String rom, String key) {
        try (BufferedReader in = romHead(rom)) {
            for (String l; (l = in.readLine()) != null;) {
                int eq = l.indexOf('=');
                if (eq >= 0 && l.substring(0, eq).trim().equals(key)) return l.substring(eq + 1).trim();
            }
        } catch (IOException ignored) { }
        return "";
    }
}
