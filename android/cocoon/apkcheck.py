#!/usr/bin/env python3
"""Reads what the ROM depends on out of a Cocoon APK, with nothing but Python's standard library (the owner's build
machine has no aapt2 on PATH before the tree is built).

    apkcheck.py info  APK            package, versions, SDKs, ABIs, signer, permissions, HOME activities
    apkcheck.py check APK [options]  the same, and fails (exit 1) if the APK does not fit the ROM:
        --package NAME          the package name the ROM's xmls and overlays are written for
        --cert SHA256           the signing certificate the ROM trusts (CocoonSetup grants only to it)
        --privapp XML           the privapp-permissions xml: every privileged permission the APK asks for must be
                                in it, or a privileged app stops the boot (ro.control_privapp_permissions=enforce)
        --framework-manifest F  frameworks/base/core/res/AndroidManifest.xml, to know which permissions are
                                privileged (without it that check is skipped, with a warning)

Why each check matters is in README.md. Formats read here: Android binary XML (frameworks/base
libs/androidfw/include/androidfw/ResourceTypes.h: ResChunk_header, ResStringPool_header, ResXMLTree_attrExt,
Res_value) and the APK Signing Block (source.android.com/docs/security/features/apksigning/v2).
"""
import hashlib
import struct
import sys
import xml.etree.ElementTree as ET
import zipfile

ANDROID_NS = "http://schemas.android.com/apk/res/android"

# Attribute resource ids (frameworks/base core/res/res/values/public*.xml). Shrunk APKs may blank the attribute
# names in the string pool and keep only these ids, so names are taken from the ids first.
ATTR_IDS = {
    0x01010003: "name",
    0x0101001c: "priority",
    0x0101001d: "launchMode",
    0x0101000e: "enabled",
    0x01010010: "exported",
    0x0101020c: "minSdkVersion",
    0x01010270: "targetSdkVersion",
    0x01010271: "maxSdkVersion",
    0x0101021b: "versionCode",
    0x0101021c: "versionName",
}

# lineage-24.0 is Android 17 (API 37): a <uses-permission maxSdkVersion> below it is not requested there
DEVICE_SDK = 37

# ActivityInfo.launchMode values
LAUNCH_MODES = {0: "standard", 1: "singleTop", 2: "singleTask", 3: "singleInstance", 4: "singleInstancePerTask"}


class ApkError(Exception):
    pass


# --- binary XML ------------------------------------------------------------------------------------------------------

def _string_pool(buf, off):
    _t, hsize, _size, count, _styles, flags, strings_start, _styles_start = struct.unpack_from("<HHIIIIII", buf, off)
    utf8 = bool(flags & 0x100)
    offsets = struct.unpack_from("<%dI" % count, buf, off + hsize)
    base = off + strings_start
    out = []
    for o in offsets:
        p = base + o
        if utf8:
            n = buf[p]  # length in characters (1 or 2 bytes), then in bytes (1 or 2 bytes)
            p += 2 if n & 0x80 else 1
            n = buf[p]
            if n & 0x80:
                n = ((n & 0x7F) << 8) | buf[p + 1]
                p += 2
            else:
                p += 1
            out.append(buf[p:p + n].decode("utf-8", "replace"))
        else:
            n = struct.unpack_from("<H", buf, p)[0]
            p += 2
            if n & 0x8000:
                n = ((n & 0x7FFF) << 16) | struct.unpack_from("<H", buf, p)[0]
                p += 2
            out.append(buf[p:p + 2 * n].decode("utf-16-le", "replace"))
    return out


def _value(strings, raw, dtype, data):
    if dtype == 0x03:  # TYPE_STRING
        return strings[data] if data < len(strings) else ""
    if raw != 0xFFFFFFFF and raw < len(strings):
        return strings[raw]
    if dtype == 0x12:  # TYPE_INT_BOOLEAN
        return "true" if data else "false"
    if dtype in (0x10, 0x11):  # TYPE_INT_DEC, TYPE_INT_HEX
        return str(data if data < 0x80000000 else data - 0x100000000)
    if dtype == 0x01:  # TYPE_REFERENCE
        return "@%08X" % data
    return "0x%08X" % data


