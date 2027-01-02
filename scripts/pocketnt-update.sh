#!/usr/bin/env sh
set -eu

REPO_DIR="${POCKETNT_REPO:-$HOME/pocketnt-lab}"
ARCHIVE="${POCKETNT_ARCHIVE:-$HOME/pocketnt-artifacts-closeout-20270101-214433.tar.gz}"
NOTE_HOME="${POCKETNT_NOTE_HOME:-$HOME/pocketnt-pr-note.md}"
NOTE_DL="/sdcard/Download/pocketnt-pr-note.md"

echo "== pocketnt-lab status =="
git -C "$REPO_DIR" rev-parse --short HEAD
git -C "$REPO_DIR" status -s

echo "== receipts =="
for f in "$ARCHIVE" "$NOTE_HOME" "$NOTE_DL"; do
  if [ -e "$f" ]; then
    ls -lh "$f"
  else
    echo "MISSING: $f"
  fi
done

echo "== gates =="
echo "Verified: 7/12 (2, 3, 6, 7, 8, 9, 12)"
echo "Deferred: 1, 4, 5, 10, 11 (requires 16 KB/target host or formal waiver)"
