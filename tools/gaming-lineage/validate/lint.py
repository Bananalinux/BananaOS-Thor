#!/usr/bin/env python3
"""The validator's checks other than SELinux (sepolicy_check.py). One check per sub-command:

  bp        Android.bp: Blueprint's parser (bpcheck), bpfmt formatting, module types Soong registers, duplicate
            module names, files a module names exist, defaults/required/overrides resolve
  mk        Android.mk and product makefiles: conditionals and define blocks balance, continuations, every
            include/inherit-product of vendor/hypnos exists, PRODUCT_PACKAGES resolve, Android.mk module blocks
  props     system properties: syntax; one property set twice with different values in the same partition (the
            build's post_process_props.py fails on that, build/make/tools/post_process_props.py) between our
            makefiles and what the product inherits from LineageOS, AOSP and the device trees, or between two of
            our own; PRODUCT_DEXPREOPT_SPEED_APPS duplicates
  overlays  resource overlays: manifests and values parse, every overlaid resource exists with the same type in
            the target package's lineage-24.0 sources
  initrc    init .rc files: section and command keywords and their argument counts against lineage-24.0's
            system/core/init, service options, users, groups and capabilities, duplicate services
  xml       every XML file parses; privapp-permissions name permissions the platform declares as privileged
  scripts   shell scripts parse (sh -n / bash -n), Python compiles
  names     forbidden names in tracked files
"""
import glob
import json
import os
import py_compile
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mk  # noqa: E402
from common import (done, error, files_named, is_ignored, rel, repo_root, tracked_files, upstream,  # noqa: E402
                    warn)

HERE = os.path.dirname(os.path.abspath(__file__))
ANDROID_NS = "{http://schemas.android.com/apk/res/android}"


# ------------------------------------------------------------------------------------------------- shared indexes
_bp_cache = None


def bp_modules():
    """Every module in the repository's Android.bp files, from bpcheck's JSON (errors reported by the bp check)."""
    global _bp_cache
    if _bp_cache is None:
        files = soong_visible("Android.bp")
        _bp_cache = []
        if files:
            r = subprocess.run([os.path.join(os.environ["GL_CACHE"], "bin", "bpcheck")] + files,
                               capture_output=True, text=True)
            for line in r.stdout.splitlines():
                try:
                    _bp_cache.append(json.loads(line))
                except ValueError:
                    pass
    return _bp_cache


def find_ignored(path):
    """Soong's finder skips a directory holding a .find-ignore file, and everything below it
    (build/soong/finder: "Android.bp files in directories with .find-ignore are not read")."""
    root = repo_root()
    d = os.path.dirname(path)
    while len(d) >= len(root):
        if os.path.exists(os.path.join(d, ".find-ignore")):
            return True
        if d == root:
            break
        d = os.path.dirname(d)
    return False


def soong_visible(basename):
    """Every file with this name in the WHOLE repository that the build would read. The repository is synced to
    vendor/hypnos, so Soong parses each Android.bp in it (also outside android/), and one that does not parse
    stops the build."""
    root = repo_root()
    try:
        out = subprocess.run(["git", "-C", root, "ls-files", "-co", "--exclude-standard"],
                             check=True, capture_output=True, text=True).stdout.splitlines()
        files = [os.path.join(root, f) for f in out if os.path.basename(f) == basename]
    except (subprocess.CalledProcessError, FileNotFoundError):
        files = []
        for d, dirs, names in os.walk(root):
            dirs[:] = [x for x in dirs if x != ".git"]
            files += [os.path.join(d, n) for n in names if n == basename]
    return sorted(f for f in files if os.path.isfile(f) and not find_ignored(f))


def mk_modules():
    names = {}
    for f in soong_visible("Android.mk"):
        if "/validate/tests/" in f:
            continue
        assigns, _ = mk.parse(f)
        for a in assigns:
            if a.var == "LOCAL_MODULE":
                names[a.value] = (f, a.line)
    return names


def local_names():
    names = {}
    for m in bp_modules():
        if m.get("kind") == "module":
            n = m["props"].get("name")
            if isinstance(n, str):
                names.setdefault(n, (m["file"], m["line"]))
    for n, loc in mk_modules().items():
        names.setdefault(n, loc)
    return names


_up_names = None


def upstream_names():
    """Module names defined in the upstream trees in the cache (sparse: a hint, not the whole tree) plus
    known-modules.txt."""
    global _up_names
    if _up_names is None:
        _up_names = set()
        src = os.path.join(os.environ["GL_CACHE"], "src")
        for f in glob.glob(os.path.join(src, "**", "Android.bp"), recursive=True):
            _up_names |= set(re.findall(r'^\s*name\s*:\s*"([^"]+)"', open(f, errors="replace").read(), re.M))
        for f in glob.glob(os.path.join(src, "**", "Android.mk"), recursive=True):
            _up_names |= set(re.findall(r"^\s*LOCAL_MODULE\s*:?=\s*(\S+)", open(f, errors="replace").read(), re.M))
        kf = os.path.join(HERE, "known-modules.txt")
        for line in open(kf):
            w = line.split("#", 1)[0].split()
            _up_names |= set(w)
    return _up_names


OURS = re.compile(r"^(hypnos|Hypnos|thor|Thor|cocoon|Cocoon|gaming|Gaming)")


