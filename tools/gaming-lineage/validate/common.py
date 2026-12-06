"""Shared helpers for the validator's checks: reporting, the repository and cache paths, file walking."""
import os
import subprocess
import sys

COUNTS = {"ERROR": 0, "WARN": 0}


def report(level, check, path, line, msg):
    """level ERROR fails run.sh, WARN is printed only."""
    COUNTS[level] += 1
    where = path if not line else "%s:%s" % (path, line)
    print("%-5s [%s] %s: %s" % (level, check, where, msg))


def error(check, path, line, msg):
    report("ERROR", check, path, line, msg)


def warn(check, path, line, msg):
    report("WARN", check, path, line, msg)


def done(check):
    e, w = COUNTS["ERROR"], COUNTS["WARN"]
    print("[%s] %d error(s), %d warning(s)" % (check, e, w))
    sys.exit(1 if e else 0)


def repo_root():
    return os.environ["GL_REPO"]


def cache():
    return os.environ["GL_CACHE"]


def upstream(name, *parts):
    return os.path.join(cache(), "src", name, *parts)


def rel(path):
    return os.path.relpath(path, repo_root())


# Directories (relative to the repository) whose files belong to the LineageOS route; everything the validator
# walks is under these.
SCOPE = ["android", "tools/gaming-lineage", "docs/gaming-lineage", ".github"]
SKIP_DIRS = {".git", "build", ".gradle", "node_modules", "apks", "prebuilt", "out", "__pycache__"}


def tracked_files():
    """The repository's files under SCOPE: git's tracked + untracked-but-not-ignored (so a check sees new work)."""
    root = repo_root()
    try:
        out = subprocess.run(["git", "-C", root, "ls-files", "-co", "--exclude-standard", "--"] + SCOPE,
                             check=True, capture_output=True, text=True).stdout
        files = [os.path.join(root, f) for f in out.splitlines() if f]
    except (subprocess.CalledProcessError, FileNotFoundError):
        files = []
        for top in SCOPE:
            for d, dirs, names in os.walk(os.path.join(root, top)):
                dirs[:] = [x for x in dirs if x not in SKIP_DIRS]
                files += [os.path.join(d, n) for n in names]
    return sorted(f for f in files if os.path.isfile(f))


def files_named(pred, top="android"):
    base = os.path.join(repo_root(), top).rstrip(os.sep) + os.sep
    return [f for f in tracked_files() if f.startswith(base) and pred(f)]


def is_ignored(path):
    r = subprocess.run(["git", "-C", repo_root(), "check-ignore", "-q", path], capture_output=True)
    if r.returncode in (0, 1):
        return r.returncode == 0
    # not a git checkout (an exported tree): read the .gitignore files on the way down, simply
    import fnmatch
    root = repo_root()
    relp = os.path.relpath(path, root)
    d = os.path.dirname(path)
    while True:
        gi = os.path.join(d, ".gitignore")
        if os.path.isfile(gi):
            sub = os.path.relpath(path, d)
            for pat in open(gi, errors="replace").read().split("\n"):
                pat = pat.strip()
                if not pat or pat.startswith("#") or pat.startswith("!"):
                    continue
                p = pat.strip("/")
                if fnmatch.fnmatch(sub, p) or fnmatch.fnmatch(sub, p + "/*") or \
                        fnmatch.fnmatch(os.path.basename(path), p) or sub.startswith(p + "/"):
                    return True
        if os.path.normpath(d) == os.path.normpath(root) or len(d) <= len(root):
            break
        d = os.path.dirname(d)
    return relp.startswith(".git/")
