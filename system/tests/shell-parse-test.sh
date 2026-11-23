#!/bin/sh
# tools/shell-parse.sh (CI's "Shell scripts parse" step): a bash script parses with bash, a #!/bin/sh script with
# sh (a bashism there still fails), a script with no #! line with sh, Python is skipped; and every script CI names
# parses today.
HERE=$(cd "$(dirname "$0")/../.." && pwd)
X=$HERE/tools/shell-parse.sh
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL shell-parse: $*"; fail=1; }
printf '#!/usr/bin/env bash\na=(1 2); echo "${a[@]}"\n' > "$T/b.sh"
printf '#!/bin/sh\necho ok\n' > "$T/s.sh"
printf '# sourced\nf() { echo x; }\n' > "$T/src"
printf '#!/usr/bin/env python3\nif x:\n  print(1)\n' > "$T/p.py"
printf '#!/bin/sh\nif then fi (\n' > "$T/broken.sh"
sh "$X" "$T/b.sh" "$T/s.sh" "$T/src" "$T/p.py" "$T/missing" >/dev/null 2>&1 || bad "a good set failed: $(sh "$X" "$T/b.sh" "$T/s.sh" "$T/src" "$T/p.py" 2>&1)"
sh "$X" "$T/s.sh" "$T/broken.sh" >/dev/null 2>&1 && bad "a broken sh script passed"
if [ "$(readlink -f /bin/sh)" != "$(command -v bash)" ]; then
	cp "$T/b.sh" "$T/bashism.sh"; sed -i '1s,.*,#!/bin/sh,' "$T/bashism.sh"
	sh "$X" "$T/bashism.sh" >/dev/null 2>&1 && bad "a bash array in a #!/bin/sh script passed"
fi
cd "$HERE" || exit 1
# shellcheck disable=SC2046 # the globs CI names, expanded here as there
set -- $(sed -n '/name: Shell scripts parse/,/run:/s/.*run: sh tools\/shell-parse.sh \(.*\) && .*/\1/p' .github/workflows/ci.yml)
[ $# -gt 3 ] || bad "CI's step doesn't run tools/shell-parse.sh over its scripts"
sh "$X" "$@" || bad "a script CI checks doesn't parse"
[ $fail = 0 ] && echo "shell-parse: all checks passed"
exit $fail
