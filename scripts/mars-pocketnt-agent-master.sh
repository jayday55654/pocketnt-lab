#!/usr/bin/env bash
# PocketNT / Mars Complete Master Controller (scripts/mars-pocketnt-agent-master.sh)
# Covers: repo hygiene, APK SHA-256, CI/modes/JSON/smoke, 16KB + Vulkan ICD probe,
# stdout-only ARM64 capture, router checks, strict M3 log verification, full
# 12-item checklist audit, optional coding-agent pass (items 2-4, 6-10), atomic
# checklist and STATUS.md updates, and safe stage/commit/push/tag gates.
# Gates open only from real evidence in this run. It never fakes device logs.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="${MARS_REPO_DIR:-$(cd "$SCRIPT_DIR/.." && pwd)}"
LOG_DIR="${POCKETNT_LOG_DIR:-$REPO_DIR/logs}"
CHECKLIST_FILE="${POCKETNT_CHECKLIST_FILE:-$REPO_DIR/docs/pocketnt-game-readiness-checklist.json}"
STATUS_FILE="${POCKETNT_STATUS_FILE:-$REPO_DIR/docs/STATUS.md}"
APK_PATH="${POCKETNT_APK_PATH:-$HOME/pocketnt-lab-v0.3.2-alpha-arm64-v8a-prerelease.apk}"
APK_SHA_EXPECTED="aeee4493b9eeb0cb760d80829c0918cf7e9407b950a22b9a6b015f9f49793a1c"

# Binary & runtime paths
POCKETNT_ARM64_BIN="${POCKETNT_ARM64_BIN:-$HOME/pocketnt-arm64}"
MARS_BOX64_BIN="${MARS_BOX64_BIN:-$(command -v box64 || true)}"
MARS_WINE_BIN="${MARS_WINE_BIN:-$(command -v wine || true)}"
MARS_VK_ICD_DIR="${MARS_VK_ICD_DIR:-${PREFIX:-/data/data/com.termux/files/usr}/share/vulkan/icd.d}"
ARM64_EXE="${MARS_TEST_ARM64_EXE:-$HOME/test-arm64.exe}"
ARM64_EXPECT="${MARS_TEST_ARM64_EXPECT:-}"
X64_EXE="${MARS_TEST_X64_EXE:-}"
I386_EXE="${MARS_TEST_I386_EXE:-}"

# Execution & release flags
RUN_M3="${MARS_RUN_M3:-1}"                       # 1 = run m3-termux-run.sh
M3_NO_GUI="${MARS_M3_NO_GUI:-0}"                 # 0 = Notepad on Termux:X11, 1 = --no-gui
AGENT_CMD="${MARS_AGENT_CMD:-}"                  # e.g. 'codex exec' or 'claude -p'
AUTO_STAGE="${MARS_AUTO_STAGE:-0}"               # 1 = stage changed checklist + STATUS.md
AUTO_COMMIT="${MARS_AUTO_COMMIT:-0}"             # 1 = commit staged checklist + STATUS.md
AUTO_PUSH="${MARS_AUTO_PUSH:-0}"                 # 1 = push origin main after commit
RELEASE_TAG="${MARS_RELEASE_TAG:-}"              # e.g. v0.3.2
ALLOW_PARTIAL_TAG="${MARS_ALLOW_PARTIAL_TAG:-0}" # 1 = allow tagging while open items remain

TS="$(date -u +%Y%m%d-%H%M%S)"
DATE_UTC="$(date -u +%Y-%m-%d)"
REPORT="$LOG_DIR/mars-agent-master-$TS.log"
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

