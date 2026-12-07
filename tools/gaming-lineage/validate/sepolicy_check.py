#!/usr/bin/env python3
"""Compiles this repository's SELinux policy together with the policy a lineage_hypnos_thor build compiles
(sepolicy-dirs.txt), as one monolithic policy.conf: m4 with the defines Soong passes
(system/sepolicy/build/soong/policy.go), then checkpolicy -M -c 30. That catches syntax errors, undeclared types and
attributes, macro misuse, duplicate declarations and every neverallow in the platform, LineageOS, Qualcomm and AYN
policy. Done for userdebug and user (their neverallows differ).

Not covered (the real build also does these): the split-policy CIL mapping and the vendor/system compatibility check,
the sepolicy freeze test, the treble sysprop checks of property_contexts, seapp_contexts' neverallows (checkseapp).

Then the contexts files of this repository: file_contexts / property_contexts / service_contexts lines parse and
name types that the compiled policy declares; every service started by an .rc file under android/ runs a binary
whose file_contexts type the policy lets init transition from (type_transition init <type>:process), otherwise init
refuses to start it ("does not have a SELinux domain defined").
"""
import glob
import os
import re
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import done, error, repo_root, rel, upstream, warn, files_named  # noqa: E402

CHECK = "sepolicy"
HERE = os.path.dirname(os.path.abspath(__file__))

# system/sepolicy/build/soong/policy.go, policyConfOrder ("This order should be kept. checkpolicy syntax requires it.")
ORDER = ["flagging_macros", "security_classes", "initial_sids", "access_vectors", "global_macros",
         "neverallow_macros", "mls_macros", "mls_decl", "mls", "policy_capabilities", "te_macros",
         "ioctl_defines", "ioctl_macros", "nlmsg_defines", "nlmsg_macros", "attributes|*.te", "roles_decl",
         "roles", "users", "initial_sid_contexts", "fs_use", "genfs_contexts", "port_contexts"]


def order_index(base):
    for i, o in enumerate(ORDER):
        if base in o.split("|") or ("*.te" in o and base.endswith(".te")):
            return i
    return None


def policy_dirs(variant):
    dirs = []
    with open(os.path.join(HERE, "sepolicy-dirs.txt")) as f:
        for line in f:
            line = line.split("#", 1)[0].split()
            if not line:
                continue
            part, tree, path = line
            if variant == "user" and "/test" in "/" + path:
                continue  # SEPolicy.mk adds the test dirs on userdebug/eng only
            base = repo_root() if tree == "repo" else upstream(tree)
            dirs.append((part, tree, os.path.normpath(os.path.join(base, path))))
    known = {d for _, _, d in dirs}
    for part, d in wired_repo_dirs():
        if d not in known:
            dirs.append((part, "repo", d))
            known.add(d)
    return dirs


SEPOLICY_VARS = re.compile(r"^(SYSTEM_EXT|PRODUCT)_(PUBLIC|PRIVATE)_SEPOLICY_DIRS$|^BOARD_(VENDOR|ODM)_SEPOLICY_DIRS$")


def wired_repo_dirs():
    """Policy directories of this repository that its makefiles add (e.g. PRODUCT_PRIVATE_SEPOLICY_DIRS in a
    gaming/*.mk fragment), with simple variables of the same file substituted. sepolicy-dirs.txt carries the ones
    BoardConfigHypnos.mk adds through its own variable."""
    import mk
    out = []
    for f in files_named(lambda p: p.endswith(".mk")):
        assigns, _ = mk.parse(f)
        env = {a.var: a.value for a in assigns if a.op in (":=", "=", "?=")}
        for a in assigns:
            m = SEPOLICY_VARS.match(a.var)
            if not m:
                continue
            part = "public" if m.group(2) == "PUBLIC" else "private" if m.group(2) == "PRIVATE" else "vendor"
            for w in a.words():
                for _ in range(3):
                    w = re.sub(r"\$\(([A-Za-z0-9_]+)\)", lambda x: env.get(x.group(1), x.group(0)), w)
                if w.startswith("vendor/hypnos/"):
                    out.append((part, os.path.normpath(os.path.join(repo_root(), w[len("vendor/hypnos/"):]))))
    return out


def unwired_dirs(dirs):
    """A policy directory under android/ that no makefile adds is silently left out of the build."""
    wired = {d for _, tree, d in dirs if tree == "repo"}
    found = set()
    for f in files_named(lambda p: "/sepolicy/" in p and not p.endswith(".md")):
        d = os.path.dirname(f)
        if os.path.basename(d) in ("public", "private", "vendor") or "/sepolicy/" in d + "/":
            found.add(d)
    for d in sorted(found - wired):
        error(CHECK, rel(d), 0, "policy directory no makefile adds (BoardConfigHypnos.mk, or a *_SEPOLICY_DIRS line "
              "in a product fragment): the build ignores it")


