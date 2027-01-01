#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="${MARS_REPO_DIR:-$(cd "$SCRIPT_DIR/.." && pwd)}"
LOG_DIR="${MARS_LOG_DIR:-$REPO_DIR/logs}"
TS="$(date -u +%Y%m%d-%H%M%S)"
REPORT="$LOG_DIR/mars-master-$TS.log"

ARM64_EXE="${MARS_TEST_ARM64_EXE:-}"
X64_EXE="${MARS_TEST_X64_EXE:-}"
ARM64_EXPECT="${MARS_TEST_ARM64_EXPECT:-}"
POCKETNT_ARM64_BIN="${POCKETNT_ARM64_BIN:-$HOME/pocketnt-arm64}"
MARS_BOX64_BIN="${MARS_BOX64_BIN:-$(command -v box64 || true)}"
MARS_WINE_BIN="${MARS_WINE_BIN:-$(command -v wine || true)}"
MARS_VK_ICD_DIR="${MARS_VK_ICD_DIR:-/data/data/com.termux/files/usr/share/vulkan/icd.d}"

mkdir -p "$LOG_DIR"
exec > >(tee -a "$REPORT") 2>&1

echo "=== [1/4] Git & Hygiene Audit ==="
git -C "$REPO_DIR" fetch origin main --quiet
HEAD_SHA="$(git -C "$REPO_DIR" rev-parse HEAD)"
ORIGIN_SHA="$(git -C "$REPO_DIR" rev-parse origin/main)"
COUNTS="$(git -C "$REPO_DIR" rev-list --left-right --count origin/main...HEAD)"
echo "HEAD=$HEAD_SHA ORIGIN=$ORIGIN_SHA COUNTS(behind ahead)=$COUNTS"
test "$HEAD_SHA" = "$ORIGIN_SHA"
test -z "$(git -C "$REPO_DIR" status --porcelain)"
test ! -f "$REPO_DIR/fix-hidden-failures.sh"

echo "=== [2/4] Device Page Size & Vulkan ICD Probe ==="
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

echo "=== [3/4] PE Router Guard & Binary Checks ==="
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

echo "=== [4/4] Readiness Gate Summary ==="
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