echo "=== [1/8] Git Sync, Hygiene & v0.3.2-alpha APK Checksum ==="
git -C "$REPO_DIR" fetch origin main --quiet || echo "WARN: fetch origin main failed"
HEAD_SHA="$(git -C "$REPO_DIR" rev-parse HEAD 2>/dev/null || echo unknown)"
ORIGIN_SHA="$(git -C "$REPO_DIR" rev-parse origin/main 2>/dev/null || echo unknown)"
COUNTS="$(git -C "$REPO_DIR" rev-list --left-right --count origin/main...HEAD 2>/dev/null || echo "0 0")"
echo "HEAD=$HEAD_SHA ORIGIN=$ORIGIN_SHA COUNTS(behind ahead)=$COUNTS"

if [ -f "$REPO_DIR/fix-hidden-failures.sh" ]; then
  echo "FAIL: leftover fix-hidden-failures.sh detected"
  exit 1
fi
echo "HELPER_REMOVED=OK"

for f in \
  "scripts/mars-launch-exe.sh" \
  "scripts/mars-finish.sh" \
  "scripts/mars-agent-complete.sh" \
  "scripts/mars-pocketnt-everything.sh" \
  "scripts/m3-termux-run.sh" \
  "mars.desktop.json" \
  "docs/BUILD-AND-TEST.md" \
  "docs/pocketnt-game-readiness-checklist.json" \
  "docs/STATUS.md"; do
  if [ -f "$REPO_DIR/$f" ]; then echo "PRESENT=$f"; else echo "WARN_MISSING=$f"; fi
done

APK_SHA_OK=0
if [ -f "$APK_PATH" ]; then
  ACTUAL_SHA="$(sha256sum "$APK_PATH" | awk '{print $1}')"
  echo "APK_SHA=$ACTUAL_SHA"
  if [ "$ACTUAL_SHA" = "$APK_SHA_EXPECTED" ]; then
    APK_SHA_OK=1
    echo "APK_SHA_OK=1"
  else
    echo "WARN: APK checksum mismatch (expected $APK_SHA_EXPECTED)"
  fi
else
  echo "WARN: APK missing at $APK_PATH"
fi

echo "=== [2/8] Script Modes, Syntax, JSON & Repo Smoke Checks ==="
if [ -x "$REPO_DIR/tests/ci-check.sh" ]; then
  (cd "$REPO_DIR" && ./tests/ci-check.sh modes)
else
  echo "WARN: ci-check.sh missing/non-exec"