# ------------------------------------------------------------------------------------------------------------- bp
def soong_module_types():
    types = set()
    for tree in ("soong", "blueprint", "vendor_lineage"):
        for f in glob.glob(upstream(tree, "**", "*.go"), recursive=True):
            if f.endswith("_test.go"):
                continue
            types |= set(re.findall(r'Register(?:Singleton)?ModuleType\(\s*"([a-z0-9_]+)"',
                                    open(f, errors="replace").read()))
    return types


FILE_PROPS = ("srcs", "src", "apk", "manifest", "resource_dirs", "init_rc", "vintf_fragments", "asset_dirs",
              "additional_manifests", "local_include_dirs", "export_include_dirs", "privapp_allowlist",
              "data", "jni_libs_src", "java_resource_dirs", "aidl_includes")
REF_PROPS = ("defaults", "required", "overrides", "static_libs", "shared_libs", "header_libs", "libs",
             "host_required", "target_required", "jni_libs", "deps")


def check_bp():
    C = "bp"
    binp = os.path.join(os.environ["GL_CACHE"], "bin", "bpcheck")
    if not os.access(binp, os.X_OK):
        error(C, "-", 0, "bpcheck not built (run build-tools.sh)")
        return
    # the validator's deliberately broken fixtures must stay invisible to Soong
    fx = os.path.join(repo_root(), "tools", "gaming-lineage", "validate", "tests", "fixtures")
    if os.path.isdir(fx) and not os.path.exists(os.path.join(fx, ".find-ignore")):
        error(C, rel(fx), 0, "no .find-ignore: Soong would parse the broken fixture Android.bp files and stop the "
              "real build (the repository is synced to vendor/hypnos)")
    types = soong_module_types()
    if len(types) < 100:
        error(C, "-", 0, "could not read Soong's module types from the cache (%d found)" % len(types))
        return
    mods = bp_modules()
    names = {}
    mkn = mk_modules()
    for m in mods:
        f = rel(m["file"])
        if m["kind"] == "error":
            error(C, f, m.get("line"), "Blueprint parser: " + m["msg"])
            continue
        if m["kind"] == "format":
            warn(C, f, 0, "not bpfmt-formatted (%s); run: bpfmt -w %s" % (m["diff"], f))
            continue
        t, p, line = m["type"], m["props"], m["line"]
        if m.get("duplicate_props"):
            error(C, f, line, "property set twice: %s" % ", ".join(m["duplicate_props"]))
        if t not in types:
            error(C, f, line, "module type %r is not registered by lineage-24.0's Soong" % t)
        name = p.get("name")
        if t not in ("package", "soong_namespace", "license_kind") and not name:
            error(C, f, line, "%s without a name" % t)
        if isinstance(name, str):
            if name in names:
                error(C, f, line, "module %r is also defined at %s:%s" % (name, rel(names[name][0]), names[name][1]))
            elif name in mkn:
                error(C, f, line, "module %r is also an Android.mk module (%s)" % (name, rel(mkn[name][0])))
            names[name] = (m["file"], line)
    bpdir = {}
    for m in mods:
        if m["kind"] != "module":
            continue
        bpdir[m["props"].get("name")] = os.path.dirname(m["file"])
    known = set(names) | set(mkn) | upstream_names()
    for m in mods:
        if m["kind"] != "module":
            continue
        f, p, line, d = rel(m["file"]), m["props"], m["line"], os.path.dirname(m["file"])
        for prop in FILE_PROPS:
            v = p.get(prop)
            vals = v if isinstance(v, list) else [v] if isinstance(v, str) else []
            for s in vals:
                if not isinstance(s, str) or s.startswith(":") or "$(" in s or s.startswith("__"):
                    continue
                path = os.path.join(d, s)
                if any(c in s for c in "*?["):
                    if not glob.glob(path, recursive=True):
                        warn(C, f, line, "%s: glob %r matches nothing" % (prop, s))
                    continue
                if not os.path.exists(path):
                    if is_ignored(path):
                        warn(C, f, line, "%s: %s is not in git (generated before the build: it must exist "
                             "then, or Soong stops)" % (prop, s))
                    else:
                        error(C, f, line, "%s: %s does not exist" % (prop, s))
        for prop in REF_PROPS:
            v = p.get(prop)
            for s in v if isinstance(v, list) else []:
                if not isinstance(s, str) or s.startswith(":"):
                    continue
                s2 = s.split("{")[0]
                if prop == "defaults" and s2 not in names:
                    if s2 not in known:
                        error(C, f, line, "defaults %r is not defined" % s2)
                elif s2 not in known:
                    if OURS.match(s2):
                        error(C, f, line, "%s: %r looks like ours but no module here defines it" % (prop, s2))
                    else:
                        warn(C, f, line, "%s: %r is not in this repository or the upstream trees the validator "
                             "reads (add it to known-modules.txt with where it is defined)" % (prop, s2))
        # privileged apps: the platform's privapp allowlist must name their privileged permissions
        if m["type"] in ("android_app", "android_app_import"):
            check_privapp(m, names)


_priv_perms = None


def privileged_permissions():
    """Permission name -> protectionLevel, for frameworks/base core/res and lineage-sdk."""
    global _priv_perms
    if _priv_perms is None:
        _priv_perms = {}
        for man in (upstream("frameworks_base", "core", "res", "AndroidManifest.xml"),
                    upstream("lineage_sdk", "lineage", "res", "AndroidManifest.xml")):
            if not os.path.exists(man):
                continue
            for el in ET.parse(man).getroot().iter("permission"):
                _priv_perms[el.get(ANDROID_NS + "name")] = el.get(ANDROID_NS + "protectionLevel") or "normal"
    return _priv_perms


