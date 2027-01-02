#!/usr/bin/env bash
# PocketNT Lab Mars finish runner (Galaxy S22, Termux, aarch64).
#
# Sections:
#   1. Repo parity, hygiene audit and v0.3.2-alpha APK checksum
#   2. Script modes, syntax and repo smoke checks (host checks, nonfatal)
#   3. Device 16 KB page size and Vulkan ICD probe
#   4. PE router guard, real PE checks and the M3 Termux runner
#   5. Gate evaluation
#   6. Atomic readiness checklist update
#
# A gate opens only from evidence in this run: 16 KB page size plus a readable
# ICD JSON, ICD env files that exist and are non-empty, real .exe runs through
# the router, and POCKETNT_M3_OK_X64 / POCKETNT_M3_OK_I386 in the runner's
# hello_x64.log / hello_i386.log files with runner exit 0. It never stages,
# commits, pushes or tags anything.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="${MARS_REPO_DIR:-$(cd "$SCRIPT_DIR/.." && pwd)}"
LOG_DIR="${POCKETNT_LOG_DIR:-$REPO_DIR/logs}"
CHECKLIST_FILE="${POCKETNT_CHECKLIST_FILE:-$REPO_DIR/docs/pocketnt-game-readiness-checklist.json}"
APK_PATH="${POCKETNT_APK_PATH:-$HOME/pocketnt-lab-v0.3.2-alpha-arm64-v8a-prerelease.apk}"
APK_SHA_EXPECTED="aeee4493b9eeb0cb760d80829c0918cf7e9407b950a22b9a6b015f9f49793a1c"
TS="$(date -u +%Y%m%d-%H%M%S)"
REPORT="$LOG_DIR/mars-finish-$TS.log"

# PE router checks. A missing binary skips its check; it never passes it.
ARM64_EXE="${MARS_TEST_ARM64_EXE:-}"
X64_EXE="${MARS_TEST_X64_EXE:-}"
I386_EXE="${MARS_TEST_I386_EXE:-}"
ARM64_EXPECT="${MARS_TEST_ARM64_EXPECT:-}"
POCKETNT_ARM64_BIN="${POCKETNT_ARM64_BIN:-$HOME/pocketnt-arm64}"
MARS_BOX64_BIN="${MARS_BOX64_BIN:-$(command -v box64 || true)}"
MARS_WINE_BIN="${MARS_WINE_BIN:-$(command -v wine || true)}"
MARS_VK_ICD_DIR="${MARS_VK_ICD_DIR:-${PREFIX:-/data/data/com.termux/files/usr}/share/vulkan/icd.d}"
RUN_M3="${MARS_RUN_M3:-1}"

mkdir -p "$LOG_DIR"
exec > >(tee -a "$REPORT") 2>&1

echo "=== [1/6] Git Sync, Hygiene & Artifact Audit ==="
git -C "$REPO_DIR" fetch origin main --quiet || echo "WARN: fetch origin main failed"
HEAD_SHA="$(git -C "$REPO_DIR" rev-parse HEAD)"
ORIGIN_SHA="$(git -C "$REPO_DIR" rev-parse origin/main 2>/dev/null || echo unknown)"
COUNTS="$(git -C "$REPO_DIR" rev-list --left-right --count origin/main...HEAD 2>/dev/null || echo "0 0")"
echo "HEAD=$HEAD_SHA ORIGIN=$ORIGIN_SHA COUNTS(behind ahead)=$COUNTS"
if [ "$HEAD_SHA" != "$ORIGIN_SHA" ]; then
  echo "WARN: HEAD does not match origin/main"
fi
if [ -f "$REPO_DIR/fix-hidden-failures.sh" ]; then
  echo "FAIL: fix-hidden-failures.sh exists in the repo root" >&2
  exit 1
fi
echo "HELPER_REMOVED=OK"
STATUS_LINES="$(git -C "$REPO_DIR" status --porcelain)"
if [ -z "$STATUS_LINES" ]; then
  echo "TREE=CLEAN"
else
  echo "TREE=DIRTY"
  printf '%s\n' "$STATUS_LINES"
fi
for f in scripts/mars-master.sh scripts/mars-finish.sh scripts/m3-termux-run.sh docs/pocketnt-game-readiness-checklist.json mars.desktop.json; do
  if [ -f "$REPO_DIR/$f" ]; then
    echo "PRESENT=$f"
  else
    echo "MISSING=$f"
  fi
done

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

echo "=== [2/6] Script Modes, Syntax & Repo Smoke Checks ==="
REPO_CHECKS_OK=1
run_repo_check() { # label command...
  local label="$1" rc=0
  shift
  set +e
  "$@"
  rc=$?
  set -e
  if [ "$rc" -eq 0 ]; then
    echo "$label=OK"
  else
    echo "$label=FAILED rc=$rc (host check; device gates continue)"
    REPO_CHECKS_OK=0
  fi
}
if [ -x "$REPO_DIR/tests/ci-check.sh" ]; then
  run_repo_check "MODES_CHECK" bash -c 'cd "$1" && ./tests/ci-check.sh modes' _ "$REPO_DIR"
