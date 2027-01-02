#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="${MARS_REPO_DIR:-$(cd "$SCRIPT_DIR/.." && pwd)}"
LOG_DIR="${MARS_LOG_DIR:-$REPO_DIR/logs}"
CHECKLIST_FILE="$REPO_DIR/docs/pocketnt-game-readiness-checklist.json"
TS="$(date -u +%Y%m%d-%H%M%S)"
REPORT="$LOG_DIR/mars-master-$TS.log"

ARM64_EXE="${MARS_TEST_ARM64_EXE:-}"
X64_EXE="${MARS_TEST_X64_EXE:-}"
ARM64_EXPECT="${MARS_TEST_ARM64_EXPECT:-}"
POCKETNT_ARM64_BIN="${POCKETNT_ARM64_BIN:-$HOME/pocketnt-arm64}"
MARS_BOX64_BIN="${MARS_BOX64_BIN:-$(command -v box64 || true)}"
MARS_WINE_BIN="${MARS_WINE_BIN:-$(command -v wine || true)}"
MARS_VK_ICD_DIR="${MARS_VK_ICD_DIR:-/data/data/com.termux/files/usr/share/vulkan/icd.d}"
AUTO_STAGE="${MARS_AUTO_STAGE:-1}"

mkdir -p "$LOG_DIR"
exec > >(tee -a "$REPORT") 2>&1

echo "=== [1/5] Git & Hygiene Audit ==="
git -C "$REPO_DIR" fetch origin main --quiet || echo "WARN: fetch origin main failed"
HEAD_SHA="$(git -C "$REPO_DIR" rev-parse HEAD)"
ORIGIN_SHA="$(git -C "$REPO_DIR" rev-parse origin/main)"
COUNTS="$(git -C "$REPO_DIR" rev-list --left-right --count origin/main...HEAD)"
echo "HEAD=$HEAD_SHA ORIGIN=$ORIGIN_SHA COUNTS(behind ahead)=$COUNTS"
test "$HEAD_SHA" = "$ORIGIN_SHA"
STATUS_OUT="$(git -C "$REPO_DIR" status --porcelain)"
if [ -z "$STATUS_OUT" ]; then
  echo "TREE=CLEAN"
else
  echo "TREE=DIRTY"
fi
# The auto-staged checklist from an earlier run is allowed.
OTHER_DIRTY="$(printf '%s\n' "$STATUS_OUT" | grep -vE '^.. docs/pocketnt-game-readiness-checklist\.json$' || true)"
if [ -n "$OTHER_DIRTY" ]; then
  printf '%s\n' "$OTHER_DIRTY"
  exit 1
fi
test ! -f "$REPO_DIR/fix-hidden-failures.sh" || { echo "WARN: fix-hidden-failures.sh still exists" >&2; exit 1; }