def privapp_entries():
    """package -> set of permissions, from every privapp-permissions XML in the repository."""
    out = {}
    for f in files_named(lambda p: p.endswith(".xml")):
        try:
            root = ET.parse(f).getroot()
        except ET.ParseError:
            continue
        if root.tag != "permissions":
            continue
        for pp in root.iter("privapp-permissions"):
            s = out.setdefault(pp.get("package"), set())
            for perm in pp.iter("permission"):
                s.add(perm.get("name"))
    return out


def check_privapp(m, names):
    C = "bp"
    p, f, d = m["props"], rel(m["file"]), os.path.dirname(m["file"])
    manifest = p.get("manifest") or ("AndroidManifest.xml" if m["type"] == "android_app" else None)
    if not manifest:
        return  # an imported APK: its manifest is inside the APK
    path = os.path.join(d, manifest)
    if not os.path.exists(path):
        path = os.path.join(d, "src", "main", "AndroidManifest.xml")
    if not os.path.exists(path):
        return
    try:
        root = ET.parse(path).getroot()
    except ET.ParseError:
        return
    pkg = root.get("package") or p.get("package_name")
    if not pkg:
        # Gradle-style manifests have no package=; the module's privapp XML is named after the package
        for r in p.get("required") or []:
            mm = re.match(r"privapp-permissions-(.+)\.xml$", r) if isinstance(r, str) else None
            if mm:
                pkg = mm.group(1)
    if not pkg and p.get("privileged") is True:
        warn(C, f, m["line"], "privileged app %s: no package= in %s (set by the build?); the privapp "
             "allowlist could not be checked" % (p.get("name"), rel(path)))
        return
    perms = privileged_permissions()
    allow = privapp_entries().get(pkg, set())
    platform = p.get("certificate") == "platform"
    privileged = p.get("privileged") is True
    for up in root.iter("uses-permission"):
        n = up.get(ANDROID_NS + "name")
        level = perms.get(n, "")
        flags = set(level.split("|"))
        if not privileged:
            # not on priv-app: the privapp allowlist is never consulted; a signature permission is granted only
            # if the app is signed with the platform key, a privileged-only one never
            if "signature" in flags and not platform:
                error("bp", f, m["line"], "%s uses %s (%s) but is neither platform-signed nor privileged: never "
                      "granted" % (p.get("name"), n, level))
            elif "privileged" in flags and "signature" not in flags:
                error("bp", f, m["line"], "%s uses %s (%s), which only a privileged app gets"
                      % (p.get("name"), n, level))
            continue
        if "privileged" in level and n not in allow:
            msg = ("%s uses %s (protectionLevel %s) but no privapp-permissions XML here grants it for %s: with "
                   "ro.control_privapp_permissions=enforce the device does not boot" % (p.get("name"), n, level,
                                                                                       pkg))
            (warn if platform and "signature" in level else error)("bp", f, m["line"], msg)


# ------------------------------------------------------------------------------------------------------------- mk
PATH_MAP = [
    ("$(SRC_TARGET_DIR)", ("build_make", "target")),
    ("build/make/target", ("build_make", "target")),
    ("build/target", ("build_make", "target")),
    ("vendor/lineage", ("vendor_lineage", "")),
    ("device/ayn/odin2thor", ("odin2thor", "")),
    ("device/ayn/qcs8550-common", ("qcs8550_common", "")),
    ("hardware/ayn", ("hardware_ayn", "")),
]


def resolve_mk_path(arg, from_file):
    """A makefile path as written in include/inherit-product -> (local path or None, is_ours)."""
    a = arg.strip()
    a = a.replace("$(LOCAL_PATH)", os.path.dirname(from_file)).replace("$(call my-dir)", os.path.dirname(from_file))
    if a.startswith("vendor/hypnos/"):
        return os.path.join(repo_root(), a[len("vendor/hypnos/"):]), True
    if a.startswith(repo_root()):
        return a, True
    for prefix, (tree, sub) in PATH_MAP:
        if a.startswith(prefix + "/"):
            return os.path.join(upstream(tree), sub, a[len(prefix) + 1:]), False
    return None, False


