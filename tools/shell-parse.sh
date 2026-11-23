#!/bin/sh
# tools/shell-parse.sh <file>...: parses each shell script with the shell its first line names, as CI's "Shell
# scripts parse" step does: bash for a #!...bash script (tools/rocknix-sideload.sh runs on the PC, where bash is
# fine), sh for everything else, including files with no #! line (they are sourced by sh scripts). Python is skipped.
# Prints each script that doesn't parse and exits 1 if any didn't.
bad=0
for f in "$@"; do
	[ -f "$f" ] || continue
	case "$(head -n 1 "$f")" in
	'#!'*python*) continue ;;
	'#!'*bash*) sh="bash" ;;
	*) sh="sh" ;;
	esac
	$sh -n "$f" || { echo "does not parse with $sh: $f"; bad=1; }
done
exit $bad