echo "=== [2/5] Device Page Size & Vulkan ICD Probe ==="
PAGESIZE="$(getconf PAGESIZE || true)"
echo "PAGESIZE=${PAGESIZE:-unknown}"
ICD_DIRS=("/vendor/etc/vulkan/icd.d" "$MARS_VK_ICD_DIR" "/usr/share/vulkan/icd.d")
ICD_FOUND=0
for d in "${ICD_DIRS[@]}"; do
  if [ -d "$d" ]; then
    echo "ICD_DIR=$d"
    ls -la "$d" || true
    for icd_json in "$d"/*.json; do
      if [ -r "$icd_json" ]; then
        echo "ICD_FILE=$icd_json"
        ICD_FOUND=1
      fi
    done
  fi
done
env | grep -E '^(POCKETNT_|MARS_|VK_|BOX64_|WINE|LD_PRELOAD)' || echo "NO_RUNTIME_ENV_OVERRIDES"

echo "=== [3/5] PE Router Guard & Binary Checks ==="
ROUTER="$REPO_DIR/scripts/mars-launch-exe.sh"
test -x "$ROUTER"
set +e
GUARD_OUT="$("$ROUTER" 2>&1)"
GUARD_RC=$?
set -e
if [ -n "$GUARD_OUT" ]; then
  printf '%s\n' "$GUARD_OUT"
fi
echo "GUARD_EXIT=$GUARD_RC"
test "$GUARD_RC" -eq 1

ARM64_RC=1; ARM64_OUT=""

run_router_case() {
  local label="$1" exe="$2" out="" rc=1
  if [ -n "$exe" ] && [ -f "$exe" ]; then
    set +e
    # Capture stdout only; stderr stays on the terminal/log.
    out="$(POCKETNT_ARM64_BIN="$POCKETNT_ARM64_BIN" \
      MARS_BOX64_BIN="$MARS_BOX64_BIN" \
      MARS_WINE_BIN="$MARS_WINE_BIN" \
      "$ROUTER" "$exe")"
    rc=$?
    set -e
    if [ -n "$out" ]; then
      printf '%s\n' "$out"
    fi
    echo "$label EXIT=$rc"
  else
    echo "$label SKIPPED (missing binary: ${exe:-<unset>})"
  fi
  if [ "$label" = "ARM64_EXE" ]; then
    ARM64_RC="$rc"; ARM64_OUT="$out"
  fi
}

run_router_case "ARM64_EXE" "$ARM64_EXE"
run_router_case "X64_EXE" "$X64_EXE"

# True only when the ARM64 engine exited 0 and printed the expected stdout.
ARM64_STDOUT_OK=0
if [ "$ARM64_RC" -eq 0 ] && [ -n "$ARM64_EXPECT" ]; then
  ARM64_RUNNER_OUT="$(awk '!/^\[mars-router\] /' <<< "$ARM64_OUT")"
  if grep -Fq -- "$ARM64_EXPECT" <<< "$ARM64_RUNNER_OUT"; then
    ARM64_STDOUT_OK=1
  fi
fi

echo "=== [4/5] Readiness Gates & Atomic Checklist Update ==="
ITEM1_READY=0; ITEM5_READY=0; ITEM11_REAL=0
[ "${PAGESIZE:-0}" -eq 16384 ] && [ "$ICD_FOUND" -eq 1 ] && ITEM1_READY=1
ICD_ENV_FILES="${VK_ICD_FILENAMES:-${VK_DRIVER_FILES:-}}"
if [ -n "$ICD_ENV_FILES" ]; then
  IFS=':' read -r -a ICD_ENV_LIST <<< "$ICD_ENV_FILES"
  ICD_ENV_SEEN=0; ICD_ENV_ALL_OK=1
  for icd_file in "${ICD_ENV_LIST[@]}"; do
    [ -n "$icd_file" ] || continue
    ICD_ENV_SEEN=1
    if [ -f "$icd_file" ]; then
      echo "ICD_ENV_FILE_OK=$icd_file"
    else
      echo "ICD_ENV_FILE_MISSING=$icd_file"
      ICD_ENV_ALL_OK=0
    fi
  done
  [ "$ICD_ENV_SEEN" -eq 1 ] && [ "$ICD_ENV_ALL_OK" -eq 1 ] && ITEM5_READY=1
fi
[ -n "$ARM64_EXE" ] && [ -f "$ARM64_EXE" ] && [ -x "$POCKETNT_ARM64_BIN" ] \
  && [ "$ARM64_RC" -eq 0 ] && [ "$ARM64_STDOUT_OK" -eq 1 ] && ITEM11_REAL=1
echo "GATE item1_16kb_icd=$ITEM1_READY item5_icd_env=$ITEM5_READY item11_real_arm64=$ITEM11_REAL report=$REPORT"

CHECKLIST_CHANGED=0
if [ -f "$CHECKLIST_FILE" ]; then
  BEFORE_HASH="$(sha256sum "$CHECKLIST_FILE" | awk '{print $1}')"
  python3 - "$CHECKLIST_FILE" "$ITEM1_READY" "$ITEM5_READY" "$ITEM11_REAL" "$REPORT" <<'PY'
import json, os, sys, tempfile

path, g1, g5, g11, report = sys.argv[1:]
gates = {
    "1": (g1 == "1", f"Verified on-device (16KB + ICD) in {report}"),
    "5": (g5 == "1", f"Verified on-device ICD loader in {report}"),
    "11": (g11 == "1", f"Verified real ARM64 binary launch in {report}"),
}
active = {k: note for k, (ok, note) in gates.items() if ok}
if not active:
    print("CHECKLIST_SKIPPED (no device gates passed)")
    sys.exit(0)

with open(path, "r", encoding="utf-8") as f:
    data = json.load(f)

items = data.get("items") if isinstance(data, dict) else data
if not isinstance(items, list):
    raise SystemExit("Unsupported checklist JSON structure")

updated = []
for item in items:
    if not isinstance(item, dict):
        continue
    item_id = str(item.get("id", ""))
    if item_id in active:
        item["checked"] = True
        sublines = item.get("sublines")
        if not isinstance(sublines, list):
            sublines = []
        note = active[item_id]
        if note not in sublines:
            sublines.append(note)
        item["sublines"] = sublines
        updated.append(item_id)

parent = os.path.dirname(os.path.abspath(path))
fd, tmp_path = tempfile.mkstemp(prefix=".checklist-", suffix=".json", dir=parent)
try:
    with os.fdopen(fd, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=2)
        f.write("\n")
    os.replace(tmp_path, path)
except Exception:
    if os.path.exists(tmp_path):
        os.unlink(tmp_path)
    raise

print("CHECKLIST_UPDATED ids=" + ",".join(updated))
PY
  AFTER_HASH="$(sha256sum "$CHECKLIST_FILE" | awk '{print $1}')"
  if [ "$BEFORE_HASH" != "$AFTER_HASH" ]; then
    CHECKLIST_CHANGED=1
  fi
else
  echo "WARN: checklist missing at $CHECKLIST_FILE"
fi

echo "=== [5/5] Selective Diff & Stage ==="
if [ "$CHECKLIST_CHANGED" -eq 1 ]; then
  git -C "$REPO_DIR" diff -- docs/pocketnt-game-readiness-checklist.json
  if [ "$AUTO_STAGE" = "1" ]; then
    git -C "$REPO_DIR" add -- docs/pocketnt-game-readiness-checklist.json
    echo "STAGED=docs/pocketnt-game-readiness-checklist.json"
  else
    echo "STAGE_SKIPPED (MARS_AUTO_STAGE=$AUTO_STAGE)"
  fi
else
  echo "STAGE_SKIPPED (checklist unchanged)"
fi
