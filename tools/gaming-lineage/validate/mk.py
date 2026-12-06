"""A small reader for the Make subset product and module makefiles use: variable assignments (=, :=, +=, ?=) with
backslash continuations, conditionals (each assignment remembers which branch of which conditional it sits in, so
values in mutually exclusive branches are not compared), define/endef blocks (skipped), include/inherit-product.
Nothing is evaluated: values are compared as written."""
import os
import re

ASSIGN = re.compile(r"^\s*(?:export\s+|override\s+)?([A-Za-z0-9_.\-$()]+)\s*(\+=|:=|\?=|=|::=)\s*(.*)$")
COND = re.compile(r"^\s*(ifeq|ifneq|ifdef|ifndef)\b(.*)$")
INHERIT = re.compile(r"\$\(call\s+inherit-product(?:-if-exists)?\s*,\s*([^)]+?)\s*\)")
INCLUDE = re.compile(r"^\s*-?include\s+(\S+)")


class Assignment:
    def __init__(self, path, line, var, op, value, branch):
        self.path, self.line, self.var, self.op, self.value, self.branch = path, line, var, op, value, branch

    def words(self):
        return self.value.split()


def logical_lines(path):
    """(first line number, text) with continuations joined and comments dropped."""
    out, buf, start = [], "", 0
    with open(path, errors="replace") as f:
        for n, raw in enumerate(f, 1):
            line = raw.rstrip("\n")
            if not buf:
                start = n
            if line.endswith("\\"):
                buf += line[:-1] + " "
                continue
            buf += line
            text = buf
            buf = ""
            # a '#' starts a comment unless escaped
            m = re.search(r"(?<!\\)#", text)
            if m:
                text = text[:m.start()]
            out.append((start, text))
    if buf:
        out.append((start, buf))
    return out


def parse(path, structural=None):
    """Assignments and include targets of one makefile. structural(path, line, msg) is told about unbalanced
    conditionals and define blocks."""
    assigns, includes = [], []
    stack = []  # [(cond id, branch index)]
    cond_id = [0]
    in_define = None
    for n, text in logical_lines(path):
        s = text.strip()
        if in_define is not None:
            if re.match(r"^endef\b", s):
                in_define = None
            continue
        if not s:
            continue
        if re.match(r"^define\b", s):
            in_define = n
            continue
        if re.match(r"^endef\b", s):
            if structural:
                structural(path, n, "endef without define")
            continue
        m = COND.match(s)
        if m:
            cond_id[0] += 1
            stack.append((path + "#" + str(cond_id[0]), 0))
            continue
        if re.match(r"^else\b", s):
            if not stack:
                if structural:
                    structural(path, n, "else without if")
                continue
            cid, b = stack.pop()
            stack.append((cid, b + 1))
            # "else ifeq ..." stays one conditional with one more branch
            continue
        if re.match(r"^endif\b", s):
            if not stack:
                if structural:
                    structural(path, n, "endif without if")
                continue
            stack.pop()
            continue
        for im in INHERIT.finditer(s):
            includes.append((n, im.group(1).strip(), "inherit"))
        im = INCLUDE.match(s)
        if im:
            includes.append((n, im.group(1), "include"))
            continue
        am = ASSIGN.match(text)
        if am and not s.startswith("$(call") and not s.startswith("$(eval"):
            assigns.append(Assignment(path, n, am.group(1), am.group(2), am.group(3).strip(), tuple(stack)))
    if structural:
        if stack:
            structural(path, 0, "%d conditional(s) not closed by endif" % len(stack))
        if in_define is not None:
            structural(path, in_define, "define without endef")
    return assigns, includes


def compatible(b1, b2):
    """False when two assignments sit in different branches of the same conditional."""
    d1 = dict(b1)
    for cid, br in b2:
        if cid in d1 and d1[cid] != br:
            return False
    return True


def continuation_problems(path):
    """Lines ending in a backslash followed by spaces (Make then does NOT continue the line) and a continuation
    into a blank line at the end of a list (the next assignment is swallowed into the value)."""
    probs = []
    lines = open(path, errors="replace").read().split("\n")
    for i, line in enumerate(lines, 1):
        if re.search(r"\\[ \t]+$", line):
            probs.append((i, "backslash followed by whitespace: the line does not continue"))
        if line.rstrip().endswith("\\") and not line.lstrip().startswith("#"):
            nxt = lines[i] if i < len(lines) else ""
            if not nxt.strip() and i < len(lines):
                probs.append((i, "continuation into a blank line"))
            elif re.match(r"^\s*[A-Z_][A-Z0-9_]*\s*(\+=|:=|\?=|=)", nxt):
                probs.append((i, "continuation runs into the next assignment (%s)" % nxt.strip()[:40]))
    return probs
