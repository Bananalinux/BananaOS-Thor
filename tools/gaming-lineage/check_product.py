#!/usr/bin/env python3
"""check_product.py: a cheap stand-in for `lunch` on HypnOS's LineageOS product, without a LineageOS tree.

It reads the product's makefiles the way build/make/core/node_fns.mk does (a file in full, then the files it
inherits, depth-first, once each, alphabetically by path; PRODUCT_* lists assembled in inherit-product line order)
through a directory laid out like a LineageOS checkout (shallow clones of only the repositories you have, at their
tree paths: device/ayn/odin2thor, vendor/lineage, build/make, ...). HypnOS itself is taken from this repository
and mapped to vendor/hypnos. Then it reports:

  ERROR  a makefile our product (or anything it inherits) requires that is missing from a repository you have
  ERROR  a module that HypnOS's own makefiles add to PRODUCT_PACKAGES that no Android.bp/Android.mk defines
  ERROR  a module defined only in a Soong namespace (soong_namespace {}) the product doesn't list
  ERROR  the same sysprop assigned twice with "=" and different values in one partition (a build error)
  ERROR  an $(error ...) reached in an active branch
  ERROR  a board variable (BOARD_*, *_SEPOLICY_DIRS, TARGET_KERNEL_*) set in one of HypnOS's product makefiles
  ERROR  a device line of lineage_hypnos_thor.mk that differs from lineage_odin2thor.mk
  ERROR  a manifest project whose clone is at a different commit than the pin, or a missing linkfile source
  ERROR  a TOP with none of build/make, vendor/lineage, device/ayn/odin2thor (nothing to check against)
  WARN   "APK not fetched": our own android_app_import whose prebuilt .apk isn't there (fetched by a script)
  WARN   our own module whose other source file (src:, srcs:, LOCAL_SRC_FILES) is missing
  WARN   a module upstream makefiles add that no tree you have defines (expected for repositories not cloned)
  INFO   makefiles in repositories you don't have (skipped, listed with -v)

It is a model of Kati, not Kati: it does not run Soong, evaluate $(shell), or build anything. A clean report means
"nothing it can see is wrong", not "lunch succeeds".
"""

import argparse
import difflib
import fnmatch
import glob
import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

# --- report -----------------------------------------------------------------------------------------------------

class Report:
    def __init__(self, verbose=False):
        self.items = []
        self.verbose = verbose

    def add(self, level, kind, msg):
        key = (level, kind, msg)
        if key not in self.items:
            self.items.append(key)

    def count(self, level):
        return sum(1 for i in self.items if i[0] == level)

    def print(self, out=None):
        out = out or sys.stdout
        for level in ("ERROR", "WARN", "INFO"):
            for lv, kind, msg in self.items:
                if lv != level:
                    continue
                if level == "INFO" and not self.verbose:
                    continue
                out.write(f"{lv:5} {kind}: {msg}\n")
        infos = self.count("INFO")
        if infos and not self.verbose:
            out.write(f"INFO  ({infos} informational lines hidden; -v shows them)\n")
        out.write(f"check-product: {self.count('ERROR')} error(s), {self.count('WARN')} warning(s)\n")


# --- a small model of GNU make, enough for product makefiles ------------------------------------------------------

PRODUCT_VAR_RE = re.compile(r"^PRODUCT_[A-Z0-9_]+$")
# Board variables, some named PRODUCT_*: build/make core/product.mk doesn't declare them; core/soong_config.mk and
# core/product_validation_checks.mk (known_board_variables) read them after BoardConfig.
BOARD_ONLY_RE = re.compile(r"^(BOARD_[A-Z0-9_]+|(PRODUCT|SYSTEM_EXT)_(PUBLIC|PRIVATE)_SEPOLICY_DIRS|TARGET_KERNEL_[A-Z0-9_]+)$")
ASSIGN_RE = re.compile(r"^(?:override\s+|export\s+)?([A-Za-z0-9_.\-]+(?:\$\([A-Za-z0-9_]+\))?[A-Za-z0-9_.\-]*)\s*(:=|::=|\?=|\+=|=)\s*(.*)$")

# Variables LineageOS's build defines before product config runs, with the values our product gets.
def default_vars(product, device):
    return {
        "SRC_TARGET_DIR": "build/make/target",
        "TARGET_COPY_OUT_SYSTEM": "system",
        "TARGET_COPY_OUT_VENDOR": "vendor",
        "TARGET_COPY_OUT_PRODUCT": "product",
        "TARGET_COPY_OUT_SYSTEM_EXT": "system_ext",
        "TARGET_COPY_OUT_ODM": "odm",
        "TARGET_COPY_OUT_RECOVERY": "recovery",
        "TARGET_COPY_OUT_VENDOR_RAMDISK": "vendor_ramdisk",
        "TARGET_COPY_OUT_VENDOR_DLKM": "vendor_dlkm",
        "TARGET_COPY_OUT_SYSTEM_DLKM": "system_dlkm",
        "TARGET_COPY_OUT_ROOT": "root",
        "TARGET_BUILD_VARIANT": "userdebug",
        "TARGET_PRODUCT": product,
        "TARGET_DEVICE": device,
        "LINEAGE_BUILD": product[len("lineage_"):] if product.startswith("lineage_") else "",
        "HOST_OS": "linux",
        "TARGET_ARCH": "arm64",
        "space": " ",
        "comma": ",",
        "empty": "",
    }


def split_args(s):
    """Split a function's argument string on top-level commas."""
    args, depth, cur = [], 0, []
    for ch in s:
        if ch in "({":
            depth += 1
        elif ch in ")}":
            depth -= 1
        if ch == "," and depth == 0:
            args.append("".join(cur))
            cur = []
        else:
            cur.append(ch)
    args.append("".join(cur))
    return args


def find_close(s, i):
    """s[i] is '(' or '{'; return the index of its matching close."""
    open_ch = s[i]
    close_ch = ")" if open_ch == "(" else "}"
    depth = 0
    for j in range(i, len(s)):
        if s[j] == open_ch:
            depth += 1
        elif s[j] == close_ch:
            depth -= 1
            if depth == 0:
                return j
    return -1


