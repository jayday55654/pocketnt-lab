#!/usr/bin/env bash
# PocketNT Lab Mars finish runner: audits repo parity, the v0.3.2-alpha APK
# checksum, S22 16KB page size and Vulkan ICD, the M3 Termux runner markers,
# and real ARM64 routing, then atomically records passing gates in the
# readiness checklist. It never commits or stages changes.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="${MARS_REPO_DIR:-$(cd "$SCRIPT_DIR/.." && pwd)}"
LOG_DIR="${POCKETNT_LOG_DIR:-$REPO_DIR/logs}"
CHECKLIST_FILE="${POCKETNT_CHECKLIST_FILE:-$REPO_DIR/docs/pocketnt-game-readiness-checklist.json}"
APK_PATH="${POCKETNT_APK_PATH:-$HOME/pocketnt-lab-v0.3.2-alpha-arm64-v8a-prerelease.apk}"
APK_SHA_EXPECTED="aeee4493b9eeb0cb760d80829c0918cf7e9407b950a22b9a6b015f9f49793a1c"
TS="$(date -u +%Y%m%d-%H%M%S)"
REPORT="$LOG_DIR/mars-finish-$TS.log"

mkdir -p "$LOG_DIR"
exec > >(tee -a "$REPORT") 2>&1

echo "=== [1/6] Repo Parity & Branch Cleanup Audit ==="
git -C "$REPO_DIR" fetch origin main --quiet || echo "WARN: fetch failed"
HEAD_SHA="$(git -C "$REPO_DIR" rev-parse HEAD)"
ORIGIN_SHA="$(git -C "$REPO_DIR" rev-parse origin/main 2>/dev/null || echo unknown)"
echo "HEAD=$HEAD_SHA ORIGIN=$ORIGIN_SHA"
[ "$HEAD_SHA" = "$ORIGIN_SHA" ] || echo "WARN: HEAD does not match origin/main"
STATUS_LINES="$(git -C "$REPO_DIR" status --porcelain)"
if [ -z "$STATUS_LINES" ]; then
  echo "TREE=CLEAN"
else
  echo "TREE=DIRTY"
  printf '%s\n' "$STATUS_LINES"
fi
for f in scripts/mars-master.sh scripts/mars-pocketnt-release.sh scripts/m3-termux-run.sh docs/pocketnt-game-readiness-checklist.json mars.desktop.json; do
  if [ -f "$REPO_DIR/$f" ]; then
    echo "PRESENT=$f"
  else
    echo "MISSING=$f"
  fi
done

echo "=== [2/6] APK Checksum (v0.3.2-alpha) ==="
APK_OK=0
if [ -f "$APK_PATH" ]; then
  ACTUAL_SHA="$(sha256sum "$APK_PATH" | awk '{print $1}')"
  echo "APK_SHA=$ACTUAL_SHA"
  if [ "$ACTUAL_SHA" = "$APK_SHA_EXPECTED" ]; then
    APK_OK=1
  else
    echo "WARN: APK checksum mismatch (expected $APK_SHA_EXPECTED)"
  fi
else
  echo "APK_MISSING=$APK_PATH"
fi
echo "APK_SHA_OK=$APK_OK"

echo "=== [3/6] S22 16KB Page Size & Vulkan ICD Probe ==="
PAGESIZE="$(getconf PAGESIZE 2>/dev/null || echo 0)"
echo "PAGESIZE=$PAGESIZE"
ICD_OK=0
for d in /vendor/etc/vulkan/icd.d "${PREFIX:-/data/data/com.termux/files/usr}/share/vulkan/icd.d" /usr/share/vulkan/icd.d; do
  if [ -d "$d" ]; then
    echo "ICD_DIR=$d"
    ls -la "$d" || true
    if find "$d" -maxdepth 1 -name '*.json' -readable -size +0c 2>/dev/null | grep -q .; then
      ICD_OK=1
    fi
  fi
done
ICD_ENV="${VK_ICD_FILENAMES:-${VK_DRIVER_FILES:-}}"
ICD_ENV_OK=0
if [ -n "$ICD_ENV" ]; then
  IFS=':' read -r -a ICD_ENV_LIST <<< "$ICD_ENV"
  ICD_ENV_SEEN=0
  ICD_ENV_ALL_OK=1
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
  if [ "$ICD_ENV_SEEN" -eq 1 ] && [ "$ICD_ENV_ALL_OK" -eq 1 ]; then
    ICD_ENV_OK=1
  fi
fi
echo "ICD_OK=$ICD_OK ICD_ENV=${ICD_ENV:-<unset>}"