def parse_axml(buf):
    """Binary AndroidManifest.xml -> xml.etree Element (android: attributes keyed by their plain name)."""
    t, hsize, size = struct.unpack_from("<HHI", buf, 0)
    if t != 0x0003:
        raise ApkError("not a binary XML file")
    strings, resmap = [], []
    root, stack = None, []
    off = hsize
    while off < min(size, len(buf)):
        ct, chs, csize = struct.unpack_from("<HHI", buf, off)
        if csize < 8:
            raise ApkError("corrupt binary XML chunk at %d" % off)
        if ct == 0x0001:
            strings = _string_pool(buf, off)
        elif ct == 0x0180:
            resmap = list(struct.unpack_from("<%dI" % ((csize - chs) // 4), buf, off + chs))
        elif ct == 0x0102:  # RES_XML_START_ELEMENT_TYPE
            ns, name, astart, asize, acount = struct.unpack_from("<IIHHH", buf, off + chs)
            el = ET.Element(strings[name])
            p = off + chs + astart
            for _ in range(acount):
                ans, aname, araw, _vs, _r0, dtype, data = struct.unpack_from("<IIIHBBI", buf, p)
                p += asize
                key = ATTR_IDS.get(resmap[aname]) if aname < len(resmap) else None
                if key is None:
                    key = strings[aname] if aname < len(strings) else "attr%d" % aname
                    if not key:
                        key = "@%08X" % resmap[aname] if aname < len(resmap) else "attr%d" % aname
                if ans != 0xFFFFFFFF and strings[ans] != ANDROID_NS and key in ATTR_IDS.values():
                    key = strings[ans] + ":" + key
                el.set(key, _value(strings, araw, dtype, data))
            if stack:
                stack[-1].append(el)
            else:
                root = el
            stack.append(el)
        elif ct == 0x0103:  # RES_XML_END_ELEMENT_TYPE
            stack.pop()
        off += csize
    if root is None:
        raise ApkError("binary XML has no root element")
    return root


# --- APK Signature Scheme v2/v3 signer certificates ------------------------------------------------------------------

def _lp(buf, p):
    n = struct.unpack_from("<I", buf, p)[0]
    return buf[p + 4:p + 4 + n], p + 4 + n


def signer_certs(path):
    """SHA-256 of each signer's first certificate, from the v3 block if there is one, else v2; [] if neither.

    Reads only the zip's tail and the signing block (seeks): the APK itself (over 200 MB) is never read whole."""
    with open(path, "rb") as f:
        f.seek(0, 2)
        size = f.tell()
        tail_at = max(0, size - 65557)
        f.seek(tail_at)
        tail = f.read()
        eocd = tail.rfind(b"PK\x05\x06")
        if eocd < 0 or eocd + 20 > len(tail):
            raise ApkError("no zip end of central directory")
        cd_off = struct.unpack_from("<I", tail, eocd + 16)[0]
        if cd_off < 32 or cd_off > size:
            return []
        f.seek(cd_off - 24)
        footer = f.read(24)
        if footer[8:] != b"APK Sig Block 42":
            return []
        bsize = struct.unpack_from("<Q", footer, 0)[0]
        start = cd_off - bsize - 8
        if bsize < 24 or start < 0:
            raise ApkError("corrupt APK Signing Block")
        f.seek(start)
        data = f.read(bsize + 8)
    pairs, p, end = {}, 8, len(data) - 24
    while p < end:
        n = struct.unpack_from("<Q", data, p)[0]
        if n < 4:
            raise ApkError("corrupt APK Signing Block pair at %d" % p)
        pid = struct.unpack_from("<I", data, p + 8)[0]
        pairs[pid] = data[p + 12:p + 8 + n]
        p += 8 + n
    block = pairs.get(0xF05368C0) or pairs.get(0x7109871A)
    if block is None:
        return []
    signers, _ = _lp(block, 0)
    out, q = [], 0
    while q < len(signers):
        signer, q = _lp(signers, q)
        signed, _ = _lp(signer, 0)
        _digests, r = _lp(signed, 0)
        certs, _ = _lp(signed, r)
        cert, _ = _lp(certs, 0)
        out.append(hashlib.sha256(cert).hexdigest())
    return out


# --- what the ROM reads -----------------------------------------------------------------------------------------------

def inspect(path):
    with zipfile.ZipFile(path) as z:
        man = parse_axml(z.read("AndroidManifest.xml"))
        names = z.namelist()
    abis = sorted({n.split("/")[1] for n in names if n.startswith("lib/") and n.count("/") >= 2})
    sdk = man.find("uses-sdk")
    info = {
        "package": man.get("package"),
        "versionName": man.get("versionName"),
        "versionCode": man.get("versionCode"),
        "minSdk": sdk.get("minSdkVersion") if sdk is not None else None,
        "targetSdk": sdk.get("targetSdkVersion") if sdk is not None else None,
        "abis": abis,
        "certs": signer_certs(path),
        "permissions": [],
        "home": [],
        "secondary_home": [],
        "uses_libraries": [],
    }
    for up in man.iter("uses-permission"):
        if up.get("maxSdkVersion") and int(up.get("maxSdkVersion")) < DEVICE_SDK:
            continue  # not requested on the ROM's Android
        info["permissions"].append(up.get("name"))
    app = man.find("application")
    if app is not None:
        for ul in app.findall("uses-library"):
            info["uses_libraries"].append(ul.get("name"))
        for act in app.findall("activity") + app.findall("activity-alias"):
            if act.get("enabled") == "false":
                continue
            mode = int(act.get("launchMode", "0"), 0)
            for f in act.findall("intent-filter"):
                actions = {a.get("name") for a in f.findall("action")}
                cats = {c.get("name") for c in f.findall("category")}
                if "android.intent.action.MAIN" not in actions or "android.intent.category.DEFAULT" not in cats:
                    continue
                entry = (act.get("name"), LAUNCH_MODES.get(mode, str(mode)))
                if "android.intent.category.HOME" in cats:
                    info["home"].append(entry)
                if "android.intent.category.SECONDARY_HOME" in cats:
                    info["secondary_home"].append(entry)
    return info


def privapp_allowed(path, package):
    root = ET.parse(path).getroot()
    out = set()
    for pp in root.iter("privapp-permissions"):
        if pp.get("package") == package:
            out |= {p.get("name") for p in pp.iter("permission")}
            out |= {p.get("name") for p in pp.iter("deny-permission")}
    return out


def privileged_permissions(framework_manifest):
    root = ET.parse(framework_manifest).getroot()
    out = set()
    for p in root.iter("permission"):
        level = p.get("{%s}protectionLevel" % ANDROID_NS, "")
        if "privileged" in level.split("|"):
            out.add(p.get("{%s}name" % ANDROID_NS))
    return out


def check(info, package=None, cert=None, privapp=None, framework_manifest=None):
    """Returns (errors, warnings)."""
    errors, warnings = [], []
    if package and info["package"] != package:
        errors.append("package is %s, the ROM is written for %s" % (info["package"], package))
    if cert:
        if not info["certs"]:
            errors.append("no APK Signature Scheme v2/v3 signer found")
        elif cert.lower().replace(":", "").replace(" ", "") not in info["certs"]:
            errors.append("signed by %s, not by the trusted certificate %s" % (",".join(info["certs"]), cert))
    if not info["home"]:
        errors.append("no MAIN/HOME/DEFAULT activity: it cannot be the HOME")
    if not info["secondary_home"]:
        warnings.append("no SECONDARY_HOME activity: the bottom screen falls back to config_secondaryHomePackage")
    for name, mode in info["secondary_home"]:
        if mode in ("singleTask", "singleInstance"):
            errors.append("SECONDARY_HOME %s is %s: RootWindowContainer.canStartHomeOnDisplayArea refuses it on "
                          "secondary displays" % (name, mode))
    if "arm64-v8a" not in info["abis"] and info["abis"]:
        errors.append("no arm64-v8a native code (has %s)" % ",".join(info["abis"]))
    if privapp:
        allowed = privapp_allowed(privapp, info["package"])
        if framework_manifest:
            privileged = privileged_permissions(framework_manifest)  # (read once, not once per permission)
            missing = sorted(p for p in info["permissions"] if p in privileged and p not in allowed)
            for p in missing:
                errors.append("privileged permission %s is not in %s: the boot stops on it" % (p, privapp))
        else:
            warnings.append("no --framework-manifest: privileged permissions not checked against %s" % privapp)
        for p in sorted(allowed - set(info["permissions"])):
            warnings.append("%s allows %s, which the APK does not ask for" % (privapp, p))
    return errors, warnings


def _print_info(info):
    print("package     %s" % info["package"])
    print("version     %s (versionCode %s)" % (info["versionName"], info["versionCode"]))
    print("sdk         min %s, target %s" % (info["minSdk"], info["targetSdk"]))
    print("abis        %s" % (" ".join(info["abis"]) or "(no native code)"))
    print("signer      %s" % (" ".join(info["certs"]) or "(no v2/v3 signature)"))
    for name, mode in info["home"]:
        print("HOME        %s (%s)" % (name, mode))
    for name, mode in info["secondary_home"]:
        print("SEC. HOME   %s (%s)" % (name, mode))
    for lib in info["uses_libraries"]:
        print("uses-lib    %s" % lib)
    for p in info["permissions"]:
        print("permission  %s" % p)


def main(argv):
    if len(argv) < 3 or argv[1] not in ("info", "check"):
        sys.stderr.write(__doc__)
        return 2
    opts, args, i = {}, [], 2
    while i < len(argv):
        if argv[i].startswith("--"):
            key = argv[i][2:].replace("-", "_")
            if key not in ("package", "cert", "privapp", "framework_manifest") or i + 1 >= len(argv):
                sys.stderr.write("unknown option, or no value: %s\n\n%s" % (argv[i], __doc__))
                return 2
            opts[key] = argv[i + 1]
            i += 2
        else:
            args.append(argv[i])
            i += 1
    if len(args) != 1:
        sys.stderr.write(__doc__)
        return 2
    try:
        info = inspect(args[0])
    except (ApkError, zipfile.BadZipFile, KeyError, IndexError, ValueError, struct.error, OSError) as e:
        print("%s: cannot read: %s" % (args[0], e), file=sys.stderr)
        return 1
    _print_info(info)
    if argv[1] == "info":
        return 0
    try:
        errors, warnings = check(info, **opts)
    except (ET.ParseError, OSError) as e:
        print("cannot read the --privapp or --framework-manifest xml: %s" % e, file=sys.stderr)
        return 1
    for w in warnings:
        print("warning: " + w, file=sys.stderr)
    for e in errors:
        print("ERROR: " + e, file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