def check_mk():
    C = "mk"
    files = files_named(lambda p: p.endswith(".mk"), top="android")
    lm = local_names()
    known = set(lm) | upstream_names()
    for f in files:
        r = rel(f)
        mk.parse(f, structural=lambda path, n, msg: error(C, rel(path), n, msg))
        for n, msg in mk.continuation_problems(f):
            error(C, r, n, msg)
        assigns, includes = mk.parse(f)
        for n, arg, kind in includes:
            if "$(" in arg.replace("$(SRC_TARGET_DIR)", "").replace("$(LOCAL_PATH)", "").replace("$(CLEAR_VARS)", "") \
                    and not arg.startswith("$(BUILD_"):
                if not arg.startswith("$(CLEAR_VARS)") and not arg.startswith("$(BUILD"):
                    continue
            if arg.startswith("$(BUILD_") or arg.startswith("$(CLEAR_VARS)"):
                continue
            path, ours = resolve_mk_path(arg, f)
            if ours and not os.path.exists(path):
                error(C, r, n, "%s %s: no such file in this repository" % (kind, arg))
            elif path and not ours and not os.path.exists(path):
                # only the trees cloned whole can say a file is missing
                tree = os.path.relpath(path, os.path.join(os.environ["GL_CACHE"], "src")).split(os.sep)[0]
                if tree in ("odin2thor", "qcs8550_common", "hardware_ayn") or \
                        (tree == "vendor_lineage" and "/config/" in path):
                    error(C, r, n, "%s %s: not in lineage-24.0's %s" % (kind, arg, tree))
        for a in assigns:
            if a.var == "PRODUCT_PACKAGES":
                for w in a.words():
                    if "$(" in w:
                        continue
                    if w not in known:
                        if OURS.match(w):
                            error(C, r, a.line, "PRODUCT_PACKAGES %r: no module here defines it (Kati stops on a "
                                  "missing module)" % w)
                        else:
                            warn(C, r, a.line, "PRODUCT_PACKAGES %r: not found here or in the upstream trees the "
                                 "validator reads; add it to known-modules.txt with its upstream definition" % w)
            if a.var == "PRODUCT_COPY_FILES":
                for w in a.words():
                    src = w.split(":")[0]
                    if src.startswith("vendor/hypnos/") or src.startswith("$(LOCAL_PATH)"):
                        path, _ = resolve_mk_path(src, f)
                        if path and not os.path.exists(path):
                            error(C, r, a.line, "PRODUCT_COPY_FILES source %s does not exist" % src)
                    if w.count(":") < 1:
                        error(C, r, a.line, "PRODUCT_COPY_FILES entry %r is not src:dest" % w)
        if os.path.basename(f) == "Android.mk":
            check_android_mk(f)


def check_android_mk(f):
    C = "mk"
    cleared = False
    module = None
    for n, text in mk.logical_lines(f):
        s = text.strip()
        if re.match(r"include\s+\$\(CLEAR_VARS\)", s):
            if module:
                error(C, rel(f), n, "CLEAR_VARS again before module %s was built (include $(BUILD_...))" % module)
            cleared, module = True, None
        elif re.match(r"LOCAL_MODULE\s*:?=", s):
            if not cleared:
                error(C, rel(f), n, "LOCAL_MODULE without include $(CLEAR_VARS) before it")
            module = s.split("=", 1)[1].strip()
        elif re.match(r"include\s+\$\(BUILD_[A-Z_]+\)", s):
            if not module:
                error(C, rel(f), n, "include $(BUILD_...) with no LOCAL_MODULE")
            cleared, module = False, None
    if module:
        error(C, rel(f), 0, "module %s is never built (no include $(BUILD_...))" % module)


# ---------------------------------------------------------------------------------------------------------- props
PROP_VARS = {
    "PRODUCT_SYSTEM_PROPERTIES": "system",
    "PRODUCT_SYSTEM_DEFAULT_PROPERTIES": "system",
    "PRODUCT_SYSTEM_EXT_PROPERTIES": "system_ext",
    "PRODUCT_PRODUCT_PROPERTIES": "product",
    "PRODUCT_VENDOR_PROPERTIES": "vendor",
    "PRODUCT_PROPERTY_OVERRIDES": "vendor",
    "PRODUCT_DEFAULT_PROPERTY_OVERRIDES": "vendor",
    "PRODUCT_ODM_PROPERTIES": "odm",
}
PROP_FILE_VARS = {"TARGET_SYSTEM_PROP": "system", "TARGET_SYSTEM_EXT_PROP": "system_ext",
                  "TARGET_PRODUCT_PROP": "product", "TARGET_VENDOR_PROP": "vendor", "TARGET_ODM_PROP": "odm"}
PROP_NAME = re.compile(r"^[A-Za-z0-9_.\-@:]+$")


class Prop:
    def __init__(self, name, value, optional, part, path, line, branch, ours):
        self.name, self.value, self.optional, self.part = name, value, optional, part
        self.path, self.line, self.branch, self.ours = path, line, branch, ours

    def where(self):
        p = rel(self.path) if self.ours else self.path.replace(os.path.join(os.environ["GL_CACHE"], "src") + "/",
                                                               "<lineage-24.0>/")
        return "%s:%s" % (p, self.line)


def props_from_words(words, part, a, ours, C):
    out = []
    for w in words:
        if "=" not in w:
            if ours and "$(" not in w:
                error(C, rel(a.path), a.line, "%s entry %r is not name=value" % (a.var, w))
            continue
        name, value = w.split("=", 1)
        optional = name.endswith("?")
        name = name.rstrip("?")
        if ours and not PROP_NAME.match(name):
            error(C, rel(a.path), a.line, "bad property name %r" % name)
        out.append(Prop(name, value, optional, part, a.path, a.line, a.branch, ours))
    return out


def props_from_file(path, part, ours, C):
    out = []
    for n, raw in enumerate(open(path, errors="replace"), 1):
        s = raw.strip()
        if not s or s.startswith("#") or s.startswith("import "):
            continue
        if "=" not in s:
            if ours:
                error(C, rel(path), n, "not name=value: %r" % s)
            continue
        name, value = s.split("=", 1)
        optional = name.endswith("?")
        name = name.strip().rstrip("?")
        if ours and not PROP_NAME.match(name):
            error(C, rel(path), n, "bad property name %r" % name)
        if ours and not name.startswith("ro.") and len(value.strip()) > 91:
            error(C, rel(path), n, "%s: values of non-ro properties are limited to 91 bytes (PROP_VALUE_MAX)" % name)
        out.append(Prop(name, value.strip(), optional, part, path, n, (), ours))
    return out


