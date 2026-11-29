#!/bin/sh
# cleanup.sh <rom basename>...   (runs ON the Thor) - removes the stress ROMs from the owner's library after a sweep:
# the files in /storage/roms/*/ (and their saves/states), their lines in the menu's playstats.tsv and RetroAchievements
# hash cache (both backed up first to /storage/stress/bak-<date>/, nothing else in them changed), and any per-game keys
# in ROCKNIX's system.cfg. Prints what it removed.
BD=/storage/.config/banana-data/banana; CFG=/storage/.config/system/configs/system.cfg
K=/storage/stress/bak-$(date +%Y%m%d-%H%M%S); mkdir -p "$K"
cp "$BD/playstats.tsv" "$BD/ra/hashes.tsv" "$CFG" "$K/" 2>/dev/null
for b in "$@"; do
  n=${b%.*}
  for f in /storage/roms/*/"$b" /storage/roms/*/"$n".* /storage/roms/savestates/*/"$n".*; do [ -e "$f" ] && { echo "removed $f"; rm -f "$f"; }; done
  for t in "$BD/playstats.tsv" "$BD/ra/hashes.tsv"; do
    [ -f "$t" ] || continue
    c=$(grep -cF "/$b	" "$t"); [ "$c" -gt 0 ] || c=$(grep -cF "$b" "$t")
    if [ "$c" -gt 0 ]; then grep -vF "$b" "$t" > "$t.new" && mv "$t.new" "$t"; echo "removed $c line(s) for $b from $t"; fi
  done
  c=$(grep -cF "[\"$b\"]" "$CFG"); [ "$c" -gt 0 ] && { grep -vF "[\"$b\"]" "$CFG" > "$CFG.new" && mv "$CFG.new" "$CFG"; echo "removed $c key(s) for $b from system.cfg"; }
done
echo "backups: $K"