echo "=== [4/6] M3 Termux Runner & Markers ==="
M3_OK=0
M3_RC=1
if [ -x "$REPO_DIR/scripts/m3-termux-run.sh" ]; then
  M3_LOG="$LOG_DIR/m3-$TS.log"
  set +e
  "$REPO_DIR/scripts/m3-termux-run.sh" >"$M3_LOG" 2>&1
  M3_RC=$?
  set -e
  echo "M3_RC=$M3_RC"
  # The runner writes the real .exe stdout to its own hello_*.log files and
  # prints "Logs: <dir>" on stdout. Accept markers from either place.
  M3_RUN_LOG_DIR="$(sed -n 's/^Logs: //p' "$M3_LOG" | tail -n 1)"
  X64_MARK=0
  I386_MARK=0
  if grep -Fq 'POCKETNT_M3_OK_X64' "$M3_LOG"; then X64_MARK=1; fi
  if grep -Fq 'POCKETNT_M3_OK_I386' "$M3_LOG"; then I386_MARK=1; fi
  if [ -n "$M3_RUN_LOG_DIR" ] && [ -f "$M3_RUN_LOG_DIR/hello_x64.log" ] \
    && grep -Fq 'POCKETNT_M3_OK_X64' "$M3_RUN_LOG_DIR/hello_x64.log"; then
    X64_MARK=1
  fi
  if [ -n "$M3_RUN_LOG_DIR" ] && [ -f "$M3_RUN_LOG_DIR/hello_i386.log" ] \
    && grep -Fq 'POCKETNT_M3_OK_I386' "$M3_RUN_LOG_DIR/hello_i386.log"; then
    I386_MARK=1
  fi
  echo "M3_MARKERS x64=$X64_MARK i386=$I386_MARK run_logs=${M3_RUN_LOG_DIR:-<unset>}"
  if [ "$M3_RC" -eq 0 ] && [ "$X64_MARK" -eq 1 ] && [ "$I386_MARK" -eq 1 ]; then
    M3_OK=1
  fi
else
  echo "M3_RUNNER_MISSING=scripts/m3-termux-run.sh"
fi
echo "M3_OK=$M3_OK"

echo "=== [5/6] Mars Router Real-Binary Check ==="
ROUTER_OK=0
if [ -x "$REPO_DIR/scripts/mars-launch-exe.sh" ] && [ -n "${MARS_TEST_ARM64_EXE:-}" ] && [ -f "${MARS_TEST_ARM64_EXE:-}" ]; then
  set +e
  "$REPO_DIR/scripts/mars-launch-exe.sh" "$MARS_TEST_ARM64_EXE"
  ROUTER_ARM64_RC=$?
  set -e
  echo "ROUTER_ARM64_RC=$ROUTER_ARM64_RC"
  if [ "$ROUTER_ARM64_RC" -eq 0 ]; then
    ROUTER_OK=1
  fi
else
  echo "ROUTER_ARM64_SKIPPED"
fi
echo "ROUTER_OK=$ROUTER_OK"

echo "=== [6/6] Atomic Checklist Gate Update ==="
ITEM1_OK=0
ITEM5_OK=0
ITEM11_OK=0
if [ "$PAGESIZE" -eq 16384 ] && [ "$ICD_OK" -eq 1 ]; then ITEM1_OK=1; fi
if [ "$ICD_OK" -eq 1 ] && [ "$ICD_ENV_OK" -eq 1 ] && [ "$M3_OK" -eq 1 ]; then ITEM5_OK=1; fi
if [ "$ROUTER_OK" -eq 1 ] && [ "$M3_OK" -eq 1 ]; then ITEM11_OK=1; fi
echo "GATES item1_16kb_icd=$ITEM1_OK item5_icd_env_m3=$ITEM5_OK item11_real_arm64_m3=$ITEM11_OK apk_sha_ok=$APK_OK report=$REPORT"

if [ ! -f "$CHECKLIST_FILE" ]; then
  echo "ERROR: checklist not found: $CHECKLIST_FILE" >&2
  exit 1
fi
python3 - "$CHECKLIST_FILE" "$ITEM1_OK" "$ITEM5_OK" "$ITEM11_OK" "$APK_OK" "$REPORT" <<'PY'
import json
import os
import sys
import tempfile

path, g1, g5, g11, apk_ok, report = sys.argv[1:]
with open(path, "r", encoding="utf-8") as f:
    data = json.load(f)

items = data.get("items") if isinstance(data, dict) else data
if not isinstance(items, list):
    raise SystemExit(f"ERROR: unsupported checklist JSON structure: {path}")

gate_notes = {
    "1": (g1 == "1", f"Verified S22 16KB+ICD in {report}"),
    "5": (g5 == "1", f"Verified S22 ICD loader & M3 in {report}"),
    "11": (g11 == "1", f"Verified real ARM64 routing & M3 in {report}"),
}
updated = []
changed = False
for item in items:
    if not isinstance(item, dict):
        continue
    iid = str(item.get("id", ""))
    sublines = item.get("sublines") if isinstance(item.get("sublines"), list) else []
    if iid in gate_notes:
        ok, note = gate_notes[iid]
        if ok:
            if item.get("checked") is not True:
                item["checked"] = True
                changed = True
            if note not in sublines:
                sublines.append(note)
                changed = True
            item["sublines"] = sublines
            updated.append(iid)
    elif iid == "12" and apk_ok == "1":
        note = f"v0.3.2-alpha APK SHA-256 verified ({report})"
        if note not in sublines:
            sublines.append(note)
            item["sublines"] = sublines
            changed = True
            updated.append(iid)

if not changed:
    print("CHECKLIST_UNCHANGED (no new gate evidence)")
    sys.exit(0)

parent = os.path.dirname(os.path.abspath(path))
fd, tmp_path = tempfile.mkstemp(prefix=".checklist-", suffix=".json", dir=parent)
try:
    with os.fdopen(fd, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=2, ensure_ascii=False)
        f.write("\n")
    os.replace(tmp_path, path)
except BaseException:
    if os.path.exists(tmp_path):
        os.unlink(tmp_path)
    raise
print("CHECKLIST_UPDATED ids=" + ",".join(updated))
PY