else
  echo "MODES_CHECK=SKIPPED"
fi
SYNTAX_BAD=0
for sh_file in "$REPO_DIR"/scripts/*.sh "$REPO_DIR"/tests/*.sh; do
  [ -f "$sh_file" ] || continue
  if [ ! -x "$sh_file" ]; then
    echo "SCRIPT_NOT_EXECUTABLE=$sh_file"
    SYNTAX_BAD=1
  fi
  if ! bash -n "$sh_file"; then
    echo "SYNTAX_ERROR=$sh_file"
    SYNTAX_BAD=1
  fi
done
if [ "$SYNTAX_BAD" -eq 0 ]; then
  echo "SYNTAX_CHECK=OK"
else
  echo "SYNTAX_CHECK=FAILED"
  REPO_CHECKS_OK=0
fi
if [ -x "$REPO_DIR/tests/smoke-check.sh" ]; then
  run_repo_check "SMOKE_CHECK" bash -c 'cd "$1" && ./tests/smoke-check.sh' _ "$REPO_DIR"
else
  echo "SMOKE_CHECK=SKIPPED"
fi
JSON_BAD=0
for json_file in "$REPO_DIR/mars.desktop.json" "$CHECKLIST_FILE"; do
  if python3 - "$json_file" <<'PY'
import json
import sys

with open(sys.argv[1], "r", encoding="utf-8") as f:
    json.load(f)
PY
  then
    echo "JSON_OK=$json_file"
  else
    echo "JSON_INVALID=$json_file"
    JSON_BAD=1
  fi
done
if [ "$JSON_BAD" -ne 0 ]; then
  REPO_CHECKS_OK=0
fi
echo "REPO_CHECKS_OK=$REPO_CHECKS_OK"

echo "=== [3/6] Device Page Size & Vulkan ICD Probe ==="
PAGESIZE="$(getconf PAGESIZE 2>/dev/null || echo 0)"
echo "PAGESIZE=$PAGESIZE"
ICD_OK=0
for d in /vendor/etc/vulkan/icd.d "$MARS_VK_ICD_DIR" /usr/share/vulkan/icd.d; do
  [ -d "$d" ] || continue
  echo "ICD_DIR=$d"
  ls -la "$d" || true
  for icd_json in "$d"/*.json; do
    if [ -f "$icd_json" ] && [ -r "$icd_json" ] && [ -s "$icd_json" ]; then
      echo "ICD_FILE=$icd_json"
      ICD_OK=1
    fi
  done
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
    if [ -f "$icd_file" ] && [ -s "$icd_file" ]; then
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
echo "ICD_OK=$ICD_OK ICD_ENV_OK=$ICD_ENV_OK ICD_ENV=${ICD_ENV:-<unset>}"

echo "=== [4/6] Router Guard, Real PE Checks & M3 Termux Runner ==="
ROUTER="$REPO_DIR/scripts/mars-launch-exe.sh"
GUARD_RC=1
if [ -x "$ROUTER" ]; then
  set +e
  "$ROUTER" >/dev/null 2>&1
  GUARD_RC=$?
  set -e
fi
echo "GUARD_EXIT=$GUARD_RC"
if [ "$GUARD_RC" -ne 1 ]; then
  echo "WARN: router guard must exit 1 when no .exe path is given"
fi

run_pe_check() { # label exe stdout_file
  local label="$1" exe="$2" out_file="$3" rc=1
  : > "$out_file"
  if [ -n "$exe" ] && [ -f "$exe" ] && [ -x "$ROUTER" ]; then
    set +e
    POCKETNT_ARM64_BIN="$POCKETNT_ARM64_BIN" \
    MARS_BOX64_BIN="$MARS_BOX64_BIN" \
    MARS_WINE_BIN="$MARS_WINE_BIN" \
    MARS_VK_ICD_DIR="$MARS_VK_ICD_DIR" \
    "$ROUTER" "$exe" >"$out_file"
    rc=$?
    set -e
    if [ -s "$out_file" ]; then
      cat "$out_file"
    fi
    echo "$label EXIT=$rc"
  else
    echo "$label SKIPPED (missing binary: ${exe:-<unset>})"
  fi
  return "$rc"
}

ARM64_OUT="$LOG_DIR/mars-arm64-$TS.out"
X64_OUT="$LOG_DIR/mars-x64-$TS.out"
I386_OUT="$LOG_DIR/mars-i386-$TS.out"
ARM64_RC=1; X64_RC=1; I386_RC=1
if run_pe_check "ARM64_EXE" "$ARM64_EXE" "$ARM64_OUT"; then ARM64_RC=0; else ARM64_RC=$?; fi
if run_pe_check "X64_EXE" "$X64_EXE" "$X64_OUT"; then X64_RC=0; else X64_RC=$?; fi
if run_pe_check "I386_EXE" "$I386_EXE" "$I386_OUT"; then I386_RC=0; else I386_RC=$?; fi

# Real ARM64 proof: router guard ok, ARM64 engine present, exit 0, and the
# expected stdout (MARS_TEST_ARM64_EXPECT) appears outside router status lines.
ARM64_REAL=0
if [ "$ARM64_RC" -eq 0 ] && [ -n "$ARM64_EXE" ] && [ -x "$POCKETNT_ARM64_BIN" ] \
  && [ "$GUARD_RC" -eq 1 ]; then
  if [ -n "$ARM64_EXPECT" ]; then
    ARM64_RUNNER_OUT="$(grep -v '^\[mars-router\] ' "$ARM64_OUT" || true)"
    if grep -Fq -- "$ARM64_EXPECT" <<< "$ARM64_RUNNER_OUT"; then
      ARM64_REAL=1
    else
      echo "WARN: expected stdout not found for ARM64 EXE"
    fi
  else
    echo "WARN: MARS_TEST_ARM64_EXPECT is unset; real ARM64 proof needs expected stdout"
  fi
fi
echo "ARM64_REAL=$ARM64_REAL X64_RC=$X64_RC I386_RC=$I386_RC"

M3_OK=0
M3_RC=1
M3_LOG="$LOG_DIR/m3-termux-$TS.log"
if [ "$RUN_M3" = "1" ] && [ -x "$REPO_DIR/scripts/m3-termux-run.sh" ]; then
  set +e
  "$REPO_DIR/scripts/m3-termux-run.sh" >"$M3_LOG" 2>&1
  M3_RC=$?
  set -e
  echo "M3_RC=$M3_RC M3_LOG=$M3_LOG"
  # Markers count only from the runner's own hello_*.log files, found through
  # the "Logs: <dir>" line it prints. Runner exit 0 is also required.
  M3_RUN_LOG_DIR="$(sed -n 's/^Logs: //p' "$M3_LOG" | tail -n 1)"
  X64_MARK=0
  I386_MARK=0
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
  else
    echo "--- last lines of M3 runner log ---"
    tail -n 20 "$M3_LOG" || true
  fi
else
  echo "M3_SKIPPED (MARS_RUN_M3=$RUN_M3, runner executable: $([ -x "$REPO_DIR/scripts/m3-termux-run.sh" ] && echo yes || echo no))"
fi
echo "M3_OK=$M3_OK"

echo "=== [5/6] Gate Evaluation ==="
ITEM1_OK=0
ITEM5_OK=0
ITEM11_OK=0
if [ "$PAGESIZE" -eq 16384 ] && [ "$ICD_OK" -eq 1 ]; then ITEM1_OK=1; fi
if [ "$ICD_OK" -eq 1 ] && [ "$ICD_ENV_OK" -eq 1 ] && [ "$M3_OK" -eq 1 ]; then ITEM5_OK=1; fi
if [ "$ARM64_REAL" -eq 1 ] && [ "$M3_OK" -eq 1 ]; then ITEM11_OK=1; fi
echo "GATES item1_16kb_icd=$ITEM1_OK item5_icd_env_m3=$ITEM5_OK item11_real_arm64_m3=$ITEM11_OK apk_sha_ok=$APK_OK repo_checks_ok=$REPO_CHECKS_OK report=$REPORT"

echo "=== [6/6] Atomic Checklist Update ==="
if [ ! -f "$CHECKLIST_FILE" ]; then
  echo "ERROR: checklist not found: $CHECKLIST_FILE" >&2
  exit 1
fi
python3 - "$CHECKLIST_FILE" "$ITEM1_OK" "$ITEM5_OK" "$ITEM11_OK" "$REPORT" <<'PY'
import json
import os
import sys
import tempfile

path, g1, g5, g11, report = sys.argv[1:]
gate_notes = {
    "1": (g1 == "1", f"Verified S22 16KB+ICD in {report}"),
    "5": (g5 == "1", f"Verified S22 ICD loader & M3 in {report}"),
    "11": (g11 == "1", f"Verified real ARM64 routing & M3 in {report}"),
}
active = {k: note for k, (ok, note) in gate_notes.items() if ok}
if not active:
    print("CHECKLIST_UNCHANGED (no gate evidence in this run)")
    sys.exit(0)

with open(path, "r", encoding="utf-8") as f:
    data = json.load(f)

items = data.get("items") if isinstance(data, dict) else data
if not isinstance(items, list):
    raise SystemExit(f"ERROR: unsupported checklist JSON structure: {path}")

updated = []
changed = False
for item in items:
    if not isinstance(item, dict):
        continue
    iid = str(item.get("id", ""))
    if iid not in active:
        continue
    note = active[iid]
    if item.get("checked") is not True:
        item["checked"] = True
        changed = True
    sublines = item.get("sublines") if isinstance(item.get("sublines"), list) else []
    if note not in sublines:
        sublines.append(note)
        item["sublines"] = sublines
        changed = True
    updated.append(iid)

if not changed:
    print("CHECKLIST_UNCHANGED (gates already recorded)")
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
echo "DONE report=$REPORT (no stage, commit, push or tag)"
