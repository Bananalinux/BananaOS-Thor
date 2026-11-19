#!/bin/bash
# batch.sh <list file>: runs thor-stress.sh for each line "<name> <system> <emulator/core|-> <rom> <seconds> [mango exes]"
# (words with "=" in [mango exes] are environment for the run instead: PEEK=..., FPSOSD=1, OVR=...)
# one after the other (each run holds the panel lock only for itself). A busy device (a game the owner started, another
# agent's run) is waited for (5 min max); top-panel DSI errors stop the batch.
D=$(cd "$(dirname "$0")" && pwd); R=${ROMS:-$HOME/Projects/thor-rocknix/stress-2026-11-19/roms}
while read -r name sys emu rom sec mango; do
  case $name in ''|\#*) continue;; esac
  envs=(); m=""; for w in $mango; do case $w in *=*) envs+=("$w");; *) m="$m $w";; esac; done
  for try in 1 2 3 4 5 6 7 8 9 10; do
    [ "$emu" = - ] && e= || e=$emu
    env "${envs[@]}" EMU=$e KEEP=1 LAUNCH=${LAUNCH:-auto} "$D/thor-stress.sh" "$sys" "$R/$rom" "$sec" "$name" $m > "/tmp/batch-$name.log" 2>&1 < /dev/null
    tail -12 "/tmp/batch-$name.log"
    grep -q "^BUSY" "/tmp/batch-$name.log" || break
    echo "busy, waiting 30 s"; sleep 30
  done
  grep -q "top panel has DSI errors\|dsi_after=[1-9]" "/tmp/batch-$name.log" && { echo "DSI ERRORS: stopping the batch"; exit 1; }
  # a run that didn't end with its DSI check (ssh cut, device rebooted, gate refused) stops the batch too
  grep -q "dsi_after=0" "/tmp/batch-$name.log" || { echo "RUN DID NOT FINISH CLEANLY (no dsi_after=0): stopping the batch"; exit 1; }
  echo "=== done $name"
done < "$1"
