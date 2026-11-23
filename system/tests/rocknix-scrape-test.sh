#!/bin/sh
# usr/libexec/banana/rocknix-scrape on stand-ins: offered only on ROCKNIX's route with its EmulationStation there; start
# hands over through one systemd-run unit that stops the menu, runs EmulationStation and starts the menu again, also
# when EmulationStation fails.
cd "$(dirname "$0")/../.." || exit 1
X=$PWD/system/rootfs/usr/libexec/banana/rocknix-scrape
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL rocknix-scrape: $*"; fail=1; }
mkdir -p "$T/bin"
printf 'HW_SERVICES=systemd\n' > "$T/hw.conf"; : > "$T/hw-own.conf"
printf '#!/bin/sh\necho "es" >> "%s/log"\nexit ${FAKE_ES_EXIT:-0}\n' "$T" > "$T/start_es.sh"; chmod +x "$T/start_es.sh"
# systemd-run's stand-in: its options logged, the command after -- run with a systemctl that logs
printf '#!/bin/sh\necho "systemctl $*" >> "%s/log"\n' "$T" > "$T/bin/systemctl"
# (and, as systemd does, the unit's ExecStopPost after the command, whatever its exit status; /usr/bin/systemctl there
# is the stand-in here)
cat > "$T/bin/systemd-run" <<SH
#!/bin/sh
echo "systemd-run \$*" >> "$T/log"
post=
while [ \$# -gt 0 ] && [ "\$1" != -- ]; do case \$1 in ExecStopPost=*) post=\${1#ExecStopPost=} ;; esac; shift; done; shift
PATH="$T/bin:\$PATH" "\$@"
[ -n "\$post" ] && PATH="$T/bin:\$PATH" sh -c "\$(echo "\$post" | sed 's|^/usr/bin/systemctl|systemctl|')"
exit 0
SH
chmod +x "$T/bin/"*
mkdir -p "$T/escfg"
rs() { env BANANA_ES_CONFIG="$T/escfg" BANANA_HW_CONF="${HWC:-$T/hw.conf}" BANANA_START_ES="${ESX:-$T/start_es.sh}" BANANA_SYSTEMD_RUN="$T/bin/systemd-run" sh "$X" "$@"; }
[ "$(rs caps)" = es ] || bad "caps on ROCKNIX: '$(rs caps)'"
[ -z "$(HWC=$T/hw-own.conf rs caps)" ] || bad "caps on BananaOS's own image"
[ -z "$(ESX=$T/none rs caps)" ] || bad "caps without EmulationStation"
: > "$T/log"; rs start || bad "start failed"
grep -q '^systemd-run --unit=banana-es-scrape .* -- /bin/sh -c ' "$T/log" || bad "not started as a unit of its own: $(tr '\n' '|' < "$T/log")"
[ "$(grep -v '^systemd-run' "$T/log" | tr '\n' '|')" = "systemctl stop bananasway.service|es|systemctl --no-block start bananasway.service|" ] ||
    bad "the hand-over's order: $(grep -v '^systemd-run' "$T/log" | tr '\n' '|')"
: > "$T/log"; FAKE_ES_EXIT=1 rs start
grep -qx "systemctl --no-block start bananasway.service" "$T/log" || bad "the menu isn't started again after EmulationStation failed: $(tr '\n' '|' < "$T/log")"
: > "$T/log"; HWC=$T/hw-own.conf rs start 2>/dev/null && bad "start on BananaOS's own image said yes"
[ -s "$T/log" ] && bad "start on BananaOS's own image ran something"
# an emptied list of the owner's own systems is put aside (EmulationStation finds no system at all with it); one with
# a system in it is left
printf '<systemList>\n\t</systemList>\n' > "$T/escfg/es_systems_custom.cfg"; rs start
[ ! -e "$T/escfg/es_systems_custom.cfg" ] && [ -f "$T/escfg/es_systems_custom.cfg.empty" ] || bad "an empty es_systems_custom.cfg wasn't put aside"
printf '<systemList><system><name>x</name></system></systemList>\n' > "$T/escfg/es_systems_custom.cfg"; rs start
[ -f "$T/escfg/es_systems_custom.cfg" ] || bad "the owner's own systems list was taken away"
[ $fail = 0 ] && echo "rocknix-scrape: all checks passed"
exit $fail