def walk_product(start_files):
    """Every makefile the product inherits or includes, reachable from start_files, that this machine has."""
    seen, order = set(), []
    stack = list(start_files)
    while stack:
        f = stack.pop(0)
        if f in seen or not f or not os.path.isfile(f):
            continue
        seen.add(f)
        order.append(f)
        _, includes = mk.parse(f)
        for _, arg, _ in includes:
            path, _ = resolve_mk_path(arg, f)
            if path:
                stack.append(path)
    return order


def check_props():
    C = "props"
    root = repo_root()
    ours_mk = files_named(lambda p: p.endswith(".mk"), top="android")
    product = os.path.join(root, "android", "product", "lineage_hypnos_thor.mk")
    graph = walk_product([product] + ours_mk)
    props, speed = [], []
    for f in graph:
        ours = f.startswith(root + os.sep)
        assigns, _ = mk.parse(f)
        for a in assigns:
            if a.var in PROP_VARS:
                props += props_from_words(a.words(), PROP_VARS[a.var], a, ours, C)
            elif a.var in PROP_FILE_VARS:
                for w in a.words():
                    path, o = resolve_mk_path(w.replace("$(DEVICE_PATH)", "device/ayn/odin2thor")
                                              .replace("$(COMMON_PATH)", "device/ayn/qcs8550-common"), f)
                    if path and os.path.isfile(path):
                        props += props_from_file(path, PROP_FILE_VARS[a.var], o, C)
                    elif o:
                        error(C, rel(f), a.line, "%s %s: no such file" % (a.var, w))
            elif a.var == "PRODUCT_DEXPREOPT_SPEED_APPS":
                speed += [(w, a, ours) for w in a.words()]
    # a TARGET_VENDOR_PROP-less device still gets $(TARGET_DEVICE_DIR)/vendor.prop (build/make/core/sysprop.mk)
    for cand in (upstream("odin2thor", "vendor.prop"), upstream("odin2thor", "properties", "vendor.prop")):
        if os.path.isfile(cand) and not any(p.path == cand for p in props):
            props += props_from_file(cand, "vendor", False, C)
    # our .prop files that no makefile wires: syntax, and a hint when they repeat something
    for f in files_named(lambda p: p.endswith(".prop"), top="android"):
        if not any(p.path == f for p in props):
            for p in props_from_file(f, "?", True, C):
                props.append(p)
    by_name = {}
    for p in props:
        by_name.setdefault(p.name, []).append(p)
    for name, ps in sorted(by_name.items()):
        for i, a in enumerate(ps):
            for b in ps[i + 1:]:
                if not (a.ours or b.ours) or not mk.compatible(a.branch, b.branch):
                    continue
                if a.path == b.path and a.line == b.line:
                    continue
                o, other = (a, b) if a.ours else (b, a)
                same_part = a.part == b.part and a.part != "?"
                if a.value == b.value:
                    if not o.ours or not other.ours:
                        warn(C, o.where(), 0, "%s=%s is already set the same way at %s: drop ours"
                             % (name, o.value, other.where()))
                    elif same_part:
                        warn(C, o.where(), 0, "%s set twice with the same value (also %s)" % (name, other.where()))
                    continue
                if a.optional or b.optional:
                    continue  # a?=b gives way (post_process_props.py override_optional_props)
                if same_part:
                    error(C, o.where(), 0, "%s=%s, but %s sets %s=%s in the same partition (%s): the build stops "
                          "with 'found duplicate sysprop assignments' (build/make/tools/post_process_props.py)"
                          % (name, o.value, other.where(), name, other.value, a.part))
                elif a.ours and b.ours:
                    error(C, o.where(), 0, "%s=%s here but %s=%s at %s (%s vs %s): our fragments disagree"
                          % (name, o.value, name, other.value, other.where(), o.part, other.part))
                else:
                    warn(C, o.where(), 0, "%s=%s (%s) vs %s=%s at %s (%s): different partitions, so no build error, "
                         "but which one the device sees depends on the load order (ro.* : the first loaded wins)"
                         % (name, o.value, o.part, name, other.value, other.where(), other.part))
    seen = {}
    for w, a, ours in speed:
        if w in seen and (ours or seen[w][2]):
            first = seen[w]
            loc = "%s:%s" % (rel(a.path) if ours else a.path, a.line)
            floc = "%s:%s" % (rel(first[1].path) if first[2] else first[1].path, first[1].line)
            warn(C, loc if ours else floc, 0, "PRODUCT_DEXPREOPT_SPEED_APPS %s is already listed at %s"
                 % (w, floc if ours else loc))
        seen.setdefault(w, (w, a, ours))
    n_up = len([f for f in graph if not f.startswith(root)])
    print("[props] %d makefiles read (%d upstream: the product's inherit chain as far as the cache has it), "
          "%d property assignments" % (len(graph), n_up, len(props)))


