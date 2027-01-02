#!/usr/bin/env bash
# PocketNT Lab Mars agent-complete runner: runs repo/script hygiene checks,
# verifies the v0.3.2-alpha APK checksum, runs scripts/mars-finish.sh, optionally
# calls an external coding agent for unchecked checklist items, audits M3
# markers, and optionally commits the checklist change. It never fakes device
# logs; S22 gates stay false until scripts/mars-finish.sh proves them.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="${MARS_REPO_DIR:-$(cd "$SCRIPT_DIR/.." && pwd)}"
LOG_DIR="${POCKETNT_LOG_DIR:-$REPO_DIR/logs}"
CHECKLIST_FILE="${POCKETNT_CHECKLIST_FILE:-$REPO_DIR/docs/pocketnt-game-readiness-checklist.json}"
APK_PATH="${POCKETNT_APK_PATH:-$HOME/pocketnt-lab-v0.3.2-alpha-arm64-v8a-prerelease.apk}"
APK_SHA_EXPECTED="aeee4493b9eeb0cb760d80829c0918cf7e9407b950a22b9a6b015f9f49793a1c"
AGENT_CMD="${MARS_AGENT_CMD:-}" # e.g. 'codex exec' or 'claude -p' (optional)
AUTO_COMMIT_CHECKLIST="${MARS_AUTO_COMMIT_CHECKLIST:-0}"
TS="$(date -u +%Y%m%d-%H%M%S)"
RUN_LOG="$LOG_DIR/mars-agent-complete-$TS.log"

mkdir -p "$LOG_DIR"
exec > >(tee -a "$RUN_LOG") 2>&1

echo "=== [1/5] Repo & Script Hygiene ==="
git -C "$REPO_DIR" status --porcelain
if [ -x "$REPO_DIR/tests/ci-check.sh" ]; then
  (cd "$REPO_DIR" && ./tests/ci-check.sh modes)
fi
if [ -x "$REPO_DIR/scripts/mars-finish.sh" ]; then
  bash -n "$REPO_DIR/scripts/mars-finish.sh"
fi

echo "=== [2/5] APK Checksum Verify ==="
APK_SHA_OK=0
if [ -f "$APK_PATH" ]; then
  ACTUAL_SHA="$(sha256sum "$APK_PATH" | awk '{print $1}')"
  echo "APK_SHA=$ACTUAL_SHA"
  if [ "$ACTUAL_SHA" = "$APK_SHA_EXPECTED" ]; then
    APK_SHA_OK=1
  else
    echo "WARN: APK SHA mismatch (expected $APK_SHA_EXPECTED)"
  fi
else
  echo "WARN: APK missing at $APK_PATH"
fi
echo "APK_SHA_OK=$APK_SHA_OK"

echo "=== [3/5] Run Existing Finish Script (Device/Host Probe + M3) ==="
set +e
MARS_REPO_DIR="$REPO_DIR" \
  POCKETNT_LOG_DIR="$LOG_DIR" \
  POCKETNT_CHECKLIST_FILE="$CHECKLIST_FILE" \
  POCKETNT_APK_PATH="$APK_PATH" \
  "$REPO_DIR/scripts/mars-finish.sh"
FINISH_RC=$?
set -e
echo "MARS_FINISH_RC=$FINISH_RC"

echo "=== [4/5] Optional Coding-Agent Pass for Unchecked Items (2-10) ==="
MISSING_IDS="$(python3 - "$CHECKLIST_FILE" <<'PY'
import json, sys
try:
    data = json.load(open(sys.argv[1], encoding="utf-8"))
    items = data.get("items", []) if isinstance(data, dict) else data
    open_ids = [str(i.get("id")) for i in items if not i.get("checked")]
    print(",".join(open_ids))
except Exception:
    print("")
PY
)"
echo "OPEN_CHECKLIST_IDS=${MISSING_IDS:-unknown}"

if [ -n "$AGENT_CMD" ] && [ -n "$MISSING_IDS" ]; then
  PROMPT="In $REPO_DIR, inspect docs/pocketnt-game-readiness-checklist.json and implement/wire the remaining PocketNT items ($MISSING_IDS) with real tests. Do NOT fake S22 hardware logs or mark items 1, 5, or 11 checked without real device/log proof. Summarize exact files changed and remaining blockers."
  set +e
  bash -lc "$AGENT_CMD $(printf '%q' "$PROMPT")"
  AGENT_RC=$?
  set -e
  echo "AGENT_RC=$AGENT_RC"
else
  echo "AGENT_SKIPPED (set MARS_AGENT_CMD to invoke an external coding agent)"
fi

echo "=== [5/5] Marker Audit & Optional Checklist Commit ==="
M3_DIR="${POCKETNT_M3_DIR:-$HOME/pocketnt-m3/logs}"
if [ -d "$M3_DIR" ]; then
  grep -rnE 'POCKETNT_M3_OK_(X64|I386)' "$M3_DIR" || echo "NO_M3_MARKERS_FOUND"
else
  echo "M3_LOG_DIR_MISSING=$M3_DIR"
fi
echo "PAGESIZE=$(getconf PAGESIZE 2>/dev/null || echo unknown) APK_SHA_OK=$APK_SHA_OK LOG=$RUN_LOG"

if [ "$AUTO_COMMIT_CHECKLIST" = "1" ] && [ -f "$CHECKLIST_FILE" ]; then
  CHECKLIST_ABS="$(cd "$(dirname "$CHECKLIST_FILE")" && pwd)/$(basename "$CHECKLIST_FILE")"
  case "$CHECKLIST_ABS" in
    "$REPO_DIR"/*)
      CHECKLIST_REL="${CHECKLIST_ABS#"$REPO_DIR"/}"
      if [ -n "$(git -C "$REPO_DIR" status --porcelain -- "$CHECKLIST_REL")" ]; then
        git -C "$REPO_DIR" add -- "$CHECKLIST_REL"
        git -C "$REPO_DIR" commit -m "Update PocketNT checklist from mars-agent-complete ($TS)"
        echo "CHECKLIST_COMMITTED=OK path=$CHECKLIST_REL"
      else
        echo "CHECKLIST_COMMITTED=SKIPPED (no change to $CHECKLIST_REL)"
      fi
      ;;
    *)
      echo "CHECKLIST_COMMITTED=SKIPPED (outside repo: $CHECKLIST_ABS)"
      ;;
  esac
fi