class Uncertain(Exception):
    pass


class Make:
    """Variables and expansion. Unknown functions ($(shell ...), ...) make the result uncertain."""

    def __init__(self, top, variables):
        self.top = top
        self.vars = dict(variables)
        self.uncertain = False
        self.errors = []  # (file, message) from $(error ...)
        self.current_file = ""
        self.recursive = set()  # names assigned with "=" (expanded on use)

    def get(self, name):
        val = self.vars.get(name, "")
        if name in self.recursive:
            return self.expand(val)
        return val

    def expand(self, s, depth=0):
        if depth > 30 or "$" not in s:
            return s
        out, i = [], 0
        while i < len(s):
            c = s[i]
            if c != "$":
                out.append(c)
                i += 1
                continue
            if i + 1 >= len(s):
                out.append(c)
                break
            n = s[i + 1]
            if n == "$":
                out.append("$")
                i += 2
                continue
            if n in "({":
                j = find_close(s, i + 1)
                if j < 0:
                    out.append(s[i:])
                    break
                out.append(self.expand_ref(s[i + 2:j], depth))
                i = j + 1
                continue
            out.append(self.get(n))
            i += 2
        return "".join(out)

    def expand_ref(self, ref, depth):
        m = re.match(r"^([a-z][a-z0-9-]*)[ \t]+(.*)$", ref, re.S)
        if not m:
            name = self.expand(ref, depth + 1)
            if ":" in name and "=" in name:  # $(VAR:a=b)
                var, sub = name.split(":", 1)
                a, b = sub.split("=", 1)
                return " ".join(w[: -len(a)] + b if a and w.endswith(a) else w for w in self.get(var).split())
            return self.get(name)
        fn, rest = m.group(1), m.group(2)
        e = lambda x: self.expand(x, depth + 1)
        if fn == "call":
            args = split_args(rest)
            fname = e(args[0]).strip()
            if fname == "my-dir":
                return os.path.dirname(self.current_file)
            if fname in ("inherit-product", "inherit-product-if-exists", "soong_config_set",
                         "soong_config_set_bool", "soong_config_append", "add_soong_config_namespace",
                         "add_soong_config_var_value", "add_soong_config_var", "copy-files", "find-copy-subdir-files"):
                # Statements; handled by the caller (inherit) or ignored.
                return ""
            if fname in self.vars:  # a user-defined function
                body = self.vars[fname]
                saved = {}
                for k, a in enumerate(args[1:], 1):
                    saved[str(k)] = self.vars.get(str(k))
                    self.vars[str(k)] = e(a)
                    self.recursive.discard(str(k))
                r = e(body)
                for k, v in saved.items():
                    if v is None:
                        self.vars.pop(k, None)
                    else:
                        self.vars[k] = v
                return r
            self.uncertain = True
            return ""
        if fn == "strip":
            return " ".join(e(rest).split())
        if fn == "wildcard":
            res = []
            for pat in e(rest).split():
                hits = sorted(glob.glob(os.path.join(self.top, pat)))
                res += [os.path.relpath(h, self.top) for h in hits]
            return " ".join(res)
        if fn in ("filter", "filter-out"):
            a, b = split_args(rest)[:2]
            pats = e(a).split()
            words = e(b).split()
            pm = lambda w: any(fnmatch.fnmatchcase(w, p.replace("%", "*")) for p in pats)
            return " ".join(w for w in words if pm(w) == (fn == "filter"))
        if fn == "if":
            args = split_args(rest)
            cond = e(args[0]).strip()
            if cond:
                return e(args[1]) if len(args) > 1 else ""
            return e(",".join(args[2:])) if len(args) > 2 else ""
        if fn == "or":   # the first argument that expands to non-blank, else empty
            for a in split_args(rest):
                v = e(a).strip()
                if v:
                    return v
            return ""
        if fn == "and":  # empty if any argument expands to blank, else the last one
            v = ""
            for a in split_args(rest):
                v = e(a).strip()
                if not v:
                    return ""
            return v
        if fn == "subst":
            a, b, c = split_args(rest)[:3]
            return e(c).replace(e(a), e(b))
        if fn == "patsubst":
            a, b, c = split_args(rest)[:3]
            a, b = e(a), e(b)
            res = []
            for w in e(c).split():
                if "%" in a:
                    pre, suf = a.split("%", 1)
                    if w.startswith(pre) and w.endswith(suf) and len(w) >= len(pre) + len(suf):
                        stem = w[len(pre):len(w) - len(suf) if suf else len(w)]
                        res.append(b.replace("%", stem, 1))
                        continue
                elif w == a:
                    res.append(b)
                    continue
                res.append(w)
            return " ".join(res)
        if fn == "dir":
            return " ".join((os.path.dirname(w) or ".") + "/" for w in e(rest).split())
        if fn == "notdir":
            return " ".join(os.path.basename(w) for w in e(rest).split())
        if fn in ("sort",):
            return " ".join(sorted(set(e(rest).split())))
        if fn == "words":
            return str(len(e(rest).split()))
        if fn == "firstword":
            w = e(rest).split()
            return w[0] if w else ""
        if fn == "addprefix":
            a, b = split_args(rest)[:2]
            return " ".join(e(a) + w for w in e(b).split())
        if fn == "addsuffix":
            a, b = split_args(rest)[:2]
            return " ".join(w + e(a) for w in e(b).split())
        if fn == "foreach":
            v, lst, body = split_args(rest)[:3]
            v = e(v).strip()
            saved = self.vars.get(v)
            res = []
            for w in e(lst).split():
                self.vars[v] = w
                res.append(e(body))
            if saved is None:
                self.vars.pop(v, None)
            else:
                self.vars[v] = saved
            return " ".join(res)
        if fn == "error":
            self.errors.append((self.current_file, e(rest).strip()))
            return ""
        if fn in ("warning", "info", "eval"):
            return ""
        if fn == "shell":
            self.uncertain = True
            return ""
        self.uncertain = True
        return ""