# ------------------------------------------------------------------------------------------------------- overlays
def target_res_dirs():
    """package name -> values directories of its lineage-24.0 sources."""
    roots = [
        ("frameworks_base", "core/res", "res"),
        ("frameworks_base", "packages/SystemUI", "res"),
        ("frameworks_base", "packages/SystemUI", "res-keyguard"),
        ("frameworks_base", "packages/SettingsProvider", "res"),
        ("settings", "", "res"),
        ("lineage_sdk", "lineage/res", "res"),
        ("lineage_sdk", "packages/LineageSettingsProvider", "res"),
        ("wifi", "service/ServiceWifiResources", "res"),
    ]
    out = {}
    for tree, base, res in roots:
        man = upstream(tree, base, "AndroidManifest.xml")
        if not os.path.exists(man):
            continue
        pkg = ET.parse(man).getroot().get("package")
        out.setdefault(pkg, []).append(upstream(tree, base, res, "values"))
    # the overlays' own aliases
    if "android" in out:
        out["framework-res"] = out["android"]
    return out


ARRAYS = {"array", "string-array", "integer-array"}


def res_entries(values_dir):
    entries = {}
    for f in glob.glob(os.path.join(values_dir, "*.xml")):
        try:
            root = ET.parse(f).getroot()
        except ET.ParseError:
            continue
        for el in root:
            t = el.tag
            if t == "item":
                t = el.get("type") or "item"
            if t in ("declare-styleable", "eat-comment", "public", "java-symbol", "skip", "add-resource", "attr",
                     "overlayable", "public-group", "staging-public-group", "staging-public-group-final"):
                continue
            n = el.get("name")
            if n:
                entries[n] = "array" if t in ARRAYS else t
    return entries


def check_overlays():
    C = "overlays"
    targets = target_res_dirs()
    index = {}
    overlays = []
    for m in bp_modules():
        if m.get("kind") == "module" and m["type"] == "runtime_resource_overlay":
            d = os.path.dirname(m["file"])
            p = m["props"]
            man = os.path.join(d, p.get("manifest", "AndroidManifest.xml"))
            dirs = p.get("resource_dirs") or ["res"]
            overlays.append((p.get("name"), rel(m["file"]), m["line"], man, [os.path.join(d, x) for x in dirs]))
    # overlay directories no runtime_resource_overlay names (PRODUCT_PACKAGE_OVERLAYS style or forgotten)
    named = {os.path.normpath(r) for o in overlays for r in o[4]}
    for f in files_named(lambda p: re.search(r"/res/values[^/]*/[^/]+\.xml$", p) is not None and "/overlay" in p):
        res = os.path.normpath(f.split("/values")[0])
        if res not in named and "/launcher/" not in f:
            warn(C, rel(f), 0, "overlay values not used by any runtime_resource_overlay in an Android.bp")
            named.add(res)
    for name, bp, line, man, dirs in overlays:
        if not os.path.exists(man):
            error(C, bp, line, "%s: manifest %s does not exist" % (name, rel(man)))
            continue
        try:
            root = ET.parse(man).getroot()
        except ET.ParseError as e:
            error(C, rel(man), 0, "does not parse: %s" % e)
            continue
        ov = root.find("overlay")
        if ov is None:
            error(C, rel(man), 0, "no <overlay> element")
            continue
        tgt = ov.get(ANDROID_NS + "targetPackage")
        if not root.get("package"):
            error(C, rel(man), 0, "no package name")
        if ov.get(ANDROID_NS + "isStatic") != "true":
            warn(C, rel(man), 0, "not android:isStatic=\"true\": a non-static overlay can be turned off at runtime")
        if ov.get(ANDROID_NS + "priority") is None and ov.get(ANDROID_NS + "isStatic") == "true":
            warn(C, rel(man), 0, "static overlay without android:priority")
        if tgt not in targets:
            warn(C, rel(man), 0, "target package %s: the validator has no lineage-24.0 sources for it (add them to "
                 "upstream.lock and target_res_dirs), so its resources were not checked" % tgt)
            continue
        if tgt not in index:
            index[tgt] = {}
            for vd in targets[tgt]:
                index[tgt].update(res_entries(vd))
        known = index[tgt]
        for d in dirs:
            for f in sorted(glob.glob(os.path.join(d, "values*", "*.xml"))):
                try:
                    vroot = ET.parse(f).getroot()
                except ET.ParseError as e:
                    error(C, rel(f), 0, "does not parse: %s" % e)
                    continue
                if vroot.tag != "resources":
                    error(C, rel(f), 0, "root element is <%s>, not <resources>" % vroot.tag)
                    continue
                for el in vroot:
                    if not isinstance(el.tag, str):
                        continue
                    t = el.get("type") if el.tag == "item" else el.tag
                    t = "array" if t in ARRAYS else t
                    n = el.get("name")
                    if n is None:
                        continue
                    if n not in known:
                        error(C, rel(f), 0, "%s %s/%s does not exist in %s on lineage-24.0: the overlay fails or "
                              "does nothing" % (t, tgt, n, tgt))
                    elif known[n] != t and not (known[n] == "item" or t == "item"):
                        error(C, rel(f), 0, "%s is a <%s> in %s but a <%s> here" % (n, known[n], tgt, t))


# --------------------------------------------------------------------------------------------------------- initrc
def init_keywords():
    """(builtins {name: (min, max)}, service options {name: (min, max)}) from lineage-24.0's system/core/init."""
    b, s = {}, {}
    src = open(upstream("system_core", "init", "builtins.cpp"), errors="replace").read()
    for m in re.finditer(r'\{"([a-z_]+)",\s*\{(\d+),\s*(\d+|kMax),', src):
        b[m.group(1)] = (int(m.group(2)), 99 if m.group(3) == "kMax" else int(m.group(3)))
    src = open(upstream("system_core", "init", "service_parser.cpp"), errors="replace").read()
    for m in re.finditer(r'\{"([a-z_]+)",\s*\{(\d+),\s*([^,]+),', src):
        hi = m.group(3).strip()
        s[m.group(1)] = (int(m.group(2)), int(hi) if hi.isdigit() else 99)
    return b, s


