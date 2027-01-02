#!/usr/bin/env bash
# PocketNT Lab Mars everything runner: git/APK audit, script modes and syntax,
# host smoke and JSON checks, S22 page-size and Vulkan ICD probe, router guard
# and real EXE checks, M3 Termux runner marker verification, optional external
# coding-agent pass for checklist items 2-4 and 6-10, atomic checklist update
# for items 1, 5, and 11, STATUS.md snapshot on pass, and optional stage/commit
# of only those two files. It never fakes device logs, never pushes, and never
# creates a release.
set -euo pipefail

# Resolve repo root from this script's location (safe to run from any directory)
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="${MARS_REPO_DIR:-$(cd "$SCRIPT_DIR/.." && pwd)}"
LOG_DIR="${POCKETNT_LOG_DIR:-$REPO_DIR/logs}"
CHECKLIST_FILE="${POCKETNT_CHECKLIST_FILE:-$REPO_DIR/docs/pocketnt-game-readiness-checklist.json}"
STATUS_FILE="${POCKETNT_STATUS_FILE:-$REPO_DIR/docs/STATUS.md}"
APK_PATH="${POCKETNT_APK_PATH:-$HOME/pocketnt-lab-v0.3.2-alpha-arm64-v8a-prerelease.apk}"
APK_SHA_EXPECTED="aeee4493b9eeb0cb760d80829c0918cf7e9407b950a22b9a6b015f9f49793a1c"

# Binary & runtime overrides
POCKETNT_ARM64_BIN="${POCKETNT_ARM64_BIN:-$HOME/pocketnt-arm64}"
MARS_BOX64_BIN="${MARS_BOX64_BIN:-$(command -v box64 || true)}"
MARS_WINE_BIN="${MARS_WINE_BIN:-$(command -v wine || true)}"
MARS_VK_ICD_DIR="${MARS_VK_ICD_DIR:-${PREFIX:-/data/data/com.termux/files/usr}/share/vulkan/icd.d}"
ARM64_EXE="${MARS_TEST_ARM64_EXE:-}"
ARM64_EXPECT="${MARS_TEST_ARM64_EXPECT:-}"
X64_EXE="${MARS_TEST_X64_EXE:-}"
I386_EXE="${MARS_TEST_I386_EXE:-}"

# Execution & release controls (everything included, safe defaults)
RUN_M3="${MARS_RUN_M3:-1}"
M3_NO_GUI="${MARS_M3_NO_GUI:-0}"          # 0 = opens Notepad on Termux:X11, 1 = passes --no-gui
AGENT_CMD="${MARS_AGENT_CMD:-}"           # e.g. 'codex exec' or 'claude -p' for items 2-4, 6-10
AUTO_STAGE="${MARS_AUTO_STAGE:-0}"        # 1 = stage checklist/status only
AUTO_COMMIT="${MARS_AUTO_COMMIT:-0}"      # 1 = commit checklist/status only if changed

TS="$(date -u +%Y%m%d-%H%M%S)"
DATE_UTC="$(date -u +%Y-%m-%d)"
REPORT="$LOG_DIR/mars-pocketnt-everything-$TS.log"

mkdir -p "$LOG_DIR"
exec > >(tee -a "$REPORT") 2>&1

