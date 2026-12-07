#!/usr/bin/env python3
"""Host tests for android/cocoon/apkcheck.py and the xmls beside it.

    python3 -I android/cocoon/tests/test_apkcheck.py
    COCOON_APK=/path/cocoon-312.apk FRAMEWORK_MANIFEST=/path/frameworks/base/core/res/AndroidManifest.xml \
        python3 -I android/cocoon/tests/test_apkcheck.py     also the checks against the real APK

The synthetic tests build a binary AndroidManifest.xml and a v2-signed-looking APK by hand, so they run anywhere.
"""
import hashlib
import io
import os
import struct
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
COCOON = os.path.dirname(HERE)
sys.path.insert(0, COCOON)
import apkcheck  # noqa: E402

ANDROID_NS = "http://schemas.android.com/apk/res/android"
PINNED_CERT = "5936c7368e9f17b8087dad9b3678524a4e51b90187097b4b9dc86f4407b8e218"
PRIVAPP = os.path.join(COCOON, "permissions", "privapp-permissions-rip.moth.cocoonshell.xml")


# --- a tiny binary XML writer (the inverse of apkcheck.parse_axml) ---------------------------------------------------

class AxmlWriter:
    def __init__(self):
        self.strings = []
        self.resids = []  # resource ids of the first len(resids) strings (attribute names)
        self.body = b""

    def s(self, text):
        if text not in self.strings:
            self.strings.append(text)
        return self.strings.index(text)

    def attr_name(self, name, resid):
        # attribute names with resource ids must come first in the pool; callers declare them before anything else
        # always a new pool entry: shrunk APKs blank several names, each still its own entry
        self.strings.append(name)
        i = len(self.strings) - 1
        while len(self.resids) <= i:
            self.resids.append(0)
        self.resids[i] = resid
        return i

    def start(self, tag, attrs):
        """attrs: list of (ns or None, name index, value) where value is str or int or bool"""
        out = b""
        for ns, name, value in attrs:
            nsi = self.s(ns) if ns else 0xFFFFFFFF
            if isinstance(value, bool):
                out += struct.pack("<IIIHBBI", nsi, name, 0xFFFFFFFF, 8, 0, 0x12, 0xFFFFFFFF if value else 0)
            elif isinstance(value, int):
                out += struct.pack("<IIIHBBI", nsi, name, 0xFFFFFFFF, 8, 0, 0x10, value)
            else:
                si = self.s(value)
                out += struct.pack("<IIIHBBI", nsi, name, si, 8, 0, 0x03, si)
        ext = struct.pack("<IIHHHHHH", 0xFFFFFFFF, self.s(tag), 20, 20, len(attrs), 0, 0, 0)
        chunk = ext + out
        self.body += struct.pack("<HHIII", 0x0102, 16, 16 + len(chunk), 1, 0xFFFFFFFF) + chunk

    def end(self, tag):
        ext = struct.pack("<II", 0xFFFFFFFF, self.s(tag))
        self.body += struct.pack("<HHIII", 0x0103, 16, 16 + len(ext), 1, 0xFFFFFFFF) + ext

    def build(self):
        enc = []
        for t in self.strings:  # UTF-16 pool
            enc.append(struct.pack("<H", len(t)) + t.encode("utf-16-le") + b"\0\0")
        offs, o = [], 0
        for e in enc:
            offs.append(o)
            o += len(e)
        data = b"".join(enc)
        data += b"\0" * (-len(data) % 4)
        hdr = 28
        pool = struct.pack("<HHIIIIII", 0x0001, hdr, hdr + 4 * len(offs) + len(data), len(offs), 0, 0,
                           hdr + 4 * len(offs), 0) + struct.pack("<%dI" % len(offs), *offs) + data
        resmap = struct.pack("<HHI", 0x0180, 8, 8 + 4 * len(self.resids)) + struct.pack(
            "<%dI" % len(self.resids), *self.resids)
        content = pool + resmap + self.body
        return struct.pack("<HHI", 0x0003, 8, 8 + len(content)) + content