def se_flags():
    """Every flag an se_flags module declares (system/sepolicy and the device trees); all set false, as an unset
    RELEASE_ flag is in a release config that does not name it."""
    flags = set()
    for tree in ("system_sepolicy", "qcom_sepolicy", "sepolicy_vndr", "lineage_sepolicy", "hardware_ayn"):
        for bp in glob.glob(upstream(tree, "**", "Android.bp"), recursive=True):
            text = open(bp, errors="replace").read()
            for m in re.finditer(r"se_flags\s*{(.*?)\n}", text, re.S):
                fl = re.search(r"flags\s*:\s*\[(.*?)\]", m.group(1), re.S)
                if fl:
                    flags |= set(re.findall(r'"([A-Z0-9_]+)"', fl.group(1)))
    return sorted(flags)


def build_conf(variant, outdir):
    srcs = [upstream("system_sepolicy", "flagging", "flagging_macros")]
    found = []
    for di, (part, tree, d) in enumerate(policy_dirs(variant)):
        if not os.path.isdir(d):
            if tree == "repo":
                continue
            error(CHECK, d, 0, "policy directory missing from the upstream clone (sepolicy-dirs.txt out of date?)")
            continue
        for f in sorted(os.listdir(d)):
            p = os.path.join(d, f)
            if os.path.isfile(p) and order_index(f) is not None:
                # se_build_files globs pattern by pattern ("attributes" before "*.te"), each across every
                # directory (build_files.go findSrcsInDirs); se_policy_conf then sorts stably by policyConfOrder
                found.append(((order_index(f), 1 if f.endswith(".te") else 0, di), p))
    srcs += [p for _, p in sorted(found, key=lambda x: x[0])]
    newline = os.path.join(outdir, "newline")
    with open(newline, "w") as f:
        f.write("\n")
    args = ["m4", "--fatal-warnings", "-D", "mls_num_sens=1", "-D", "mls_num_cats=1024", "-D", "target_arch=arm64",
            "-D", "target_with_asan=false", "-D", "target_with_dexpreopt=true",
            "-D", "target_with_native_coverage=false", "-D", "target_build_variant=" + variant,
            "-D", "target_full_treble=true", "-D", "target_compatible_property=true",
            "-D", "target_treble_sysprop_neverallow=true", "-D", "target_enforce_sysprop_owner=true",
            "-D", "target_exclude_build_test=false",
            "-D", "target_requires_insecure_execmem_for_swiftshader=false",
            "-D", "target_enforce_debugfs_restriction=true", "-D", "target_recovery=false",
            "-D", "target_restricts_ashmem_usage=false",
            "-D", "target_board_api_level=202604"]
    for fl in se_flags():
        args += ["-D", "target_flag_%s=%s" % (fl, os.environ.get("GL_SE_FLAG_DEFAULT", "true"))]
    args.append("-s")
    for s in srcs:
        args += [s, newline]
    conf = os.path.join(outdir, "policy.%s.conf" % variant)
    with open(conf, "w") as out:
        r = subprocess.run(args, stdout=out, stderr=subprocess.PIPE, text=True)
    if r.returncode != 0:
        for line in r.stderr.strip().splitlines()[:20]:
            error(CHECK, conf, 0, "m4 (%s): %s" % (variant, line))
        return None
    return conf


def checkpolicy_start(conf, variant, outdir):
    """Start checkpolicy on one variant's policy.conf (it takes ~13 s; the variants compile side by side)."""
    out = os.path.join(outdir, "policy.%s.bin" % variant)
    return subprocess.Popen(["checkpolicy", "-M", "-c", "30", "-o", out, conf], stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, text=True)