def aids():
    f = upstream("system_core", "libcutils", "include", "private", "android_filesystem_config.h")
    names = set()
    for m in re.finditer(r"#define AID_([A-Z0-9_]+)\s+\d+", open(f, errors="replace").read()):
        names.add(m.group(1).lower())
    return names


CAPS = {"chown", "dac_override", "dac_read_search", "fowner", "fsetid", "kill", "setgid", "setuid", "setpcap",
        "linux_immutable", "net_bind_service", "net_broadcast", "net_admin", "net_raw", "ipc_lock", "ipc_owner",
        "sys_module", "sys_rawio", "sys_chroot", "sys_ptrace", "sys_pacct", "sys_admin", "sys_boot", "sys_nice",
        "sys_resource", "sys_time", "sys_tty_config", "mknod", "lease", "audit_write", "audit_control", "setfcap",
        "mac_override", "mac_admin", "syslog", "wake_alarm", "block_suspend", "audit_read", "perfmon", "bpf",
        "checkpoint_restore"}


def init_words(line):
    """One init line's words as system/core/init/tokenizer.cpp reads them: a '#' that starts a word starts a
    comment, "..." keeps spaces inside one word, a backslash takes the next character (\\n \\r \\t \\\\ as
    escapes). str.split() would count `write /x 1 # why` or `exec -- /bin/sh -c "a b"` as more arguments."""
    return _init_scan(line)[0]


def _init_scan(line):
    """(words, continues): continues when the line ends in a backslash that is not escaped, quoted or in a
    comment, which init reads as a line continuation."""
    words, cur, i, esc = [], None, 0, {"n": "\n", "r": "\r", "t": "\t"}
    while i < len(line):
        c = line[i]
        if c in " \t\r":
            if cur is not None:
                words.append(cur)
                cur = None
        elif c == "#" and cur is None:
            break
        elif c == '"':
            j = line.find('"', i + 1)
            j = len(line) if j < 0 else j
            cur = (cur or "") + line[i + 1:j]
            i = j
        elif c == "\\":
            if i + 1 == len(line):
                return words + ([cur] if cur is not None else []), True
            i += 1
            cur = (cur or "") + esc.get(line[i], line[i])
        else:
            cur = (cur or "") + c
        i += 1
    if cur is not None:
        words.append(cur)
    return words, False


def check_initrc():
    C = "initrc"
    if not os.path.exists(upstream("system_core", "init", "builtins.cpp")):
        error(C, "-", 0, "system/core/init not in the cache (run fetch.sh)")
        return
    builtins, options = init_keywords()
    if len(builtins) < 30 or len(options) < 20:
        error(C, "-", 0, "could not read init's keywords (%d builtins, %d options)" % (len(builtins), len(options)))
        return
    ids = aids()
    services = {}
    for f in files_named(lambda p: p.endswith(".rc")):
        r = rel(f)
        section = None
        lines = open(f, errors="replace").read().split("\n")
        i = 0
        while i < len(lines):
            n = i + 1
            line = lines[i]
            # init drops the backslash, the newline and the next line's leading blanks: "a\\<nl>  b" is one
            # word "ab", "a \\<nl>  b" two. A backslash at the end of a comment continues nothing.
            words, cont = _init_scan(line)
            while cont and i + 1 < len(lines):
                i += 1
                line = line[:-1] + lines[i].lstrip(" \t")
                words, cont = _init_scan(line)
            i += 1
            if not words:
                continue
            kw, args = words[0], words[1:]
            if kw == "on":
                section = "on"
                if not args:
                    error(C, r, n, "'on' without a trigger")
                trig = " ".join(args)
                if re.search(r"&&\s*$|^&&", trig):
                    error(C, r, n, "dangling && in trigger")
                continue
            if kw == "service":
                section = "service"
                if len(args) < 2:
                    error(C, r, n, "service needs a name and a path")
                    continue
                if args[0] in services:
                    error(C, r, n, "service %s is also defined at %s" % (args[0], services[args[0]]))
                services[args[0]] = "%s:%d" % (r, n)
                if not args[1].startswith("/"):
                    error(C, r, n, "service %s: the binary path must be absolute" % args[0])
                continue
            if kw == "import":
                section = None
                continue
            if section == "on":
                if kw not in builtins:
                    error(C, r, n, "unknown init command %r (lineage-24.0 system/core/init/builtins.cpp)" % kw)
                else:
                    lo, hi = builtins[kw]
                    if not lo <= len(args) <= hi:
                        error(C, r, n, "%s takes %d-%s arguments, has %d" % (kw, lo, hi if hi < 99 else "n",
                                                                           len(args)))
            elif section == "service":
                if kw not in options:
                    error(C, r, n, "unknown service option %r (lineage-24.0 system/core/init/service_parser.cpp)"
                          % kw)
                    continue
                lo, hi = options[kw]
                if not lo <= len(args) <= hi:
                    error(C, r, n, "%s takes %d-%s arguments, has %d" % (kw, lo, hi if hi < 99 else "n", len(args)))
                if kw in ("user", "group"):
                    for g in args:
                        if g.lower() not in ids and not g.startswith("vendor_") and not g.isdigit():
                            error(C, r, n, "%s %s: no AID_%s in android_filesystem_config.h" % (kw, g, g.upper()))
                if kw == "capabilities":
                    for cap in args:
                        if cap.lower() not in CAPS:
                            error(C, r, n, "unknown capability %s" % cap)
                if kw == "capabilities" and any(c.lower() == "dac_override" for c in args):
                    error(C, r, n, "DAC_OVERRIDE: SELinux forbids dac_override to every domain but a fixed platform "
                          "list (system/sepolicy private/domain.te dac_override_allowed); see "
                          "android/system/sepolicy/README.md")
                if kw == "socket" and len(args) >= 3 and not re.match(r"^0[0-7]{3}$", args[2]):
                    error(C, r, n, "socket permission %r is not an octal mode" % args[2])
            else:
                error(C, r, n, "%r outside an 'on' or 'service' section" % kw)


