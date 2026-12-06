/*
 * What BananaGameSetup does with each shipped APK, and which installed apps get all-files access. Plain Java (no
 * Android classes), so it is tested on a PC: tests/PlanTest.java.
 */
package org.bananaos.gamesetup;

import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;

public final class Plan {
    private Plan() {}

    /** What to do with one shipped APK. */
    public enum Action {
        /** not on the device, never installed by us before: install it */
        INSTALL,
        /** ours is newer than what is installed (an image update brought a newer pin): install over it */
        UPGRADE,
        /** installed at the same or a newer version (perhaps updated from its own channel): leave it */
        KEEP,
        /** installed by us once and since uninstalled by the owner: never again */
        OWNER_REMOVED,
        /** installed, but signed by someone else (an install would fail, or worse): leave it alone */
        FOREIGN_SIGNER,
    }

    /**
     * @param installedVersion the installed app's versionCode, or -1 when it isn't installed
     * @param shippedVersion   the shipped APK's versionCode
     * @param installedBefore  whether this package is in our record of what we installed
     * @param sameSigner       whether the installed app (if any) has the shipped APK's signer
     */
    public static Action decide(long installedVersion, long shippedVersion, boolean installedBefore,
            boolean sameSigner) {
        if (installedVersion < 0) {
            return installedBefore ? Action.OWNER_REMOVED : Action.INSTALL;
        }
        if (!sameSigner) {
            return Action.FOREIGN_SIGNER;
        }
        return installedVersion < shippedVersion ? Action.UPGRADE : Action.KEEP;
    }

    /**
     * The all-files access allowlist (/product/etc/banana/gaming/storage-allowlist.conf): one app a line,
     * "package sha256[,sha256...]", the SHA-256 of the app's signing certificate(s) in hex (colons allowed).
     * An app is granted only when it is signed by one of the listed certificates, so another app taking a listed
     * package name gets nothing. A line without a certificate is refused (and reported).
     */
    public static final class Allowlist {
        public final Map<String, Set<String>> certs = new HashMap<>();
        public final List<String> problems = new ArrayList<>();

        public static Allowlist parse(String text) {
            Allowlist a = new Allowlist();
            int n = 0;
            for (String raw : text.split("\n", -1)) {
                n++;
                String line = raw;
                int hash = line.indexOf('#');
                if (hash >= 0) line = line.substring(0, hash);
                line = line.trim();
                if (line.isEmpty()) continue;
                String[] parts = line.split("\\s+");
                if (parts.length != 2 || !validPackage(parts[0])) {
                    a.problems.add("line " + n + ": want \"package sha256[,sha256]\"");
                    continue;
                }
                Set<String> set = new HashSet<>();
                boolean ok = true;
                for (String c : parts[1].split(",")) {
                    String d = normalizeDigest(c);
                    if (d == null) {
                        ok = false;
                        break;
                    }
                    set.add(d);
                }
                if (!ok || set.isEmpty()) {
                    a.problems.add("line " + n + ": not a SHA-256: " + parts[1]);
                    continue;
                }
                a.certs.computeIfAbsent(parts[0], k -> new HashSet<>()).addAll(set);
            }
            return a;
        }

        /** whether an app with this package name and these signer digests may have all-files access */
        public boolean allows(String pkg, Set<String> signerDigests) {
            Set<String> want = certs.get(pkg);
            if (want == null || signerDigests == null) return false;
            for (String d : signerDigests) {
                String n = normalizeDigest(d);
                if (n != null && want.contains(n)) return true;
            }
            return false;
        }

        public Set<String> packages() {
            return Collections.unmodifiableSet(certs.keySet());
        }
    }

    static String normalizeDigest(String s) {
        String d = s.replace(":", "").trim().toLowerCase(Locale.ROOT);
        if (d.length() != 64) return null;
        for (int i = 0; i < d.length(); i++) {
            char c = d.charAt(i);
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return null;
        }
        return d;
    }

    public static boolean validPackage(String p) {
        if (p == null || p.isEmpty() || p.length() > 255 || !p.contains(".")) return false;
        for (String part : p.split("\\.", -1)) {
            if (part.isEmpty() || !Character.isLetter(part.charAt(0))) return false;
            for (int i = 0; i < part.length(); i++) {
                char c = part.charAt(i);
                if (!(Character.isLetterOrDigit(c) || c == '_') || c > 127) return false;
            }
        }
        return true;
    }

    /** the record of what we installed, kept as one comma-separated preference */
    public static Set<String> parseRecord(String s) {
        Set<String> out = new HashSet<>();
        if (s == null) return out;
        for (String p : s.split(",")) {
            if (validPackage(p.trim())) out.add(p.trim());
        }
        return out;
    }

    public static String formatRecord(Set<String> s) {
        List<String> l = new ArrayList<>(s);
        Collections.sort(l);
        return String.join(",", l);
    }
}
