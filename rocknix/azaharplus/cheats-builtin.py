#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""AzaharPlus' built-in 3DS cheat list as a file for BananaOS' Cheats page.

AzaharPlus (GPL-3.0) compiles a list of Gateway cheats per title into its binary: `cheats_json` in
src/core/cheats/gateway_cheat.cpp, a JSON text in a C string, {"<title ID>": [[name, [code lines], [notes]], ...]}.
AzaharPlus offers those for a game beside its cheat file; banana-cheats lists them the same way, so it needs the same
list: this copies it out of the source the binary was built from, into the bundle (share/cheats-builtin.json, read on
the Thor at /storage/azaharplus/share/cheats-builtin.json).

usage: cheats-builtin.py <AzaharPlus source> <out.json>"""
import json
import os
import re
import sys


def c_strings(text, at):
    """the C string literals from at on, joined, until the call's ')' (escapes decoded as C does for these)"""
    out, i = [], at
    while i < len(text):
        while i < len(text) and text[i] in ' \t\r\n':
            i += 1
        if i >= len(text) or text[i] != '"':
            break
        i += 1
        buf = []
        while text[i] != '"':
            ch = text[i]
            if ch == '\\':
                nx = text[i + 1]
                simple = {'n': '\n', 't': '\t', 'r': '\r', '"': '"', '\\': '\\', "'": "'", '0': '\0'}
                if nx == 'x':
                    m = re.match(r'[0-9A-Fa-f]{1,2}', text[i + 2:])
                    buf.append(chr(int(m.group(0), 16)))
                    i += 2 + len(m.group(0))
                    continue
                buf.append(simple.get(nx, nx))
                i += 2
                continue
            buf.append(ch)
            i += 1
        i += 1
        out.append(''.join(buf))
    return ''.join(out)


def main(a):
    if len(a) != 2:
        sys.exit(__doc__)
    src = os.path.join(a[0], 'src/core/cheats/gateway_cheat.cpp')
    text = open(src, encoding='utf-8', errors='surrogateescape').read()
    m = re.search(r'cheats_json\s*=\s*nlohmann::json::parse\(', text)
    if not m:
        sys.exit('cheats-builtin: no cheats_json in ' + src)
    raw = c_strings(text, m.end())
    # (the C string is the file's bytes: UTF-8 underneath)
    raw = raw.encode('utf-8', errors='surrogateescape').decode('utf-8', errors='replace')
    data = json.loads(raw)
    if not isinstance(data, dict) or not all(re.fullmatch(r'[0-9A-Fa-f]{16}', k) for k in data):
        sys.exit('cheats-builtin: not a list of titles')
    tmp = a[1] + '.new'
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(data, f, ensure_ascii=False, separators=(',', ':'))
    os.replace(tmp, a[1])
    print('cheats-builtin: %d titles, %d cheats' % (len(data), sum(len(v) for v in data.values())))


if __name__ == '__main__':
    main(sys.argv[1:])