# ------------------------------------------------------------------------------------------------------------ xml
def check_xml():
    C = "xml"
    perms = privileged_permissions()
    for f in tracked_files():
        if not f.endswith(".xml") or "/validate/tests/fixtures/" in f:
            continue
        try:
            root = ET.parse(f).getroot()
        except ET.ParseError as e:
            error(C, rel(f), 0, "does not parse: %s" % e)
            continue
        if root.tag == "permissions" and perms:
            for pp in root.iter("privapp-permissions"):
                if not pp.get("package"):
                    error(C, rel(f), 0, "<privapp-permissions> without package=")
                for p in pp.iter("permission"):
                    n = p.get("name")
                    if n in perms and "privileged" not in perms[n] and "development" not in perms[n]:
                        warn(C, rel(f), 0, "%s is %s, not privileged: the allowlist entry is not needed"
                             % (n, perms[n]))
                    elif n not in perms and (n or "").startswith("android.permission."):
                        warn(C, rel(f), 0, "%s is not declared by lineage-24.0's framework" % n)
        if root.tag == "exceptions" and perms:
            # default-permissions: runtime (dangerous) permissions granted at first boot
            for ex in root.iter("exception"):
                if not ex.get("package"):
                    error(C, rel(f), 0, "<exception> without package=")
                for p in ex.iter("permission"):
                    n = p.get("name")
                    if n not in perms:
                        if (n or "").startswith("android.permission."):
                            error(C, rel(f), 0, "default permission %s is not declared by lineage-24.0's framework"
                                  % n)
                    elif "dangerous" not in perms[n]:
                        warn(C, rel(f), 0, "default permission %s is %s, not a runtime (dangerous) permission: "
                             "default-permissions cannot grant it" % (n, perms[n]))


# -------------------------------------------------------------------------------------------------------- scripts
def check_scripts():
    C = "scripts"
    for f in tracked_files():
        if "/validate/tests/fixtures/" in f:
            continue
        try:
            head = open(f, "rb").read(200)
        except OSError:
            continue
        first = head.split(b"\n", 1)[0]
        if f.endswith(".py") or (first.startswith(b"#!") and b"python" in first):
            try:
                py_compile.compile(f, doraise=True, cfile=os.path.join(os.environ["GL_OUT"], "x.pyc"))
            except py_compile.PyCompileError as e:
                error(C, rel(f), 0, "Python does not compile: %s" % str(e).strip().splitlines()[-1])
            continue
        shell = None
        if first.startswith(b"#!"):
            if b"bash" in first:
                shell = "bash"
            elif re.search(rb"\b(sh|dash|ash|mksh)\b", first):
                shell = "sh"
        elif f.endswith(".sh"):
            shell = "sh"
        if not shell:
            continue
        r = subprocess.run([shell, "-n", f], capture_output=True, text=True)
        if r.returncode != 0:
            error(C, rel(f), 0, "%s -n: %s" % (shell, r.stderr.strip().splitlines()[-1] if r.stderr else "fails"))
        if not os.access(f, os.X_OK) and first.startswith(b"#!") and "/tests/" not in f:
            warn(C, rel(f), 0, "has a #! line but is not executable")


# ---------------------------------------------------------------------------------------------------------- names
def check_names():
    """Names that must not appear in the LineageOS route's files. The pattern is assembled from pieces so that this
    file does not itself contain what it looks for."""
    C = "names"
    stem = "g" + "a" + "mma"
    pat = re.compile(stem + r"[\s_.-]*(" + "o" + "s|" + "sq" + "ueeze)", re.I)
    for f in tracked_files():
        try:
            data = open(f, "rb").read()
        except OSError:
            continue
        if b"\0" in data[:4096]:
            continue
        text = data.decode("utf-8", "replace")
        for n, line in enumerate(text.split("\n"), 1):
            if pat.search(line):
                error(C, rel(f), n, "forbidden name (see the owner's instructions); remove it")
    # file names too
    for f in tracked_files():
        if pat.search(rel(f)):
            error(C, rel(f), 0, "forbidden name in a file name")


CHECKS = {"bp": check_bp, "mk": check_mk, "props": check_props, "overlays": check_overlays, "initrc": check_initrc,
          "xml": check_xml, "scripts": check_scripts, "names": check_names}

if __name__ == "__main__":
    name = sys.argv[1]
    CHECKS[name]()
    done(name)