fi
for sh_file in "$REPO_DIR"/scripts/*.sh "$REPO_DIR"/tests/*.sh; do
  [ -f "$sh_file" ] || continue
  test -x "$sh_file"
  bash -n "$sh_file"
done
echo "SHELL_SYNTAX_AND_MODES=OK"

if [ -x "$REPO_DIR/tests/smoke-check.sh" ]; then
  (cd "$REPO_DIR" && ./tests/smoke-check.sh) || echo "WARN: host smoke-check reported failures (continuing)"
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
ICD_AUTO=""
for d in "/vendor/etc/vulkan/icd.d" "$MARS_VK_ICD_DIR" "/usr/share/vulkan/icd.d"; do
  [ -d "$d" ] || continue
  echo "ICD_DIR=$d"
  for jf in "$d"/*.json; do
    [ -f "$jf" ] && [ -r "$jf" ] && [ -s "$jf" ] || continue
    echo "ICD_JSON_OK=$jf"
    ICD_FOUND=1
    if [ -z "$ICD_AUTO" ]; then
      case "$jf" in *freedreno*) ICD_AUTO="$jf" ;; esac
    fi
  done
done

ICD_ENV="${VK_ICD_FILENAMES:-${VK_DRIVER_FILES:-$ICD_AUTO}}"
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
echo "ICD_OK=$ICD_FOUND ICD_ENV_OK=$ICD_ENV_OK ICD_ENV=${ICD_ENV:-<unset>}"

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

# Auto-capture stdout only (2>/dev/null) when MARS_TEST_ARM64_EXPECT is not set.
if [ -z "$ARM64_EXPECT" ] && [ -x "$POCKETNT_ARM64_BIN" ] && [ -f "$ARM64_EXE" ]; then
  ARM64_EXPECT="$("$POCKETNT_ARM64_BIN" "$ARM64_EXE" 2>/dev/null || true)"
  echo "CAPTURED_EXPECT=$ARM64_EXPECT"
fi

run_exe_check() { # label exe [expected_stdout]
  local label="$1" exe="$2" expect="${3:-}" rc=1 runner_out=""
  local out_file="/tmp/mars-${label}.out"
  : > "$out_file"
  if [ -z "$exe" ] || [ ! -f "$exe" ] || [ ! -x "$ROUTER" ]; then
    echo "$label SKIPPED (missing:${exe:-<unset>})"
    return 1
  fi
  set +e
  POCKETNT_ARM64_BIN="$POCKETNT_ARM64_BIN" \
  MARS_BOX64_BIN="$MARS_BOX64_BIN" \
  MARS_WINE_BIN="$MARS_WINE_BIN" \
  MARS_VK_ICD_DIR="$MARS_VK_ICD_DIR" \
  VK_ICD_FILENAMES="${ICD_ENV:-}" \
  MARS_LOG_LEVEL="debug" \
  "$ROUTER" "$exe" >"$out_file"
  rc=$?
  set -e
  if [ -s "$out_file" ]; then
    cat "$out_file"
  fi
  echo "$label EXIT=$rc"
  if [ "$rc" -ne 0 ]; then
    return "$rc"
  fi
  if [ -n "$expect" ]; then
    # Match the engine's stdout only, not the router's status lines.
    runner_out="$(grep -v '^\[mars-router\] ' "$out_file" || true)"
    if ! grep -Fq -- "$expect" <<< "$runner_out"; then
      echo "$label FAIL: missing expected stdout"
      return 1
    fi
  fi
  return 0
}

ARM64_RC=1; X64_RC=1; I386_RC=1
if run_exe_check "ARM64_EXE" "$ARM64_EXE" "$ARM64_EXPECT"; then ARM64_RC=0; else ARM64_RC=$?; fi
if run_exe_check "X64_EXE" "$X64_EXE"; then X64_RC=0; else X64_RC=$?; fi
if run_exe_check "I386_EXE" "$I386_EXE"; then I386_RC=0; else I386_RC=$?; fi

ARM64_REAL=0
if [ "$GUARD_RC" -eq 1 ] && [ -x "$POCKETNT_ARM64_BIN" ] && [ -n "$ARM64_EXE" ] \
  && [ -f "$ARM64_EXE" ] && [ -n "$ARM64_EXPECT" ] && [ "$ARM64_RC" -eq 0 ]; then
  ARM64_REAL=1
fi
echo "ARM64_REAL=$ARM64_REAL ARM64_RC=$ARM64_RC X64_RC=$X64_RC I386_RC=$I386_RC"

echo "=== [5/8] M3 Termux Runner & Strict Log Marker Verification ==="
M3_RUNNER="$REPO_DIR/scripts/m3-termux-run.sh"
M3_RUN_LOG="$LOG_DIR/m3-run-$TS.log"
M3_LOG_ROOT="${POCKETNT_M3_DIR:-$HOME/pocketnt-m3/logs}"
M3_OK=0
M3_RC=1
M3_RUN_DIR=""
if [ "$RUN_M3" = "1" ] && [ -x "$M3_RUNNER" ]; then
  M3_ARGS=()
  [ "$M3_NO_GUI" = "1" ] && M3_ARGS+=(--no-gui)
  set +e
  "$M3_RUNNER" "${M3_ARGS[@]}" >"$M3_RUN_LOG" 2>&1
  M3_RC=$?
  set -e
  cat "$M3_RUN_LOG"
  echo "M3_RC=$M3_RC M3_RUN_LOG=$M3_RUN_LOG"
  # Prefer the log dir printed by this run; fall back to the newest dir.
  M3_RUN_DIR="$(sed -n 's/^Logs: //p' "$M3_RUN_LOG" | tail -n 1)"
  if [ -z "$M3_RUN_DIR" ] && [ -d "$M3_LOG_ROOT" ]; then
    M3_RUN_DIR="$(find "$M3_LOG_ROOT" -mindepth 1 -maxdepth 1 -type d 2>/dev/null | sort | tail -n 1 || true)"
  fi
  if [ "$M3_RC" -eq 0 ] && [ -n "$M3_RUN_DIR" ] && [ -d "$M3_RUN_DIR" ]; then
    X64_LOG="$M3_RUN_DIR/hello_x64.log"
    I386_LOG="$M3_RUN_DIR/hello_i386.log"
    if [ -f "$X64_LOG" ] && grep -Fq 'POCKETNT_M3_OK_X64' "$X64_LOG" \
      && [ -f "$I386_LOG" ] && grep -Fq 'POCKETNT_M3_OK_I386' "$I386_LOG"; then
      M3_OK=1
      echo "M3_MARKERS=VERIFIED ($M3_RUN_DIR)"
    else
      echo "M3_MARKERS=MISSING_IN_LOGS ($M3_RUN_DIR)"
    fi
  else
    echo "M3_MARKERS=NOT_VERIFIED (rc=$M3_RC dir=${M3_RUN_DIR:-none})"
  fi
else
  echo "M3_SKIPPED (MARS_RUN_M3=$RUN_M3)"
fi
echo "M3_OK=$M3_OK"

echo "=== [6/8] Coding-Agent Pass (Items 2-4, 6-10) ==="
OPEN_AGENT_IDS=""
if [ -f "$CHECKLIST_FILE" ]; then
  OPEN_AGENT_IDS="$(python3 - "$CHECKLIST_FILE" <<'PY'
import json, sys
wanted = {"2", "3", "4", "6", "7", "8", "9", "10"}
try:
    with open(sys.argv[1], encoding="utf-8") as f:
        data = json.load(f)
    items = data.get("items", []) if isinstance(data, dict) else data
    print(",".join(str(i.get("id")) for i in items
                   if isinstance(i, dict) and str(i.get("id")) in wanted
                   and i.get("checked") is not True))
except Exception:
    print("")
PY
)"
fi

if [ -n "$AGENT_CMD" ] && [ -n "$OPEN_AGENT_IDS" ]; then
  AGENT_PROMPT="$(cat <<EOF
You are working in $REPO_DIR on jayday55654/pocketnt-lab. Complete the remaining software-side items in docs/pocketnt-game-readiness-checklist.json ($OPEN_AGENT_IDS) with real compilable code and passing tests. Do NOT stall with questions and do NOT touch or fake items 1, 5, or 11 (those require real S22 Termux hardware logs).

Tasks:
- Item 2: Wire Android NDK r27+ CMake/Ninja with -Wl,-z,max-page-size=16384 and -Wl,-z,common-page-size=16384 plus CI ELF LOAD alignment verification.
- Item 8: Case-insensitive Win32-to-POSIX path resolver and minimal registry key/value stub storage with unit tests.
- Item 7: 4 KB-over-16 KB memory page translation layer (alignment rounding, partial protection/unmap tracking) with unit tests.
- Item 3: Native HWND -> ANativeWindow Vulkan swapchain bridge adapter (VK_KHR_android_surface / vkCreateAndroidSurfaceKHR) compiling cleanly against NDK/Vulkan headers.
- Item 4: DXVK (D3D9-11) and VKD3D-Proton (D3D12) DLL override and ICD loader/config hooks with host validation tests.
- Item 6: WOW64 / 32-bit x86 PE dispatch path and config hooks with unit tests.
- Item 9: XAudio2 -> AAudio output backend adapter and Android InputDevice/Gamepad -> XInput state mapper with unit tests.
- Item 10: Automated host-side/unit validation matrix covering console, x86 installer, D3D11, and XInput paths.

Rules:
- Run bash -n scripts/*.sh tests/*.sh, ./tests/ci-check.sh modes, and ./tests/smoke-check.sh after changes.
- Only mark an item in ($OPEN_AGENT_IDS) checked: true when its code and tests actually pass here.
- Never leave temporary deploy keys behind.
- Report exact commit SHAs, changed files, test commands/results, and remaining hardware-only blockers.
EOF
)"
  set +e
  bash -lc "$AGENT_CMD $(printf '%q' "$AGENT_PROMPT")"
  AGENT_RC=$?
  set -e
  echo "AGENT_RC=$AGENT_RC"
else
  echo "AGENT_SKIPPED (open_software_ids=${OPEN_AGENT_IDS:-none}; set MARS_AGENT_CMD to invoke)"
fi

echo "=== [7/8] Gate Evaluation, Atomic Checklist & STATUS.md Update ==="
ITEM1_READY=0; ITEM5_READY=0; ITEM11_REAL=0
if [ "${PAGESIZE:-0}" -eq 16384 ] && [ "$ICD_FOUND" -eq 1 ]; then ITEM1_READY=1; fi
if [ "$ICD_FOUND" -eq 1 ] && [ "$ICD_ENV_OK" -eq 1 ] && [ "$M3_OK" -eq 1 ]; then ITEM5_READY=1; fi
if [ "$GUARD_RC" -eq 1 ] && [ "$ARM64_REAL" -eq 1 ] && [ "$M3_OK" -eq 1 ]; then ITEM11_REAL=1; fi
echo "GATES item1=$ITEM1_READY item5=$ITEM5_READY item11=$ITEM11_REAL m3_ok=$M3_OK apk_sha_ok=$APK_SHA_OK"

OPEN_IDS=""
BEFORE_CHECKLIST_HASH=""; AFTER_CHECKLIST_HASH=""
BEFORE_STATUS_HASH=""; AFTER_STATUS_HASH=""

if [ -f "$CHECKLIST_FILE" ]; then
  BEFORE_CHECKLIST_HASH="$(sha256sum "$CHECKLIST_FILE" | awk '{print $1}')"
  python3 - "$CHECKLIST_FILE" "$ITEM1_READY" "$ITEM5_READY" "$ITEM11_REAL" "$REPORT" <<'PY'
import json, os, sys, tempfile

path, g1, g5, g11, report = sys.argv[1:]
gates = {
    "1": (g1 == "1", f"Verified S22 16KB+ICD in {report}"),
    "5": (g5 == "1", f"Verified S22 ICD loader & M3 in {report}"),
    "11": (g11 == "1", f"Verified guard, real ARM64 EXE & M3 in {report}"),
}
active = {k: note for k, (ok, note) in gates.items() if ok}
if not active:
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
    if iid not in active:
        continue
    note = active[iid]
    prefix = note.rsplit(" in ", 1)[0] + " in "
    sublines = item.get("sublines") if isinstance(item.get("sublines"), list) else []
    item_changed = False
    if item.get("checked") is not True:
        item["checked"] = True
        item_changed = True
    # One evidence note per gate; a rerun replaces its note, not duplicates it.
    kept = [s for s in sublines if not (isinstance(s, str) and s.startswith(prefix))]
    kept.append(note)
    if kept != sublines:
        item["sublines"] = kept
        item_changed = True
    if item_changed:
        updated.append(iid)

if not updated:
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
  AFTER_CHECKLIST_HASH="$(sha256sum "$CHECKLIST_FILE" | awk '{print $1}')"

  AUDIT="$(python3 - "$CHECKLIST_FILE" <<'PY'
import json, sys
with open(sys.argv[1], encoding="utf-8") as f:
    data = json.load(f)
items = data.get("items") if isinstance(data, dict) else data
if not isinstance(items, list):
    raise SystemExit("ERROR: unsupported checklist JSON structure")
checked = [i for i in items if isinstance(i, dict) and i.get("checked") is True]
open_ids = [str(i.get("id")) for i in items if isinstance(i, dict) and i.get("checked") is not True]
print(f"{len(checked)} {len(items)} {','.join(open_ids) or '-'}")
PY
)"
  CHECKED_COUNT="${AUDIT%% *}"
  AUDIT_REST="${AUDIT#* }"
  TOTAL_COUNT="${AUDIT_REST%% *}"
  OPEN_IDS="${AUDIT_REST#* }"
  [ "$OPEN_IDS" = "-" ] && OPEN_IDS=""
  echo "CHECKLIST_AUDIT checked=$CHECKED_COUNT/$TOTAL_COUNT open=${OPEN_IDS:-none}"
else
  echo "CHECKLIST_MISSING=$CHECKLIST_FILE"
fi

if [ "$ITEM1_READY" -eq 1 ] || [ "$ITEM5_READY" -eq 1 ] || [ "$ITEM11_REAL" -eq 1 ]; then
  if [ -f "$STATUS_FILE" ]; then
    BEFORE_STATUS_HASH="$(sha256sum "$STATUS_FILE" | awk '{print $1}')"
    python3 - "$STATUS_FILE" "$DATE_UTC" "$ITEM1_READY" "$ITEM5_READY" "$ITEM11_REAL" \
      "$M3_OK" "$PAGESIZE" "$ICD_FOUND" "$ICD_ENV_OK" "$ARM64_REAL" "$REPORT" <<'PY'
import os, sys, tempfile

(path, date_utc, i1, i5, i11, m3_ok, pagesize,
 icd_found, icd_env_ok, arm64_real, report) = sys.argv[1:]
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
    f"- ARM64 router + real EXE: {'yes' if arm64_real == '1' else 'no'}",
    f"- Readiness checklist gates: item 1 = {'done' if i1 == '1' else 'open'}, "
    f"item 5 = {'done' if i5 == '1' else 'open'}, "
    f"item 11 = {'done' if i11 == '1' else 'open'}",
    f"- Report: {report}",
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

echo "=== [8/8] Selective Diff, Safe Stage/Commit/Push & Tag Gates ==="
CHECKLIST_REL="$(repo_rel "$CHECKLIST_FILE" || true)"
STATUS_REL="$(repo_rel "$STATUS_FILE" || true)"
CHANGED_FILES=()
if [ -n "$BEFORE_CHECKLIST_HASH" ] && [ "$BEFORE_CHECKLIST_HASH" != "$AFTER_CHECKLIST_HASH" ]; then
  if [ -n "$CHECKLIST_REL" ]; then CHANGED_FILES+=("$CHECKLIST_REL"); else echo "GIT_SKIPPED (outside repo: $CHECKLIST_FILE)"; fi
fi
if [ -n "$BEFORE_STATUS_HASH" ] && [ "$BEFORE_STATUS_HASH" != "$AFTER_STATUS_HASH" ]; then
  if [ -n "$STATUS_REL" ]; then CHANGED_FILES+=("$STATUS_REL"); else echo "GIT_SKIPPED (outside repo: $STATUS_FILE)"; fi
fi

COMMITTED=0
PUSHED=0
if [ "${#CHANGED_FILES[@]}" -gt 0 ]; then
  git -C "$REPO_DIR" diff --stat -- "${CHANGED_FILES[@]}"
  git -C "$REPO_DIR" diff -- "${CHANGED_FILES[@]}"
  if [ "$AUTO_COMMIT" = "1" ]; then
    git -C "$REPO_DIR" add -- "${CHANGED_FILES[@]}"
    git -C "$REPO_DIR" commit -m "Update PocketNT checklist/status from mars-pocketnt-agent-master ($TS)"
    COMMITTED=1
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

if [ "$AUTO_PUSH" = "1" ]; then
  BRANCH="$(git -C "$REPO_DIR" symbolic-ref --short -q HEAD || true)"
  GATE_DIRTY=""
  for gf in "$CHECKLIST_REL" "$STATUS_REL"; do
    [ -n "$gf" ] || continue
    GATE_DIRTY="$GATE_DIRTY$(git -C "$REPO_DIR" status --porcelain -- "$gf")"
  done
  if [ "$BRANCH" != "main" ]; then
    echo "PUSH_SKIPPED (branch=${BRANCH:-detached}; only main is pushed)"
  elif [ -n "$GATE_DIRTY" ]; then
    echo "PUSH_SKIPPED (checklist/status changes are not committed; set MARS_AUTO_COMMIT=1)"
  else
    set +e
    git -C "$REPO_DIR" push origin main
    PUSH_RC=$?
    set -e
    if [ "$PUSH_RC" -eq 0 ]; then
      PUSHED=1
      echo "PUSHED=origin/main"
    else
      echo "PUSH_FAILED rc=$PUSH_RC"
    fi
  fi
else
  echo "PUSH_SKIPPED (MARS_AUTO_PUSH=$AUTO_PUSH)"
fi

TAG_STATUS="TAG_SKIPPED (MARS_RELEASE_TAG not set)"
if [ -n "$RELEASE_TAG" ]; then
  if ! printf '%s' "$RELEASE_TAG" | grep -Eq '^[A-Za-z0-9][A-Za-z0-9._-]*$'; then
    TAG_STATUS="TAG_SKIPPED (invalid tag name: $RELEASE_TAG)"
  elif [ -n "$OPEN_IDS" ] && [ "$ALLOW_PARTIAL_TAG" != "1" ]; then
    TAG_STATUS="TAG_SKIPPED (open checklist items: $OPEN_IDS; set MARS_ALLOW_PARTIAL_TAG=1 to override)"
  elif git -C "$REPO_DIR" rev-parse -q --verify "refs/tags/$RELEASE_TAG" >/dev/null 2>&1; then
    TAG_STATUS="TAG_SKIPPED (tag already exists: $RELEASE_TAG)"
  else
    git -C "$REPO_DIR" fetch origin main --quiet || true
    TAG_HEAD="$(git -C "$REPO_DIR" rev-parse HEAD)"
    TAG_ORIGIN="$(git -C "$REPO_DIR" rev-parse origin/main 2>/dev/null || echo unknown)"
    UNCOMMITTED=""
    for gf in "$CHECKLIST_REL" "$STATUS_REL"; do
      [ -n "$gf" ] || continue
      UNCOMMITTED="$UNCOMMITTED$(git -C "$REPO_DIR" status --porcelain -- "$gf")"
    done
    if [ -n "$UNCOMMITTED" ]; then
      TAG_STATUS="TAG_SKIPPED (checklist/status changes are not committed)"
    elif [ "$TAG_HEAD" != "$TAG_ORIGIN" ]; then
      TAG_STATUS="TAG_SKIPPED (HEAD does not match origin/main; do not tag an unpushed commit)"
    elif git -C "$REPO_DIR" tag -a "$RELEASE_TAG" -m "PocketNT Lab $RELEASE_TAG report=$REPORT"; then
      TAG_STATUS="TAGGED=$RELEASE_TAG"
      if [ "$PUSHED" = "1" ]; then
        set +e
        git -C "$REPO_DIR" push origin "refs/tags/$RELEASE_TAG"
        TAG_PUSH_RC=$?
        set -e
        if [ "$TAG_PUSH_RC" -eq 0 ]; then
          TAG_STATUS="$TAG_STATUS PUSHED_TAG=1"
        else
          TAG_STATUS="$TAG_STATUS PUSH_TAG_FAILED rc=$TAG_PUSH_RC"
        fi
      else
        TAG_STATUS="$TAG_STATUS PUSHED_TAG=0 (set MARS_AUTO_PUSH=1 to push the tag)"
      fi
    else
      TAG_STATUS="TAG_FAILED ($RELEASE_TAG)"
    fi
  fi
fi
echo "$TAG_STATUS"
echo "SUMMARY open_items=${OPEN_IDS:-none} committed=$COMMITTED pushed=$PUSHED report=$REPORT"