def checkpolicy(conf, variant, outdir, proc=None):
    """Wait for (or run) checkpolicy on conf and report its errors; True when the policy compiled."""
    proc = proc or checkpolicy_start(conf, variant, outdir)
    stdout, stderr = proc.communicate()
    r = subprocess.CompletedProcess(proc.args, proc.returncode, stdout, stderr)
    out = os.path.join(outdir, "policy.%s.bin" % variant)
    if r.returncode == 0:
        print("[%s] %s: checkpolicy compiled the whole policy (%d KB)" % (CHECK, variant, os.path.getsize(out) // 1024))
        return True
    lines = [x.strip() for x in (r.stderr + r.stdout).strip().splitlines()]
    specific = [x for x in lines if re.match(r"/[^:]+:\d+:ERROR", x) or "violated by" in x]
    if not specific:
        specific = [x for x in lines if x and "WARNING" not in x][-6:]
    for line in specific:
        # checkpolicy 3.7 follows m4's #line markers: "<source>:<line>:ERROR '...' at token ..."
        m = re.match(r"(/[^:]+):(\d+):(ERROR.*)", line)
        # neverallow failures: "neverallow on line N of <source> (or line M of policy.conf) violated by allow ..."
        n = re.search(r"neverallow on line (\d+) of (\S+) .*violated by (allow .*)", line)
        if m:
            src, ln, msg = m.group(1), int(m.group(2)), m.group(3)
        elif n:
            src, ln, msg = n.group(2), int(n.group(1)), "neverallow here violated by: " + n.group(3)
            dom = re.match(r"allow (\w+)", n.group(3)).group(1)
            ours = own_rule_location(dom, n.group(3))
            if ours:
                msg += " (the rule is at %s)" % ours
        else:
            src, ln, msg = conf, 0, line
        shown = rel(src) if src.startswith(repo_root()) else src.replace(upstream(""), "<upstream>/")
        error(CHECK, shown, ln, "checkpolicy (%s): %s" % (variant, msg))
    return False


def own_rule_location(domain, allow):
    """Where in this repository's policy an allow rule for <domain> on the violating target is written."""
    m = re.match(r"allow \w+ (\w+):(\w+)", allow)
    if not m:
        return None
    target = m.group(1)
    for f in files_named(lambda p: "/sepolicy/" in p and p.endswith(".te")):
        for i, line in enumerate(open(f, errors="replace"), 1):
            if domain in line and target in line and not line.lstrip().startswith("#"):
                return "%s:%d" % (rel(f), i)
    return None


def declared(conf):
    types, attrs, trans = set(), set(), set()
    with open(conf, errors="replace") as f:
        for line in f:
            m = re.match(r"\s*type\s+(\w+)", line)
            if m:
                types.add(m.group(1))
                continue
            m = re.match(r"\s*typealias\s+\w+\s+alias\s+\{?\s*([\w\s]+)\}?", line)
            if m:
                types |= set(m.group(1).split())
                continue
            m = re.match(r"\s*attribute\s+(\w+)", line)
            if m:
                attrs.add(m.group(1))
                continue
            m = re.match(r"\s*type_transition\s+init\s+(\w+)\s*:\s*process\s+(\w+)", line)
            if m:
                trans.add(m.group(1))
    return types, attrs, trans


CTX = re.compile(r"^u:object_r:([A-Za-z0-9_]+):s0(:c[0-9.,c]+)?$")


def check_contexts(types):
    labels = {}
    for f in files_named(lambda p: "/sepolicy/" in p and os.path.basename(p).endswith("_contexts")):
        kind = os.path.basename(f)
        for n, raw in enumerate(open(f, errors="replace"), 1):
            line = raw.split("#", 1)[0].strip()
            if not line:
                continue
            parts = line.split()
            # file_contexts: <path> [<file type>] <context>; the others: <name> <context> [...]
            # genfs_contexts: genfscon <fs> <path> <context>
            ctx = parts[-1] if kind in ("file_contexts", "genfs_contexts") else (parts[1] if len(parts) > 1 else "")
            m = CTX.match(ctx)
            if not m:
                error(CHECK, rel(f), n, "malformed context %r" % ctx)
                continue
            if m.group(1) not in types:
                error(CHECK, rel(f), n, "type %s is not declared by any policy compiled with it" % m.group(1))
            if kind == "file_contexts":
                path = parts[0]
                if len(parts) == 3 and parts[1] not in ("--", "-d", "-b", "-c", "-l", "-p", "-s"):
                    error(CHECK, rel(f), n, "bad file type field %r" % parts[1])
                if not path.startswith("/"):
                    error(CHECK, rel(f), n, "file_contexts paths are absolute regexes: %r" % path)
                try:
                    re.compile("^(" + path + ")$")
                except re.error as e:
                    error(CHECK, rel(f), n, "path regex does not compile: %s" % e)
                labels[path] = (m.group(1), rel(f), n)
            elif kind == "property_contexts":
                # <name> <context> [exact|prefix <string|bool|int|uint|double|enum v1 v2 ...>]
                if len(parts) == 3 or len(parts) > 4 and parts[3] != "enum":
                    error(CHECK, rel(f), n, "property_contexts lines are '<name> <context> [exact|prefix <type>]'")
                elif len(parts) >= 4 and (parts[2] not in ("exact", "prefix") or
                                          parts[3] not in ("string", "bool", "int", "uint", "double", "enum")):
                    error(CHECK, rel(f), n, "property type must be exact|prefix + string|bool|int|uint|double|enum")
                elif len(parts) >= 4 and parts[3] == "enum" and len(parts) == 4:
                    error(CHECK, rel(f), n, "enum with no values")
    return labels


def check_services(labels, transitions):
    for rc in files_named(lambda p: p.endswith(".rc")):
        for n, raw in enumerate(open(rc, errors="replace"), 1):
            m = re.match(r"\s*service\s+(\S+)\s+(\S+)", raw)
            if not m:
                continue
            name, path = m.groups()
            hit = None
            for regex, lab in labels.items():
                try:
                    if re.fullmatch(regex, path):
                        hit = lab
                except re.error:
                    pass
            if hit is None:
                # might be labelled upstream (a binary of the platform); only our own paths must be ours
                if re.match(r"/(system_ext|product|vendor|odm|system)/bin/(hypnos|thor|gaming|cocoon)", path):
                    error(CHECK, rel(rc), n, "service %s runs %s, which no file_contexts here labels: init will "
                          "refuse to start it" % (name, path))
                else:
                    warn(CHECK, rel(rc), n, "service %s runs %s; its label comes from upstream policy (not checked)"
                         % (name, path))
                continue
            t, f, ln = hit
            if t not in transitions:
                error(CHECK, rel(rc), n, "service %s: %s is %s (%s:%s), but no policy has "
                      "init_daemon_domain() for it (no type_transition init %s:process)" % (name, path, t, f, ln, t))


OWN_PROP = re.compile(r"\b((?:ro|persist|sys|vendor|debug)\.(?:hypnos|thor|hypnos)\.[A-Za-z0-9_.\-]*[A-Za-z0-9_])")


def check_own_properties():
    """Every HypnOS property the repository sets or reads (makefiles, .prop, .rc, Java, C) has a
    property_contexts entry here; otherwise it is default_prop and the apps that read it get nothing."""
    entries = []
    for f in files_named(lambda p: os.path.basename(p) == "property_contexts"):
        for raw in open(f, errors="replace"):
            parts = raw.split("#", 1)[0].split()
            if len(parts) >= 2:
                kind = parts[2] if len(parts) >= 3 else "prefix"
                entries.append((parts[0], kind))
    seen = {}
    for f in files_named(lambda p: p.endswith((".mk", ".prop", ".rc", ".java", ".kt", ".c", ".cpp", ".h"))):
        if "/validate/tests/" in f:
            continue
        for n, line in enumerate(open(f, errors="replace"), 1):
            for name in OWN_PROP.findall(line):
                seen.setdefault(name, (rel(f), n))
    for name, (f, n) in sorted(seen.items()):
        ok = any((kind == "exact" and name == e) or (kind != "exact" and name.startswith(e)) for e, kind in entries)
        if not ok:
            error(CHECK, f, n, "property %s has no property_contexts entry in this repository: it would be "
                  "default_prop, which apps cannot read (android/system/sepolicy/private/property_contexts)" % name)


def main():
    for tool in ("m4", "checkpolicy"):
        if not shutil.which(tool):
            error(CHECK, "-", 0, "%s not installed (apt install m4 checkpolicy)" % tool)
            done(CHECK)
    if not os.path.isdir(upstream("system_sepolicy", "public")):
        error(CHECK, "-", 0, "upstream system/sepolicy not in the cache (run fetch.sh)")
        done(CHECK)
    outdir = os.path.join(os.environ["GL_OUT"], "sepolicy")
    os.makedirs(outdir, exist_ok=True)
    types = None
    unwired_dirs(policy_dirs("userdebug"))
    check_own_properties()
    confs = [(variant, build_conf(variant, outdir)) for variant in ("userdebug", "user")]
    running = [(variant, conf, checkpolicy_start(conf, variant, outdir)) for variant, conf in confs if conf]
    for variant, conf, proc in running:   # reported in order, userdebug first
        checkpolicy(conf, variant, outdir, proc)
        # the contexts and services are checked against the declarations m4 produced even when checkpolicy
        # failed (a neverallow), so one error does not hide the others
        if variant == "userdebug":
            types, attrs, trans = declared(conf)
    if types is not None:
        labels = check_contexts(types | attrs)
        check_services(labels, trans)
    done(CHECK)


if __name__ == "__main__":
    main()