def manifest(package="rip.moth.cocoonshell", secondary_mode=1, home=True, perms=(), max_sdk=None):
    w = AxmlWriter()
    name = w.attr_name("", 0x01010003)          # shrunk APKs: blank names, ids only
    launch = w.attr_name("", 0x0101001d)
    minsdk = w.attr_name("minSdkVersion", 0x0101020c)
    target = w.attr_name("targetSdkVersion", 0x01010270)
    maxsdk = w.attr_name("maxSdkVersion", 0x01010271)
    pkg = w.s("package")
    w.start("manifest", [(None, pkg, package)])
    w.start("uses-sdk", [(ANDROID_NS, minsdk, 24), (ANDROID_NS, target, 36)])
    w.end("uses-sdk")
    for p in perms:
        w.start("uses-permission", [(ANDROID_NS, name, p)])
        w.end("uses-permission")
    if max_sdk:
        w.start("uses-permission", [(ANDROID_NS, name, "android.permission.OLD"), (ANDROID_NS, maxsdk, max_sdk)])
        w.end("uses-permission")
    w.start("application", [])
    if home:
        w.start("activity", [(ANDROID_NS, name, "x.Main"), (ANDROID_NS, launch, 2)])
        w.start("intent-filter", [])
        for tag, value in (("action", "android.intent.action.MAIN"), ("category", "android.intent.category.HOME"),
                           ("category", "android.intent.category.DEFAULT")):
            w.start(tag, [(ANDROID_NS, name, value)])
            w.end(tag)
        w.end("intent-filter")
        w.end("activity")
    w.start("activity", [(ANDROID_NS, name, "x.Second"), (ANDROID_NS, launch, secondary_mode)])
    w.start("intent-filter", [])
    for tag, value in (("action", "android.intent.action.MAIN"),
                       ("category", "android.intent.category.SECONDARY_HOME"),
                       ("category", "android.intent.category.DEFAULT")):
        w.start(tag, [(ANDROID_NS, name, value)])
        w.end(tag)
    w.end("intent-filter")
    w.end("activity")
    w.end("application")
    w.end("manifest")
    return w.build()


def lp(b):
    return struct.pack("<I", len(b)) + b


V2, V3 = 0x7109871A, 0xF05368C0


def signing_pair(block_id, cert):
    signed = lp(b"") + lp(lp(cert)) + lp(b"")          # digests, certificates, attributes
    signer = lp(signed) + lp(b"") + lp(b"")             # signed data, signatures, public key
    value = lp(lp(signer))
    return struct.pack("<QI", 4 + len(value), block_id) + value


def make_apk(path, axml, cert=b"fake certificate DER", abis=("arm64-v8a",), pairs=None, padding=0):
    """pairs: [(block id, certificate)] for the signing block (default: v2 with cert); [] for no block at all.
    padding: bytes of a stored entry before the manifest (an APK bigger than the zip tail apkcheck reads)."""
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as z:
        if padding:
            z.writestr(zipfile.ZipInfo("assets/pad.bin"), os.urandom(padding))
        z.writestr("AndroidManifest.xml", axml)
        for abi in abis:
            z.writestr("lib/%s/libx.so" % abi, b"\0")
    data = buf.getvalue()
    if pairs is None:
        pairs = [(V2, cert)]
    if not pairs:
        with open(path, "wb") as f:
            f.write(data)
        return None
    # insert an APK Signing Block before the central directory and fix the EOCD's offset
    eocd = data.rfind(b"PK\x05\x06")
    cd_off = struct.unpack_from("<I", data, eocd + 16)[0]
    pair = b"".join(signing_pair(i, c) for i, c in pairs)
    size = len(pair) + 8 + 16
    block = struct.pack("<Q", size) + pair + struct.pack("<Q", size) + b"APK Sig Block 42"
    out = data[:cd_off] + block + data[cd_off:eocd + 16] + struct.pack("<I", cd_off + len(block)) + data[eocd + 20:]
    with open(path, "wb") as f:
        f.write(out)
    return hashlib.sha256(pairs[0][1]).hexdigest()


FRAMEWORK = """<manifest xmlns:android="%s">
<permission android:name="android.permission.PACKAGE_USAGE_STATS" android:protectionLevel="signature|privileged|appop" />
<permission android:name="android.permission.BIND_APPWIDGET" android:protectionLevel="signature|privileged" />
<permission android:name="android.permission.SYSTEM_ALERT_WINDOW" android:protectionLevel="signature|appop" />
</manifest>""" % ANDROID_NS


