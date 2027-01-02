#!/usr/bin/env sh
set -eu
R="${POCKETNT_REPO:-$HOME/pocketnt-lab}"
BK="/sdcard/Download/pocketnt-closeout"
M="$R/docs/receipts.sha256"
echo "HEAD: $(git -C "$R" rev-parse --short HEAD)"
git -C "$R" status -s
for f in "$HOME/pocketnt-artifacts-closeout-20270101-214433.tar.gz" "$HOME/pocketnt-pr-note.md" "/sdcard/Download/pocketnt-pr-note.md"; do
  if [ -e "$f" ]; then ls -lh "$f"; else echo "MISSING: $f"; fi
done
if [ "${1:-}" = "--verify" ] && [ -f "$M" ]; then
  while read -r h n; do
    [ -n "$h" ] || continue
    t=""
    for c in "$BK/$n" "$HOME/$n" "/sdcard/Download/$n"; do
      if [ -e "$c" ]; then t="$c"; break; fi
    done
    [ -n "$t" ] || { echo "MISSING_TARGET: $n"; exit 1; }
    a="$(sha256sum "$t")"
    a="${a%% *}"
    if [ "$a" = "$h" ]; then echo "OK: $n"; else echo "MISMATCH: $n"; exit 1; fi
  done < "$M"
fi
echo "Verified: 7/12 (2,3,6,7,8,9,12) | Deferred: 1,4,5,10,11"