repo_rel() { # print path relative to REPO_DIR, or return 1 when outside/missing
  local f="$1" abs=""
  [ -f "$f" ] || return 1
  abs="$(cd "$(dirname "$f")" && pwd)/$(basename "$f")"
  case "$abs" in
    "$REPO_DIR"/*) printf '%s\n' "${abs#"$REPO_DIR"/}" ;;
    *) return 1 ;;
  esac
}

echo "=== [1/8] Git Sync, Hygiene & APK SHA-256 ==="
git -C "$REPO_DIR" fetch origin main --quiet || echo "WARN: fetch origin main failed"
HEAD_SHA="$(git -C "$REPO_DIR" rev-parse HEAD)"
ORIGIN_SHA="$(git -C "$REPO_DIR" rev-parse origin/main 2>/dev/null || echo unknown)"
COUNTS="$(git -C "$REPO_DIR" rev-list --left-right --count origin/main...HEAD 2>/dev/null || echo "0 0")"
echo "HEAD=$HEAD_SHA ORIGIN=$ORIGIN_SHA COUNTS(behind ahead)=$COUNTS"

if [ -f "$REPO_DIR/fix-hidden-failures.sh" ]; then
  echo "FAIL: leftover fix-hidden-failures.sh detected"
  exit 1
fi
echo "HELPER_REMOVED=OK"

APK_SHA_OK=0
if [ -f "$APK_PATH" ]; then
  ACTUAL_SHA="$(sha256sum "$APK_PATH" | awk '{print $1}')"
  echo "APK_SHA=$ACTUAL_SHA"
  if [ "$ACTUAL_SHA" = "$APK_SHA_EXPECTED" ]; then
    APK_SHA_OK=1
  else
    echo "WARN: APK checksum mismatch"
  fi
else
  echo "WARN: APK missing at $APK_PATH"
fi

echo "=== [2/8] Script Modes, Syntax, JSON & Repo Smoke Checks ==="
[ -x "$REPO_DIR/tests/ci-check.sh" ] && (cd "$REPO_DIR" && ./tests/ci-check.sh modes) || echo "WARN: ci-check.sh missing/non-exec"
for sh_file in "$REPO_DIR"/scripts/*.sh "$REPO_DIR"/tests/*.sh; do
  [ -f "$sh_file" ] || continue
  test -x "$sh_file"
  bash -n "$sh_file"
done
echo "SHELL_SYNTAX_AND_MODES=OK"

if [ -x "$REPO_DIR/tests/smoke-check.sh" ]; then
  (cd "$REPO_DIR" && ./tests/smoke-check.sh) || echo "WARN: host smoke-check reported failures (continuing to device gates)"
fi

python3 - "$REPO_DIR/mars.desktop.json" "$CHECKLIST_FILE" <<'PY'
import json, sys
for p in sys.argv[1:]:
    with open(p, "r", encoding="utf-8") as f:
        json.load(f)
    print(f"JSON_OK={p}")
PY
if [ -s "$STATUS_FILE" ]; then
  echo "STATUS_FILE_OK=$STATUS_FILE"
else
  echo "WARN: STATUS_FILE missing or empty: $STATUS_FILE"
fi

echo "=== [3/8] Device Page Size & Vulkan ICD Probe (Items 1 & 5) ==="
PAGESIZE="$(getconf PAGESIZE 2>/dev/null || echo 0)"
echo "PAGESIZE=$PAGESIZE"

ICD_FOUND=0
for d in "/vendor/etc/vulkan/icd.d" "$MARS_VK_ICD_DIR" "/usr/share/vulkan/icd.d"; do
  [ -d "$d" ] || continue
  echo "ICD_DIR=$d"
  for jf in "$d"/*.json; do
    [ -f "$jf" ] && [ -r "$jf" ] && [ -s "$jf" ] || continue
    echo "ICD_JSON_OK=$jf"
    ICD_FOUND=1
  done
done

ICD_ENV="${VK_ICD_FILENAMES:-${VK_DRIVER_FILES:-}}"
ICD_ENV_OK=0
if [ -n "$ICD_ENV" ]; then
  IFS=':' read -r -a icd_list <<< "$ICD_ENV"
  ICD_ENV_OK=1
  for f in "${icd_list[@]}"; do
    [ -n "$f" ] || continue
    if [ ! -f "$f" ] || [ ! -r "$f" ] || [ ! -s "$f" ]; then
      echo "ICD_ENV_BAD=$f"
      ICD_ENV_OK=0
    fi
  done
fi
echo "ICD_FOUND=$ICD_FOUND ICD_ENV_OK=$ICD_ENV_OK ICD_ENV=${ICD_ENV:-<unset>}"

echo "=== [4/8] Mars Router Guard & Real Binary Checks (Item 11) ==="
ROUTER="$REPO_DIR/scripts/mars-launch-exe.sh"
GUARD_RC=0
if [ -x "$ROUTER" ]; then
  set +e
  "$ROUTER" >/tmp/mars-usage.out 2>&1
  GUARD_RC=$?
  set -e
fi
echo "GUARD_EXIT=$GUARD_RC"

run_exe_check() {
  local label="$1" exe="$2" expect="${3:-}"
  if [ -z "$exe" ] || [ ! -f "$exe" ]; then
    echo "$label SKIPPED (missing:${exe:-<unset>})"
    return 1
  fi
  local out_file="/tmp/mars-${label}.out"
  set +e
  POCKETNT_ARM64_BIN="$POCKETNT_ARM64_BIN" \
  MARS_BOX64_BIN="$MARS_BOX64_BIN" \
  MARS_WINE_BIN="$MARS_WINE_BIN" \
  MARS_VK_ICD_DIR="$MARS_VK_ICD_DIR" \
  MARS_LOG_LEVEL="debug" \
  "$ROUTER" "$exe" >"$out_file" 2>&1
  local rc=$?
  set -e
  cat "$out_file"
  echo "$label EXIT=$rc"
  if [ "$rc" -ne 0 ]; then
    return "$rc"
  fi
  if [ -n "$expect" ] && ! grep -qF "$expect" "$out_file"; then
    echo "$label FAIL: missing expected stdout '$expect'"
    return 1
  fi
  return 0
}

ARM64_RC=1; X64_RC=1; I386_RC=1
run_exe_check "ARM64_EXE" "$ARM64_EXE" "$ARM64_EXPECT" && ARM64_RC=0 || ARM64_RC=$?
run_exe_check "X64_EXE" "$X64_EXE" && X64_RC=0 || X64_RC=$?
run_exe_check "I386_EXE" "$I386_EXE" && I386_RC=0 || I386_RC=$?

echo "=== [5/8] M3 Termux Runner & Strict Log Marker Verification ==="
M3_RUNNER="$REPO_DIR/scripts/m3-termux-run.sh"
M3_RUN_LOG="$LOG_DIR/m3-run-$TS.log"
M3_OK=0
if [ "$RUN_M3" = "1" ] && [ -x "$M3_RUNNER" ]; then
  M3_ARGS=()
  [ "$M3_NO_GUI" = "1" ] && M3_ARGS+=(--no-gui)
  set +e
  "$M3_RUNNER" "${M3_ARGS[@]}" >"$M3_RUN_LOG" 2>&1
  M3_RC=$?
  set -e
  cat "$M3_RUN_LOG"
  echo "M3_RC=$M3_RC"

  M3_LOG_ROOT="${POCKETNT_M3_DIR:-$HOME/pocketnt-m3/logs}"
  LATEST_M3_DIR="$(find "$M3_LOG_ROOT" -mindepth 1 -maxdepth 1 -type d 2>/dev/null | sort | tail -n 1 || true)"
  if [ "$M3_RC" -eq 0 ] && [ -n "$LATEST_M3_DIR" ]; then
    X64_LOG="$LATEST_M3_DIR/hello_x64.log"
    I386_LOG="$LATEST_M3_DIR/hello_i386.log"
    if [ -f "$X64_LOG" ] && grep -q "POCKETNT_M3_OK_X64" "$X64_LOG" && \
       [ -f "$I386_LOG" ] && grep -q "POCKETNT_M3_OK_I386" "$I386_LOG"; then
      M3_OK=1
      echo "M3_MARKERS=VERIFIED ($LATEST_M3_DIR)"
    else
      echo "M3_MARKERS=MISSING_IN_LOGS ($LATEST_M3_DIR)"
    fi
  else
    echo "M3_MARKERS=NOT_VERIFIED (rc=$M3_RC dir=${LATEST_M3_DIR:-none})"
  fi
else
  echo "M3_SKIPPED"
fi

echo "=== [6/8] Optional Coding-Agent Pass (Items 2-4, 6-10) ==="
AGENT_IDS="$(python3 - "$CHECKLIST_FILE" <<'PY'
import json, sys
wanted = ("2", "3", "4", "6", "7", "8", "9", "10")
try:
    with open(sys.argv[1], encoding="utf-8") as f:
        data = json.load(f)
    items = data.get("items", []) if isinstance(data, dict) else data
    open_ids = [str(i.get("id")) for i in items
                if str(i.get("id")) in wanted and i.get("checked") is not True]
    print(",".join(open_ids))
except Exception:
    print("")
PY
)"
echo "AGENT_OPEN_IDS=${AGENT_IDS:-none}"

if [ -n "$AGENT_CMD" ] && [ -n "$AGENT_IDS" ]; then
  PROMPT="In $REPO_DIR, handle only these unchecked checklist items from docs/pocketnt-game-readiness-checklist.json: $AGENT_IDS. Implement or wire real code and real tests for them. Do NOT edit checklist items 1, 5, or 11, and do NOT fake S22 device logs or hardware results. Mark an item checked only when real tests pass. Summarize exact files changed and remaining blockers."
  set +e
  bash -lc "$AGENT_CMD $(printf '%q' "$PROMPT")"
  AGENT_RC=$?
  set -e
  echo "AGENT_RC=$AGENT_RC"
else
  echo "AGENT_SKIPPED (set MARS_AGENT_CMD to invoke an external coding agent)"
fi

echo "=== [7/8] Gate Evaluation, Atomic Checklist Update & STATUS Snapshot ==="
ITEM1_READY=0; ITEM5_READY=0; ITEM11_REAL=0
[ "${PAGESIZE:-0}" -eq 16384 ] && [ "$ICD_FOUND" -eq 1 ] && ITEM1_READY=1
[ "$ICD_FOUND" -eq 1 ] && [ "$ICD_ENV_OK" -eq 1 ] && [ "$M3_OK" -eq 1 ] && ITEM5_READY=1
[ "$GUARD_RC" -eq 1 ] && [ -n "$ARM64_EXE" ] && [ -f "$ARM64_EXE" ] && [ "$ARM64_RC" -eq 0 ] && [ "$M3_OK" -eq 1 ] && ITEM11_REAL=1
echo "GATES item1=$ITEM1_READY item5=$ITEM5_READY item11=$ITEM11_REAL m3_ok=$M3_OK apk_sha_ok=$APK_SHA_OK"

BEFORE_CHECKLIST_HASH=""; AFTER_CHECKLIST_HASH=""
BEFORE_STATUS_HASH=""; AFTER_STATUS_HASH=""
if [ -f "$CHECKLIST_FILE" ]; then
  BEFORE_CHECKLIST_HASH="$(sha256sum "$CHECKLIST_FILE" | awk '{print $1}')"
  python3 - "$CHECKLIST_FILE" "$ITEM1_READY" "$ITEM5_READY" "$ITEM11_REAL" "$APK_SHA_OK" "$REPORT" <<'PY'
import json, os, sys, tempfile

path, g1, g5, g11, apk_ok, report = sys.argv[1:]
gates = {
    "1": (g1 == "1", f"Verified S22 16KB+ICD in {report}"),
    "5": (g5 == "1", f"Verified S22 ICD loader & M3 in {report}"),
    "11": (g11 == "1", f"Verified guard, real ARM64 EXE & M3 in {report}"),
}
active = {k: note for k, (ok, note) in gates.items() if ok}
if not active and apk_ok != "1":
    print("CHECKLIST_UNCHANGED (no hardware gates passed)")
    sys.exit(0)

with open(path, "r", encoding="utf-8") as f:
    data = json.load(f)

items = data.get("items") if isinstance(data, dict) else data
if not isinstance(items, list):
    raise SystemExit(f"ERROR: unsupported checklist JSON structure: {path}")

updated = []
for item in items:
    if not isinstance(item, dict):
        continue
    iid = str(item.get("id", ""))
    if iid in active:
        note = active[iid]
        prefix = note.rsplit(" in ", 1)[0] + " in "
    elif iid == "12" and apk_ok == "1":
        note = f"v0.3.2-alpha APK SHA-256 verified ({report})"
        prefix = "v0.3.2-alpha APK SHA-256 verified ("
    else:
        continue
    sublines = item.get("sublines") if isinstance(item.get("sublines"), list) else []
    item_changed = False
    if iid in active and item.get("checked") is not True:
        item["checked"] = True
        item_changed = True
    if not any(isinstance(s, str) and s.startswith(prefix) for s in sublines):
        sublines.append(note)
        item_changed = True
    if item_changed:
        item["sublines"] = sublines
        updated.append(iid)

if not updated:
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
  AFTER_CHECKLIST_HASH="$(sha256sum "$CHECKLIST_FILE" | awk '{print $1}')"
else
  echo "CHECKLIST_MISSING=$CHECKLIST_FILE"
fi

if [ "$ITEM1_READY" -eq 1 ] || [ "$ITEM5_READY" -eq 1 ] || [ "$ITEM11_REAL" -eq 1 ]; then
  if [ -f "$STATUS_FILE" ]; then
    BEFORE_STATUS_HASH="$(sha256sum "$STATUS_FILE" | awk '{print $1}')"
    python3 - "$STATUS_FILE" "$DATE_UTC" "$ITEM1_READY" "$ITEM5_READY" "$ITEM11_REAL" \
      "$M3_OK" "$PAGESIZE" "$ICD_FOUND" "$ICD_ENV_OK" "$ARM64_RC" <<'PY'
import os, sys, tempfile

(path, date_utc, i1, i5, i11, m3_ok, pagesize,
 icd_found, icd_env_ok, arm64_rc) = sys.argv[1:]
begin = "<!-- mars-status:begin -->"
end = "<!-- mars-status:end -->"
block = "\n".join([
    begin,
    "## Mars on-device verification snapshot (auto-generated)",
    "",
    f"Last verified: {date_utc} (UTC)",
    "",
    f"- Page size: {pagesize}",
    f"- Vulkan ICD present: {'yes' if icd_found == '1' else 'no'}",
    f"- Vulkan ICD env valid: {'yes' if icd_env_ok == '1' else 'no'}",
    f"- M3 .exe markers verified: {'yes' if m3_ok == '1' else 'no'}",
    f"- ARM64 router + real EXE: {'yes' if arm64_rc == '0' else 'no'}",
    f"- Readiness checklist gates: item 1 = {'done' if i1 == '1' else 'open'}, "
    f"item 5 = {'done' if i5 == '1' else 'open'}, "
    f"item 11 = {'done' if i11 == '1' else 'open'}",
    "- Report: logs/mars-pocketnt-everything-*.log",
    end,
])

with open(path, "r", encoding="utf-8") as f:
    text = f.read()

if begin in text and end in text and text.index(begin) < text.index(end):
    start = text.index(begin)
    stop = text.index(end) + len(end)
    new_text = text[:start] + block + text[stop:]
else:
    new_text = text.rstrip("\n") + "\n\n" + block + "\n"

if new_text == text:
    print("STATUS_UNCHANGED (snapshot already current)")
    sys.exit(0)

parent = os.path.dirname(os.path.abspath(path))
fd, tmp_path = tempfile.mkstemp(prefix=".status-", suffix=".md", dir=parent)
try:
    with os.fdopen(fd, "w", encoding="utf-8") as f:
        f.write(new_text)
    os.replace(tmp_path, path)
except BaseException:
    if os.path.exists(tmp_path):
        os.unlink(tmp_path)
    raise
print("STATUS_UPDATED (mars-status snapshot)")
PY
    AFTER_STATUS_HASH="$(sha256sum "$STATUS_FILE" | awk '{print $1}')"
  else
    echo "STATUS_SKIPPED (missing: $STATUS_FILE)"
  fi
else
  echo "STATUS_UNCHANGED (no hardware gates passed)"
fi

echo "=== [8/8] Selective Diff, Optional Stage & Commit ==="
CHANGED_FILES=()
if [ -n "$BEFORE_CHECKLIST_HASH" ] && [ "$BEFORE_CHECKLIST_HASH" != "$AFTER_CHECKLIST_HASH" ]; then
  rel="$(repo_rel "$CHECKLIST_FILE" || true)"
  if [ -n "$rel" ]; then CHANGED_FILES+=("$rel"); else echo "GIT_SKIPPED (outside repo: $CHECKLIST_FILE)"; fi
fi
if [ -n "$BEFORE_STATUS_HASH" ] && [ "$BEFORE_STATUS_HASH" != "$AFTER_STATUS_HASH" ]; then
  rel="$(repo_rel "$STATUS_FILE" || true)"
  if [ -n "$rel" ]; then CHANGED_FILES+=("$rel"); else echo "GIT_SKIPPED (outside repo: $STATUS_FILE)"; fi
fi

if [ "${#CHANGED_FILES[@]}" -gt 0 ]; then
  git -C "$REPO_DIR" diff --stat -- "${CHANGED_FILES[@]}"
  git -C "$REPO_DIR" diff -- "${CHANGED_FILES[@]}"
  if [ "$AUTO_COMMIT" = "1" ]; then
    git -C "$REPO_DIR" add -- "${CHANGED_FILES[@]}"
    git -C "$REPO_DIR" commit -m "Update PocketNT checklist/status from mars-pocketnt-everything ($TS)"
    echo "COMMITTED=${CHANGED_FILES[*]}"
  elif [ "$AUTO_STAGE" = "1" ]; then
    git -C "$REPO_DIR" add -- "${CHANGED_FILES[@]}"
    echo "STAGED=${CHANGED_FILES[*]}"
  else
    echo "STAGE_SKIPPED (MARS_AUTO_STAGE=$AUTO_STAGE MARS_AUTO_COMMIT=$AUTO_COMMIT)"
  fi
else
  echo "STAGE_SKIPPED (no checklist or status change)"
fi
echo "REPORT=$REPORT"