class Synthetic(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.fw = os.path.join(self.tmp.name, "fw.xml")
        with open(self.fw, "w") as f:
            f.write(FRAMEWORK)

    def tearDown(self):
        self.tmp.cleanup()

    def apk(self, **kw):
        cert = kw.pop("cert", b"fake certificate DER")
        abis = kw.pop("abis", ("arm64-v8a",))
        p = os.path.join(self.tmp.name, "a.apk")
        digest = make_apk(p, manifest(**kw), cert=cert, abis=abis)
        return p, digest

    def test_reads_what_the_rom_needs(self):
        p, digest = self.apk(perms=["android.permission.BIND_APPWIDGET"], max_sdk=32)
        info = apkcheck.inspect(p)
        self.assertEqual(info["package"], "rip.moth.cocoonshell")
        self.assertEqual((info["minSdk"], info["targetSdk"]), ("24", "36"))
        self.assertEqual(info["home"], [("x.Main", "singleTask")])
        self.assertEqual(info["secondary_home"], [("x.Second", "singleTop")])
        self.assertEqual(info["certs"], [digest])
        self.assertEqual(info["abis"], ["arm64-v8a"])
        # maxSdkVersion 32 < Android 17: not requested there
        self.assertEqual(info["permissions"], ["android.permission.BIND_APPWIDGET"])

    def test_fits(self):
        p, digest = self.apk(perms=["android.permission.BIND_APPWIDGET", "android.permission.PACKAGE_USAGE_STATS",
                                    "android.permission.SYSTEM_ALERT_WINDOW"])
        errors, _ = apkcheck.check(apkcheck.inspect(p), package="rip.moth.cocoonshell", cert=digest,
                                   privapp=PRIVAPP, framework_manifest=self.fw)
        self.assertEqual(errors, [])

    def test_privileged_permission_missing_from_privapp_stops(self):
        p, _ = self.apk(perms=["android.permission.BIND_APPWIDGET"])
        empty = os.path.join(self.tmp.name, "empty.xml")
        with open(empty, "w") as f:
            f.write("<permissions/>")
        errors, _ = apkcheck.check(apkcheck.inspect(p), privapp=empty, framework_manifest=self.fw)
        self.assertTrue(any("BIND_APPWIDGET" in e for e in errors), errors)

    def test_wrong_signer_package_and_abi(self):
        p, _ = self.apk(package="evil.cocoon", abis=("x86_64",))
        errors, _ = apkcheck.check(apkcheck.inspect(p), package="rip.moth.cocoonshell", cert=PINNED_CERT)
        self.assertEqual(len(errors), 3, errors)

    def test_secondary_home_single_task_refused(self):
        p, _ = self.apk(secondary_mode=2)
        errors, _ = apkcheck.check(apkcheck.inspect(p))
        self.assertTrue(any("SECONDARY_HOME" in e for e in errors), errors)

    def test_no_home(self):
        p, _ = self.apk(home=False)
        errors, _ = apkcheck.check(apkcheck.inspect(p))
        self.assertTrue(any("HOME" in e for e in errors), errors)


    def test_v3_signer_before_v2(self):
        p = os.path.join(self.tmp.name, "v3.apk")
        make_apk(p, manifest(), pairs=[(V2, b"old v2 cert"), (V3, b"rotated v3 cert")])
        self.assertEqual(apkcheck.signer_certs(p), [hashlib.sha256(b"rotated v3 cert").hexdigest()])

    def test_unsigned_apk_has_no_signer(self):
        p = os.path.join(self.tmp.name, "unsigned.apk")
        make_apk(p, manifest(), pairs=[])
        self.assertEqual(apkcheck.signer_certs(p), [])
        errors, _ = apkcheck.check(apkcheck.inspect(p), cert=PINNED_CERT)
        self.assertTrue(any("no APK Signature Scheme" in e for e in errors), errors)

    def test_big_apk_read_by_its_tail(self):
        # (the manifest and the signing block far from the start: the signer is still found)
        p = os.path.join(self.tmp.name, "big.apk")
        digest = make_apk(p, manifest(), padding=300_000)
        self.assertGreater(os.path.getsize(p), 300_000)
        self.assertEqual(apkcheck.signer_certs(p), [digest])

    def test_cli_bad_input_is_an_error_not_a_traceback(self):
        bad = os.path.join(self.tmp.name, "bad.apk")
        with open(bad, "wb") as f:
            f.write(b"not a zip at all")
        err = io.StringIO()
        old, sys.stderr = sys.stderr, err
        try:
            self.assertEqual(apkcheck.main(["apkcheck.py", "check", bad]), 1)
            self.assertEqual(apkcheck.main(["apkcheck.py", "check", bad, "--cert"]), 2)
            self.assertEqual(apkcheck.main(["apkcheck.py", "check", bad, "--certificate", "x"]), 2)
            self.assertEqual(apkcheck.main(["apkcheck.py", "check"]), 2)
            self.assertEqual(apkcheck.main(["apkcheck.py", "info", os.path.join(self.tmp.name, "missing.apk")]), 1)
        finally:
            sys.stderr = old
        self.assertIn("cannot read", err.getvalue())

    def test_cli_bad_xml_is_an_error_not_a_traceback(self):
        p, _ = self.apk()
        broken = os.path.join(self.tmp.name, "broken.xml")
        with open(broken, "w") as f:
            f.write("<permissions>")
        err, out = io.StringIO(), io.StringIO()
        old, sys.stderr = sys.stderr, err
        old_out, sys.stdout = sys.stdout, out
        try:
            self.assertEqual(apkcheck.main(["apkcheck.py", "check", p, "--privapp", broken,
                                            "--framework-manifest", self.fw]), 1)
            self.assertEqual(apkcheck.main(["apkcheck.py", "check", p, "--privapp", PRIVAPP,
                                            "--framework-manifest", os.path.join(self.tmp.name, "none.xml")]), 1)
        finally:
            sys.stderr, sys.stdout = old, old_out
        self.assertIn("cannot read the --privapp or --framework-manifest xml", err.getvalue())


class Xmls(unittest.TestCase):
    def test_xmls_parse_and_name_cocoon(self):
        for rel in ("permissions/privapp-permissions-rip.moth.cocoonshell.xml",
                    "permissions/default-permissions-rip.moth.cocoonshell.xml"):
            root = ET.parse(os.path.join(COCOON, rel)).getroot()
            pkgs = {e.get("package") for e in root if e.get("package")}
            self.assertEqual(pkgs, {"rip.moth.cocoonshell"}, rel)

    def test_overlay_points_the_bottom_screen_at_cocoon(self):
        root = ET.parse(os.path.join(COCOON, "overlay/CocoonFrameworks/res/values/config.xml")).getroot()
        vals = {e.get("name"): e.text for e in root}
        self.assertEqual(vals["config_secondaryHomePackage"], "rip.moth.cocoonshell")
        self.assertEqual(vals["config_useSystemProvidedLauncherForSecondary"], "true")
        # never empty: SystemUI's LauncherProxyService unflattens it and dereferences the result
        self.assertNotIn("config_recentsComponentName", vals)

    def test_navbar_has_no_dead_recents_button(self):
        root = ET.parse(os.path.join(COCOON, "..", "navkeys", "overlay/SystemUI/res/values/config.xml")).getroot()
        vals = {e.get("name"): e.text for e in root}
        self.assertNotIn("recent", vals["config_navBarLayout"])
        self.assertIn("home", vals["config_navBarLayout"])
        self.assertIn("back", vals["config_navBarLayout"])

    def test_fetch_pins_match_tests(self):
        with open(os.path.join(COCOON, "fetch.sh")) as f:
            text = f.read()
        self.assertIn(PINNED_CERT, text)
        self.assertIn("dc2d5fb822d66b18204a967feb7ebbec60e5d35070833438ebb9a9f76f48bd18", text)

    def test_setup_trusts_the_same_certificate(self):
        with open(os.path.join(COCOON, "setup/src/org/hypnos/cocoonsetup/Grants.java")) as f:
            self.assertIn(PINNED_CERT, f.read())


@unittest.skipUnless(os.environ.get("COCOON_APK"), "COCOON_APK not set")
class RealApk(unittest.TestCase):
    def test_pinned_release_fits(self):
        info = apkcheck.inspect(os.environ["COCOON_APK"])
        self.assertEqual(info["package"], "rip.moth.cocoonshell")
        self.assertEqual(info["certs"], [PINNED_CERT])
        self.assertIn(("rip.moth.cocoonshell.ExternalDisplayActivity", "singleTop"), info["secondary_home"])
        fw = os.environ.get("FRAMEWORK_MANIFEST")
        errors, _ = apkcheck.check(info, package="rip.moth.cocoonshell", cert=PINNED_CERT, privapp=PRIVAPP,
                                   framework_manifest=fw)
        self.assertEqual(errors, [])


if __name__ == "__main__":
    unittest.main()