def read_text(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def logical_lines(path):
    """Yield (lineno, text) with continuations joined and comments removed."""
    with open(path, encoding="utf-8", errors="replace") as f:
        raw = f.read().split("\n")
    buf, start = "", 0
    for n, line in enumerate(raw, 1):
        if not buf:
            start = n
        if line.endswith("\\"):
            buf += line[:-1] + " "
            continue
        buf += line
        text = buf
        buf = ""
        if text.startswith("\t"):
            continue  # recipe line
        # Strip comments (a '#' not escaped).
        out, esc = [], False
        for ch in text:
            if ch == "#" and not esc:
                break
            esc = ch == "\\"
            out.append(ch)
        text = "".join(out).strip()
        if text:
            yield start, text


# --- the product model --------------------------------------------------------------------------------------------

class Node:
    def __init__(self, path):
        self.path = path          # tree-relative
        self.lists = {}           # PRODUCT_* var -> list of items; ("@inherit", path) for inherit positions
        self.inherits = []        # paths, in line order
        self.packages = []        # (module, conditional) added by this file


class Product:
    def __init__(self, top, report, variables, hypnos_prefix="vendor/hypnos"):
        self.top = top
        self.report = report
        self.make = Make(top, variables)
        self.hypnos_prefix = hypnos_prefix
        self.nodes = {}
        self.seen = set()
        self.order = []           # read order
        self.missing_repos = set()
        self.packages = {}        # module -> set of (origin, conditional)
        self.props = []           # (partition_var, name, value, optional, origin)
        self.namespaces = set()
        self.copy_files = []      # (src, origin)

    def exists(self, rel):
        return os.path.exists(os.path.join(self.top, rel))

    def repo_present(self, rel):
        """Is the repository that would hold rel present at all? (Its first two or three path components.)"""
        parts = rel.split("/")
        for n in (3, 2):
            if len(parts) > n and os.path.isdir(os.path.join(self.top, *parts[:n])):
                return True
        return False

    def is_ours(self, rel):
        return rel.startswith(self.hypnos_prefix + "/")

    # Read one file "in full" (the part of _import-node that includes it).
    def read_file(self, rel):
        node = Node(rel)
        m = self.make
        saved_product = {k: v for k, v in m.vars.items() if PRODUCT_VAR_RE.match(k)}
        for k in saved_product:
            m.vars[k] = ""
        m.vars["LOCAL_PATH"] = os.path.dirname(rel)   # node_fns.mk: LOCAL_PATH := dir of the node
        m.recursive.discard("LOCAL_PATH")
        node.lists["@ALL"] = []                         # inherit tags every PRODUCT_* variable gets
        self._read_into(rel, node)
        for f, msg in m.errors:
            self.report.add("ERROR", "make $(error)", f"{f}: {msg}")
        m.errors = []
        for k in [k for k in m.vars if PRODUCT_VAR_RE.match(k)]:
            del m.vars[k]
        m.vars.update(saved_product)
        return node

    def _read_into(self, rel, node):
        """Evaluate rel's lines into node (a plain "include" shares its includer's node)."""
        m = self.make
        saved_file = m.current_file
        m.current_file = rel
        lists = node.lists
        cond = []   # stack of [active, taken, uncertain]
        in_define = None
        IF_RE = re.compile(r"^(ifeq|ifneq|ifdef|ifndef)\b(.*)$")

        def active():
            return all(c[0] for c in cond)

        def uncertain():
            return any(c[2] for c in cond)

        def evalcond(kw, arg):
            m.uncertain = False
            arg = arg.strip()
            if kw in ("ifdef", "ifndef"):
                r = bool(m.get(m.expand(arg).strip()).strip())
                r = r if kw == "ifdef" else not r
            else:
                if arg.startswith("("):
                    j = find_close(arg, 0)
                    a, b = (split_args(arg[1:j]) + [""])[:2]
                else:
                    q = re.findall(r"\"([^\"]*)\"|'([^']*)'", arg)
                    a, b = ((q[0][0] or q[0][1]), (q[1][0] or q[1][1])) if len(q) >= 2 else ("", "")
                r = m.expand(a).strip() == m.expand(b).strip()
                r = r if kw == "ifeq" else not r
            unc, m.uncertain = m.uncertain, False
            return r, unc

        def plain(var):
            return [w for w in lists.get(var, []) if not isinstance(w, tuple)]

        for lineno, line in logical_lines(os.path.join(self.top, rel)):
            where = f"{rel}:{lineno}"
            if in_define is not None:
                if line.startswith("endef"):
                    if in_define[0]:
                        m.vars[in_define[0]] = "\n".join(in_define[1])
                        m.recursive.add(in_define[0])
                    in_define = None
                else:
                    in_define[1].append(line)
                continue
            mm = IF_RE.match(line)
            if mm:
                if active():
                    r, unc = evalcond(mm.group(1), mm.group(2))
                    cond.append([r or unc, r, unc])
                else:
                    cond.append([False, True, False])
                continue
            mm = re.match(r"^else\b\s*(.*)$", line)
            if mm and cond:
                top = cond[-1]
                pa = all(c[0] for c in cond[:-1])
                mm2 = IF_RE.match(mm.group(1))
                if top[1] and not top[2]:
                    top[0] = False
                elif mm2:
                    r, unc = evalcond(mm2.group(1), mm2.group(2)) if pa else (False, False)
                    top[0] = pa and (r or unc or top[2])
                    top[1], top[2] = top[1] or r, top[2] or unc
                else:
                    top[0] = pa
                    top[1] = True
                continue
            if line.startswith("endif"):
                if cond:
                    cond.pop()
                continue
            if line.startswith("define "):
                in_define = (line.split(None, 1)[1].strip().rstrip("=").strip() if active() else "", [])
                continue
            if not active():
                continue
            mm = re.match(r"^(-|s)?include\s+(.*)$", line)
            if mm:
                for inc in m.expand(mm.group(2)).split():
                    if self.exists(inc):
                        self._read_into(os.path.normpath(inc), node)
                        m.current_file = rel
                    elif not mm.group(1):
                        self._missing(inc, where, "include")
                continue
            mm = re.match(r"^\$\(call\s+(inherit-product(?:-if-exists)?)\s*,(.*)\)\s*$", line)
            if mm:
                for target in m.expand(mm.group(2)).split():
                    target = os.path.normpath(target)
                    if not self.exists(target):
                        if mm.group(1) == "inherit-product":
                            self._missing(target, where, "inherit-product")
                        continue
                    node.inherits.append(target)
                    for k in lists:                  # product.mk: every PRODUCT_* var gets the tag
                        lists[k].append(("@inherit", target))
                continue
            if line.startswith("$("):
                m.expand(line)   # $(error ...), $(call soong_config_set...), ...
                m.uncertain = False
                continue
            mm = ASSIGN_RE.match(line)
            if not mm:
                continue   # export, .KATI_READONLY, rules
            name = m.expand(mm.group(1)).strip()
            op, value = mm.group(2), mm.group(3)
            if self.is_ours(rel) and BOARD_ONLY_RE.match(name):
                self.report.add("ERROR", "board variable in a product makefile",
                                f"{where}: {name} is read at board level (BoardConfig), not from product config; "
                                f"set it in android/product/BoardConfigHypnos.mk")
            if PRODUCT_VAR_RE.match(name):
                words = m.expand(value).split()
                if op in (":=", "::=", "="):
                    lists[name] = list(words)        # drops earlier inherit tags too, as Kati does
                elif op == "+=":
                    lists.setdefault(name, list(lists["@ALL"])).extend(words)
                elif op == "?=" and not plain(name):
                    lists.setdefault(name, list(lists["@ALL"])).extend(words)
                if name == "PRODUCT_PACKAGES":
                    node.packages += [(w, uncertain()) for w in words]
                m.vars[name] = " ".join(plain(name))
                continue
            if op in (":=", "::="):
                m.vars[name] = m.expand(value)
                m.recursive.discard(name)
            elif op == "=":
                m.vars[name] = value
                m.recursive.add(name)
            elif op == "?=":
                if name not in m.vars:
                    m.vars[name] = value
                    m.recursive.add(name)
            elif op == "+=":
                old = m.vars.get(name, "")
                m.vars[name] = (old + " " + (value if name in m.recursive else m.expand(value))).strip()
        m.current_file = saved_file

    def _missing(self, target, where, what):
        if self.repo_present(target) or self.is_ours(target):
            self.report.add("ERROR", "missing makefile", f"{where}: {what} {target} does not exist")
        else:
            self.missing_repos.add(target)
            self.report.add("INFO", "not in the clones", f"{where}: {what} {target} (its repository is not present)")

    def import_node(self, rel):
        """build/make/core/node_fns.mk _import-node: read in full, then inherited nodes alphabetically, once each."""
        if rel in self.seen:
            return
        self.seen.add(rel)
        node = self.read_file(rel)
        self.nodes[rel] = node
        self.order.append(rel)
        for module, cond in node.packages:
            self.packages.setdefault(module, set()).add((rel, cond))
        for child in sorted(set(node.inherits)):   # get-inherited-nodes sorts
            self.import_node(child)

    def expand_list(self, rel, var, stack=()):
        """The value of a PRODUCT_* list for the product rooted at rel (inherit tags expanded in place)."""
        node = self.nodes.get(rel)
        if node is None or rel in stack:
            return []
        items = node.lists.get(var, node.lists.get("@ALL", []))
        out = []
        for w in items:
            if isinstance(w, tuple):
                out += self.expand_list(w[1], var, stack + (rel,))
            else:
                out.append(w)
        return out


# --- module index -------------------------------------------------------------------------------------------------

BP_MODULE_RE = re.compile(r"^([a-z_0-9]+)\s*\{", re.M)

class ModuleIndex:
    """Every module name defined by an Android.bp or Android.mk under the tree, with its namespace."""

    def __init__(self, top):
        self.top = top
        self.defs = {}         # name -> list of (file, namespace or None, module type)
        self.namespaces = set()
        self.sources = []      # (module, file, path relative to tree) for our own source checks
        self.required = {}     # module -> modules its "required:" installs with it
        self.guarded = set()   # modules with a top-level "enabled:" (Soong skips their sources when disabled)
        self.overrides = {}    # module -> modules it keeps from being installed (overrides:, LOCAL_OVERRIDES_PACKAGES)

    def scan(self, roots):
        for root in roots:
            for dirpath, dirnames, filenames in os.walk(os.path.join(self.top, root), followlinks=True):
                dirnames[:] = [d for d in dirnames if not d.startswith(".") and d not in ("out",)]
                if ".find-ignore" in filenames or ".out-dir" in filenames:
                    # soong_ui's finder prunes a directory holding either marker (build/soong ui/build/finder.go)
                    dirnames[:] = []
                    continue
                if "Android.bp" in filenames:
                    self._bp(os.path.join(dirpath, "Android.bp"))
                if "Android.mk" in filenames:
                    self._mk(os.path.join(dirpath, "Android.mk"))

    def _namespace_of(self, rel_dir):
        d = rel_dir
        while d and d != ".":
            if d in self.namespaces:
                return d
            d = os.path.dirname(d)
        return None

    def _bp(self, path):
        rel = os.path.relpath(path, self.top)
        reldir = os.path.dirname(rel)
        try:
            text = read_text(path)
        except OSError:
            return
        text = strip_bp_comments(text)
        if re.search(r"^soong_namespace\s*\{", text, re.M):
            self.namespaces.add(reldir)
        self._pending_bp = self._pending_bp if hasattr(self, "_pending_bp") else []
        self._pending_bp.append((rel, reldir, text))

    def finish(self):
        for rel, reldir, text in getattr(self, "_pending_bp", []):
            ns = self._namespace_of(reldir)
            for m in BP_MODULE_RE.finditer(text):
                mtype = m.group(1)
                j = find_close(text, text.index("{", m.start()))
                body = text[m.end():j] if j > 0 else ""
                # top-level name: only the first "name:" at depth 0 of the body
                depth, name = 0, None
                for line in body.split("\n"):
                    if depth == 0:
                        nm = re.match(r"^\s*name\s*:\s*\"([^\"]+)\"", line)
                        if nm and name is None:
                            name = nm.group(1)
                    depth += line.count("{") + line.count("[") - line.count("}") - line.count("]")
                if name and mtype not in ("soong_namespace", "package", "license", "license_kind"):
                    self.defs.setdefault(name, []).append((rel, ns, mtype))
                    if re.search(r"^    enabled\s*:", body, re.M):   # enabled: false / select(...): guarded
                        self.guarded.add(name)
                    for om in re.finditer(r"^\s*overrides\s*:\s*\[([^\]]*)\]", body, re.M):
                        self.overrides.setdefault(name, set()).update(re.findall(r"\"([^\"]+)\"", om.group(1)))
                    for rm in re.finditer(r"^\s*required\s*:\s*\[([^\]]*)\]", body, re.M):
                        self.required.setdefault(name, set()).update(re.findall(r"\"([^\"]+)\"", rm.group(1)))
                    for key in ("apk", "src"):
                        for sm in re.finditer(r"^\s*" + key + r"\s*:\s*\"([^\"]+)\"", body, re.M):
                            if not sm.group(1).startswith(":"):   # ":module" is another module's output
                                self.sources.append((name, rel, os.path.join(reldir, sm.group(1))))
                    for sm in re.finditer(r"^\s*srcs\s*:\s*\[([^\]]*)\]", body, re.M):
                        for s in re.findall(r"\"([^\"]+)\"", sm.group(1)):
                            if not s.startswith(":") and "*" not in s:
                                self.sources.append((name, rel, os.path.join(reldir, s)))
        self._pending_bp = []

    def _mk(self, path):
        rel = os.path.relpath(path, self.top)
        reldir = os.path.dirname(rel)
        try:
            text = read_text(path)
        except OSError:
            return
        text = text.replace("\\\n", " ")
        for m in re.finditer(r"^\s*(LOCAL_MODULE|LOCAL_PACKAGE_NAME)\s*:?=\s*(\S+)\s*$", text, re.M):
            self.defs.setdefault(m.group(2), []).append((rel, None, "Android.mk"))
        # LOCAL_OVERRIDES_PACKAGES / LOCAL_OVERRIDES_MODULES, attributed to the LOCAL_MODULE declared before them
        for m in re.finditer(r"^\s*LOCAL_OVERRIDES_(?:PACKAGES|MODULES)\s*:?\+?=\s*(.*)$", text, re.M):
            mod = re.findall(r"^\s*LOCAL_MODULE\s*:?=\s*(\S+)", text[:m.start()], re.M)
            if mod:
                self.overrides.setdefault(mod[-1], set()).update(m.group(1).split())
        for m in re.finditer(r"^\s*LOCAL_SRC_FILES\s*:?=\s*(\S+)\s*$", text, re.M):
            src = m.group(1)
            if "$" not in src:
                mod = re.findall(r"^\s*LOCAL_MODULE\s*:?=\s*(\S+)", text[:m.start()], re.M)
                self.sources.append((mod[-1] if mod else "?", rel, os.path.join(reldir, src)))


# --- the checks ---------------------------------------------------------------------------------------------------

def check_device_lines(top, ours_rel, upstream_rel, report):
    """lineage_hypnos_thor.mk must keep lineage_odin2thor.mk's device lines (everything but the LineageOS config and
    the product name and hypnos.mk)."""
    up = os.path.join(top, upstream_rel)
    if not os.path.exists(up):
        report.add("INFO", "device lines", f"{upstream_rel} not present; not compared")
        return
    def norm(path):
        out = set()
        for _, line in logical_lines(path):
            line = " ".join(line.split())
            if not (line.startswith("PRODUCT_") or line.startswith("$(call inherit-product")):
                continue   # HypnOS's own switches and conditionals are not device lines
            if "vendor/lineage/config/common" in line or "vendor/hypnos/" in line or line.startswith("PRODUCT_NAME"):
                continue
            out.add(line)
        return out
    a, b = norm(os.path.join(top, ours_rel)), norm(up)
    for line in sorted(b - a):
        report.add("ERROR", "device lines", f"{upstream_rel} has \"{line}\", {ours_rel} does not")
    for line in sorted(a - b):
        report.add("ERROR", "device lines", f"{ours_rel} has \"{line}\", {upstream_rel} does not")


def check_manifest(top, manifest, hypnos_root, report):
    try:
        root = ET.parse(manifest).getroot()
    except (OSError, ET.ParseError) as ex:
        report.add("ERROR", "manifest", f"{manifest}: {ex}")
        return
    for p in root.findall("project"):
        path, rev = p.get("path"), p.get("revision", "")
        d = os.path.join(top, path)
        if path == "vendor/hypnos":
            for lf in p.findall("linkfile"):
                if not os.path.exists(os.path.join(hypnos_root, lf.get("src"))):
                    report.add("ERROR", "manifest", f"linkfile src {lf.get('src')} missing in this repository")
            continue
        if not os.path.isdir(d):
            report.add("WARN", "manifest", f"{path} ({p.get('name')}) has no clone under the tree; not checked")
            continue
        for lf in p.findall("linkfile") + p.findall("copyfile"):
            if not os.path.exists(os.path.join(d, lf.get("src"))):
                report.add("ERROR", "manifest", f"{path}: linkfile/copyfile src {lf.get('src')} does not exist")
        if re.fullmatch(r"[0-9a-f]{40}", rev):
            try:
                head = subprocess.run(["git", "rev-parse", "HEAD"], cwd=d, capture_output=True, text=True,
                                      check=True).stdout.strip()
            except (OSError, subprocess.CalledProcessError):
                report.add("WARN", "manifest", f"{path}: not a git clone; pin {rev[:7]} not compared")
                continue
            if head != rev:
                report.add("ERROR", "manifest", f"{path}: clone is at {head[:7]}, the manifest pins {rev[:7]}")
            else:
                report.add("INFO", "manifest", f"{path}: at the pinned {rev[:7]}")


PROP_VARS = {
    "PRODUCT_PRODUCT_PROPERTIES": "product",
    "PRODUCT_SYSTEM_PROPERTIES": "system",
    "PRODUCT_SYSTEM_DEFAULT_PROPERTIES": "system",
    "PRODUCT_SYSTEM_EXT_PROPERTIES": "system_ext",
    "PRODUCT_VENDOR_PROPERTIES": "vendor",
    "PRODUCT_ODM_PROPERTIES": "odm",
    "PRODUCT_DEFAULT_PROPERTY_OVERRIDES": "vendor",
    "PRODUCT_PROPERTY_OVERRIDES": "vendor",
}


def check_props(prod, report):
    seen = {}  # (partition, name) -> list of (value, optional, origin)
    for rel in prod.order:
        node = prod.nodes[rel]
        for var, part in PROP_VARS.items():
            for w in node.lists.get(var, []):
                if isinstance(w, tuple) or "=" not in w:
                    continue
                optional = "?=" in w
                name, value = w.split("?=" if optional else "=", 1)
                seen.setdefault((part, name), []).append((value, optional, rel))
    for (part, name), vals in sorted(seen.items()):
        hard = [v for v in vals if not v[1]]
        if len({v[0] for v in hard}) > 1:
            where = "; ".join(f"{v[2]}: {name}={v[0]}" for v in hard)
            report.add("ERROR", "duplicate sysprop", f"[{part}] {where}")


BOOTANIMATIONS = ("hypnos-bootanimation.zip", "bootanimation.zip", "bootanimation-dark.zip")


def check_bootanimation(prod, index, installed, report):
    """At most one boot animation in the image: HypnOS's overrides LineageOS's (and its -dark link), and the file
    ro.product.bootanim.file names must be installed (BootAnimation.cpp findBootAnimationFile falls back to
    another file, or to the Android text, when it is missing)."""
    named = set()
    for rel in prod.order:
        for var in PROP_VARS:
            for w in prod.nodes[rel].lists.get(var, []):
                if not isinstance(w, tuple) and w.split("?=" if "?=" in w else "=", 1)[0] == "ro.product.bootanim.file":
                    named.add(w.split("=", 1)[1])
    ours = BOOTANIMATIONS[0]
    if ours in installed:
        both = [m for m in BOOTANIMATIONS[1:] if m in installed]
        if both:
            report.add("ERROR", "boot animation", f"{ours} and LineageOS's {', '.join(both)} would both be installed "
                                                  f"({ours} must override them)")
        else:
            report.add("INFO", "boot animation", f"{ours} only (LineageOS's overridden)")
    for f in sorted(named):
        if f not in installed and f in index.defs:
            report.add("ERROR", "boot animation", f"ro.product.bootanim.file={f}, but no installed module installs it")


# Blueprint comments, skipping string literals ("..." with \ escapes, `...` raw): a glob like "part0/*.png"
# or a URL with // must not start a comment.
BP_TOKEN_RE = re.compile(r'"(?:[^"\\\n]|\\.)*"|`[^`]*`|//[^\n]*|/\*.*?\*/', re.S)


def strip_bp_comments(text):
    return BP_TOKEN_RE.sub(lambda m: m.group(0) if m.group(0)[0] in '"`' else "", text)


# Modules our fragments add that upstream defines in projects fetch-clones.sh does not clone (module: project @ pin).
KNOWN_UPSTREAM = {
    "fsck.exfat": "external/exfatprogs @ lineage-24.0 40f9699",
    "mkfs.exfat": "external/exfatprogs @ lineage-24.0 40f9699",
}


def check_packages(prod, index, report, expect_external):
    namespaces = set(os.path.normpath(n) for n in prod.expand_list(prod.order[0], "PRODUCT_SOONG_NAMESPACES"))
    ours = [m for m, origins in prod.packages.items() if any(prod.is_ours(o) for o, _ in origins)]
    for module, origins in sorted(prod.packages.items()):
        if "$" in module or module.startswith("@"):
            continue
        mine = any(prod.is_ours(o) for o, _ in origins)
        cond = all(c for _, c in origins)
        where = ", ".join(sorted({o for o, _ in origins}))
        defs = index.defs.get(module)
        if not defs:
            if mine and module in KNOWN_UPSTREAM:
                report.add("INFO", "known upstream module",
                           f"{module} (added by {where}) is defined by {KNOWN_UPSTREAM[module]}, not cloned here")
            elif mine and module not in expect_external:
                report.add("ERROR", "undefined module",
                           f"{module} (added by {where}{', conditionally' if cond else ''}) is not defined by any "
                           f"Android.bp/Android.mk in the tree")
            elif mine:
                report.add("INFO", "external module", f"{module} (added by {where}) expected from outside the clones")
            else:
                report.add("INFO", "upstream module not in clones", f"{module} (added by {where})")
            continue
        global_defs = [d for d in defs if d[1] is None]
        ns_defs = [d for d in defs if d[1] is not None]
        if not global_defs and ns_defs and not any(d[1] in namespaces for d in ns_defs):
            nss = ", ".join(sorted({d[1] for d in ns_defs}))
            report.add("ERROR" if mine else "WARN", "namespace",
                       f"{module} (added by {where}) is only in Soong namespace(s) {nss}, which "
                       f"PRODUCT_SOONG_NAMESPACES does not list")
    installed, todo = set(), list(prod.packages)
    while todo:   # PRODUCT_PACKAGES plus what their "required:" pulls in
        mod = todo.pop()
        if mod not in installed:
            installed.add(mod)
            todo += sorted(index.required.get(mod, ()))
    for module, bpfile, src in index.sources:
        if not bpfile.startswith(prod.hypnos_prefix + "/") or os.path.exists(os.path.join(prod.top, src)):
            continue
        state = "installed" if module in installed else "not installed (Soong still parses it)"
        if module not in installed and module in index.guarded:
            report.add("INFO", "guarded module", f"{module} ({bpfile}) lacks {src} but has an enabled: guard")
            continue
        if src.endswith(".apk"):
            # A prebuilt APK fetched by a script, not kept in git: expected on a fresh clone. The module must be
            # guarded so that a tree without it still parses; a build that installs it needs it fetched first.
            hint = "android/system/emulators/fetch.sh" if "/emulators/" in bpfile else "its area's fetch step"
            report.add("WARN", "APK not fetched", f"{module} ({bpfile}, {state}) needs {src}; run {hint}")
        else:
            report.add("WARN", "missing module source", f"{module} ({bpfile}, {state}) needs {src}, which is not present")
    return ours


def known_module_names(hypnos):
    """Names validate/known-modules.txt says lineage-24.0 defines in repositories fetch-clones.sh doesn't clone."""
    names = set(KNOWN_UPSTREAM)
    try:
        with open(os.path.join(hypnos, "tools", "gaming-lineage", "validate", "known-modules.txt")) as f:
            for line in f:
                names.update(line.split("#", 1)[0].split())
    except OSError:
        pass
    return names


# A checkout with these has the sources of (nearly) every module a product can name: a module defined nowhere in
# it does not exist. The shallow clones fetch-clones.sh makes have neither.
FULL_TREE_MARKERS = ("frameworks/base", "packages/apps", "build/soong")
# Names that start like ours are defined in this repository (validate/known-modules.txt's rule), never upstream.
OUR_MODULE_RE = re.compile(r"^(hypnos|Hypnos|cocoon|Cocoon|ThorMenu)")


def check_forbidden_names(top, hypnos, forbid, index, prod, expect_external, report):
    """A --forbid name no module defines checks nothing (a misspelling passes silently). In a full checkout that is
    an error; in the shallow clones most upstream modules are absent, so only a name close to a known one (and not
    itself known) is flagged there, as a warning."""
    known = set(index.defs) | set(prod.packages) | known_module_names(hypnos) | set(expect_external)
    for targets in index.overrides.values():
        known |= set(targets)
    full = all(os.path.isdir(os.path.join(top, d)) for d in FULL_TREE_MARKERS)
    for mod in forbid:
        if mod in known:
            continue
        if full or OUR_MODULE_RE.match(mod):   # our own modules are always here, clones or not
            where = "this checkout" if full else "this repository"
            report.add("ERROR", "forbidden module", f"--forbid {mod}: no Android.bp/Android.mk in {where} "
                                                    f"defines it, so the check tests nothing (misspelt?)")
            continue
        near = difflib.get_close_matches(mod, sorted(known), n=1, cutoff=0.85)
        if near:
            report.add("WARN", "forbidden module", f"--forbid {mod}: defined nowhere in the clones, but "
                                                   f"{near[0]} is: misspelt? (the check tests nothing as written)")
        else:
            report.add("INFO", "forbidden module", f"--forbid {mod}: not defined in the clones (its repository may "
                                                   f"not be cloned; a full checkout tells a misspelling apart)")


def mentioned_under(root, word):
    """True when some file under root has word as a whole word."""
    pat = re.compile(r"(?<![A-Za-z0-9_])" + re.escape(word) + r"(?![A-Za-z0-9_])")
    for d, _, names in os.walk(root):
        for n in names:
            try:
                with open(os.path.join(d, n), errors="replace") as f:
                    if pat.search(f.read()):
                        return True
            except OSError:
                pass
    return False


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--top", required=True, help="directory laid out like a LineageOS checkout (shallow clones)")
    ap.add_argument("--hypnos", required=True, help="this repository's root (mapped to vendor/hypnos)")
    ap.add_argument("--product-mk", default="vendor/hypnos/android/product/lineage_hypnos_thor.mk")
    ap.add_argument("--upstream-mk", default="device/ayn/odin2thor/lineage_odin2thor.mk")
    ap.add_argument("--manifest", default=None, help="local manifest to compare with the clones")
    # given more than once, the lists add up: check-product.sh passes its own --forbid before the caller's
    ap.add_argument("--expect-external", action="append", default=[],
                    help="comma-separated modules allowed to be undefined (repeatable)")
    ap.add_argument("--require", action="append", default=[],
                    help="comma-separated modules the product must install (repeatable)")
    ap.add_argument("--forbid", action="append", default=[],
                    help="comma-separated modules the product must not install (repeatable)")
    ap.add_argument("--launchers", default="hypnos=HypnosLauncher,cocoon=Cocoon",
                    help="HYPNOS_LAUNCHER value=HOME module pairs: exactly the chosen one must be installed")
    ap.add_argument("-D", action="append", default=[], help="NAME=VALUE make variable (e.g. HYPNOS_EDITION=full)")
    ap.add_argument("-v", action="store_true", help="also print informational lines")
    args = ap.parse_args(argv)
    for k in ("expect_external", "require", "forbid"):
        setattr(args, k, ",".join(getattr(args, k)))

    top = os.path.abspath(args.top)
    hypnos = os.path.abspath(args.hypnos)
    # a mistyped --top must not pass: with nothing to compare against, every upstream makefile is "not cloned"
    if not os.path.isdir(top):
        print(f"check-product: --top {top} is not a directory (fetch-clones.sh makes one)", file=sys.stderr)
        return 2
    ours = args.product_mk[len("vendor/hypnos/"):] if args.product_mk.startswith("vendor/hypnos/") else None
    if ours and not os.path.isfile(os.path.join(hypnos, ours)):
        print(f"check-product: --hypnos {hypnos} is not a HypnOS checkout (no {ours})", file=sys.stderr)
        return 2
    link = os.path.join(top, "vendor", "hypnos")
    if not os.path.exists(link):
        os.makedirs(os.path.dirname(link), exist_ok=True)
        os.symlink(hypnos, link)
    elif os.path.realpath(link) != os.path.realpath(hypnos):
        print(f"check-product: {link} exists and is not this repository", file=sys.stderr)
        return 2

    product = os.path.splitext(os.path.basename(args.product_mk))[0]
    variables = default_vars(product, "odin2thor")
    for d in args.D:
        k, eq, v = d.partition("=")
        if not eq or not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", k):   # "-D HYPNOS_EDITION" would set it to ""
            print(f"check-product: -D {d}: want NAME=VALUE", file=sys.stderr)
            return 2
        # a misspelt switch (-D HYPNOS_EDITON=full) is read by nothing: the default would be checked instead
        if k.startswith("HYPNOS_") and not mentioned_under(os.path.join(hypnos, "android"), k):
            print(f"check-product: -D {k}: no file under android/ reads it (misspelt?)", file=sys.stderr)
            return 2
        variables[k] = v
    report = Report(args.v)
    for k, v in sorted(os.environ.items()):   # HypnOS's switches come from the environment, as with "breakfast"
        if k.startswith("HYPNOS_") and k not in variables:
            variables[k] = v
            # a misspelt one (HYPNOS_EDITON=full) is read by nothing and the default is checked instead; the
            # tools' own variables (HYPNOS_SDK_DIR) are not switches but are not misspelt either
            if not (mentioned_under(os.path.join(hypnos, "android"), k) or
                    mentioned_under(os.path.join(hypnos, "tools", "gaming-lineage"), k)):
                report.add("WARN", "environment", f"{k} is set, but no file under android/ reads it (misspelt?)")

    # Variables build/make/core/envsetup.mk defines before product config (ART_APEX_JARS, ...): its plain literal
    # assignments, read without the rest of that file.
    envsetup = os.path.join(top, "build/make/core/envsetup.mk")
    if os.path.exists(envsetup):
        for _, line in logical_lines(envsetup):
            mm = ASSIGN_RE.match(line)
            if mm and mm.group(2) == ":=" and "$" not in line and mm.group(1) not in variables:
                variables[mm.group(1)] = " ".join(mm.group(3).split())

    core = [d for d in ("build/make", "vendor/lineage", os.path.dirname(args.upstream_mk))
            if os.path.isdir(os.path.join(top, d))]
    if not core:
        report.add("ERROR", "tree", f"{top} has none of build/make, vendor/lineage, "
                                    f"{os.path.dirname(args.upstream_mk)}: nothing to check the product against")
    prod = Product(top, report, variables)
    if not prod.exists(args.product_mk):
        report.add("ERROR", "missing makefile", f"{args.product_mk} does not exist")
        report.print()
        return 1
    prod.import_node(args.product_mk)

    index = ModuleIndex(top)
    index.scan(sorted(os.listdir(top)))
    index.finish()

    check_packages(prod, index, report, set(filter(None, args.expect_external.split(","))))
    check_props(prod, report)
    check_device_lines(top, args.product_mk, args.upstream_mk, report)
    if args.manifest:
        check_manifest(top, args.manifest, hypnos, report)

    # What ends up installed: PRODUCT_PACKAGES, plus "required:" closures, minus what installed modules override
    # (build/make/core/main.mk, module-overrides). Approximate: Android.mk "required" and overrides chains of
    # overridden modules are not followed.
    listed = set(prod.expand_list(args.product_mk, "PRODUCT_PACKAGES"))
    installed, todo = set(), list(listed)
    while todo:
        mod = todo.pop()
        if mod not in installed:
            installed.add(mod)
            todo += sorted(index.required.get(mod, ()))
    overridden = {}
    for mod in installed:
        for o in index.overrides.get(mod, ()):
            overridden.setdefault(o, mod)
    installed -= set(overridden)
    for mod in filter(None, args.require.split(",")):
        if mod not in installed:
            report.add("ERROR", "required module", f"{mod} is not in the product's PRODUCT_PACKAGES")
    for mod in filter(None, args.forbid.split(",")):
        if mod in installed:
            origins = ", ".join(sorted({o for o, _ in prod.packages.get(mod, ())})) or "a required: dependency"
            report.add("ERROR", "forbidden module", f"{mod} would be installed (added by {origins}; no installed "
                                                    f"module overrides it)")
        elif mod in overridden:
            report.add("INFO", "forbidden module", f"{mod} is overridden by {overridden[mod]}")
    check_bootanimation(prod, index, installed, report)
    check_forbidden_names(top, hypnos, list(filter(None, args.forbid.split(","))), index, prod,
                          set(filter(None, args.expect_external.split(","))), report)

    # The HOME app: exactly the one HYPNOS_LAUNCHER chooses (value after the product's own ?= default).
    launchers = dict(p.split("=", 1) for p in args.launchers.split(",") if "=" in p)
    if launchers:
        chosen = prod.make.get("HYPNOS_LAUNCHER").strip()
        if chosen not in launchers:
            report.add("ERROR", "launcher", f"HYPNOS_LAUNCHER is \"{chosen}\"; expected one of {', '.join(launchers)}")
        for value, module in sorted(launchers.items()):
            if value == chosen and module not in installed:
                why = "not defined anywhere" if module not in index.defs else "defined but not in PRODUCT_PACKAGES"
                report.add("ERROR", "launcher", f"HYPNOS_LAUNCHER={chosen} needs the HOME app {module} installed ({why})")
            elif value != chosen and module in installed:
                report.add("ERROR", "launcher", f"{module} is installed although HYPNOS_LAUNCHER={chosen}: two HOME "
                                                f"apps bring back the launcher chooser")
            elif value == chosen:
                report.add("INFO", "launcher", f"HYPNOS_LAUNCHER={chosen}: {module} installed")

    report.add("INFO", "read order", " -> ".join(prod.order))
    report.print()
    return 1 if report.count("ERROR") else 0


if __name__ == "__main__":
    sys.exit(main())
