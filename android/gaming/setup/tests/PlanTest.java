/*
 * Host test of BananaGameSetup's decisions (Plan.java): what happens to each shipped APK, and who gets all-files
 * access. Plain Java: run by tests/run-tests.sh.
 */
package org.bananaos.gamesetup;

import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.Collections;
import java.util.HashSet;
import java.util.Set;

public class PlanTest {
    private static int checks, fails;

    private static void check(boolean ok, String what) {
        checks++;
        if (!ok) {
            fails++;
            System.err.println("FAIL " + what);
        }
    }

    public static void main(String[] args) throws Exception {
        // not installed, never by us: install
        check(Plan.decide(-1, 10, false, true) == Plan.Action.INSTALL, "fresh install");
        // the owner uninstalled what we installed: never again
        check(Plan.decide(-1, 10, true, true) == Plan.Action.OWNER_REMOVED, "owner removed");
        // the owner updated it from its own channel (newer): keep, never downgrade
        check(Plan.decide(12, 10, true, true) == Plan.Action.KEEP, "newer installed");
        check(Plan.decide(10, 10, true, true) == Plan.Action.KEEP, "same installed");
        // an image update brings a newer pin: upgrade
        check(Plan.decide(9, 10, true, true) == Plan.Action.UPGRADE, "older installed");
        // someone else's build under the same name: hands off
        check(Plan.decide(9, 10, false, false) == Plan.Action.FOREIGN_SIGNER, "foreign signer");
        // a reboot half way: the ones done are KEEP, the rest INSTALL (the decision needs no other state)
        check(Plan.decide(10, 10, false, true) == Plan.Action.KEEP, "installed but not recorded (crash after install)");

        String d1 = "d7a5eab30902c9b2775af6fb4eac2d294a64634fb47dd1382bc3ac5bf669982e";
        String d2 = "f942d6bbcf5c46971fc8ac02c53bb9f7c10ede226834412e8dac38f07c997ff5";
        String d3 = "df91c9ce39d3f53c9bab5f2c1e0820e761800c93f1805305b87e87486d244d5a";
        Plan.Allowlist a = Plan.Allowlist.parse(
                "# comment\n"
                + "com.retroarch.aarch64 " + d1 + "  # trailing\n"
                + "\n"
                + "com.armsx2 " + d2.toUpperCase() + "," + d3 + "\n"
                + "com.colons " + "D7:A5:EA:B3:09:02:C9:B2:77:5A:F6:FB:4E:AC:2D:29:4A:64:63:4F:B4:7D:D1:38:2B:C3:AC:5B:F6:69:98:2E\n"
                + "com.nocert\n"
                + "com.badcert 1234\n"
                + "not_a_package " + d1 + "\n");
        check(a.packages().size() == 3, "three good lines: " + a.packages());
        check(a.problems.size() == 3, "three bad lines: " + a.problems);
        check(a.allows("com.retroarch.aarch64", Collections.singleton(d1)), "listed and signed");
        check(!a.allows("com.retroarch.aarch64", Collections.singleton(d2)), "listed, other signer");
        check(!a.allows("com.unlisted", Collections.singleton(d1)), "unlisted");
        check(a.allows("com.armsx2", Collections.singleton(d3)), "either of two certificates");
        check(a.allows("com.colons", Collections.singleton(d1)), "colon form");
        check(!a.allows("com.retroarch.aarch64", null), "no signers");
        check(!a.allows("com.retroarch.aarch64", new HashSet<>()), "empty signers");

        check(Plan.validPackage("rip.moth.cocoonshell"), "package ok");
        check(!Plan.validPackage("nodot"), "no dot");
        check(!Plan.validPackage("a..b"), "empty part");
        check(!Plan.validPackage("1a.b"), "digit first");
        check(!Plan.validPackage("a.b;rm"), "bad char");

        Set<String> rec = Plan.parseRecord("b.b,a.a,,bad");
        check(rec.size() == 2 && rec.contains("a.a"), "record parse");
        check(Plan.formatRecord(rec).equals("a.a,b.b"), "record format");

        // the shipped allowlist parses cleanly
        if (args.length > 0) {
            String text = new String(Files.readAllBytes(Paths.get(args[0])), StandardCharsets.UTF_8);
            Plan.Allowlist shipped = Plan.Allowlist.parse(text);
            check(shipped.problems.isEmpty(), "shipped allowlist: " + shipped.problems);
            check(shipped.packages().size() >= 12, "shipped allowlist size " + shipped.packages().size());
            check(shipped.allows("com.retroarch.aarch64", Collections.singleton(d1)), "shipped RetroArch");
        }

        System.out.println("BananaGameSetup Plan: " + checks + " checks, " + fails + " failed");
        System.exit(fails == 0 ? 0 : 1);
    }
}
