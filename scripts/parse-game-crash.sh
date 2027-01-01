#!/usr/bin/env bash
set -euo pipefail

INPUT_FILE="${1:-}"
OUT_DIR="${LOG_DIR:-logs}"

case "$INPUT_FILE" in
  -h|--help)
    echo "usage: $0 [logcat-file]" >&2
    echo "Parses a logcat file (or captures the current device log) and writes a crash report to \$LOG_DIR (default: logs)." >&2
    exit 0
    ;;
esac

mkdir -p "$OUT_DIR"

STAMP="$(date -u +%Y%m%dT%H%M%SZ 2>/dev/null || date +%s)"
RAW_LOG="$OUT_DIR/raw-logcat-${STAMP}.log"
REPORT_FILE="$OUT_DIR/crash-report-${STAMP}.txt"

if [ -n "$INPUT_FILE" ]; then
  if [ ! -f "$INPUT_FILE" ]; then
    echo "Error: log file not found: $INPUT_FILE" >&2
    exit 1
  fi
  cp "$INPUT_FILE" "$RAW_LOG"
else
  if command -v adb >/dev/null 2>&1 && adb get-state >/dev/null 2>&1; then
    adb logcat -d -v time > "$RAW_LOG"
  elif command -v logcat >/dev/null 2>&1; then
    logcat -d -v time > "$RAW_LOG" 2>/dev/null || true
  else
    echo "Error: no input file provided and neither 'adb' nor 'logcat' is available." >&2
    exit 1
  fi
fi

if [ ! -s "$RAW_LOG" ]; then
  echo "Warning: captured log is empty ($RAW_LOG). Check ADB/logcat permissions." >&2
  exit 1
fi

VK_REGEX='(vulkan|vkCreate|vkQueue|VK_ERROR|icd|turnip|adreno|ANGLE|libvulkan|pocketnt-vk)'
DL_REGEX='(dlopen|dlsym|dlclose|dlerror|CANNOT LINK EXECUTABLE|linker64|reloc|soname|library ".*".*not found)'
PF_REGEX='(SIGSEGV|SIGBUS|Fatal signal|page fault|fault addr|si_code|MAP_FAILED|mmap.*failed|16384|4096|out of memory|Abort message)'

count_matches() {
  local pattern="$1"
  { grep -iE "$pattern" "$RAW_LOG" || true; } | wc -l | tr -d ' '
}

VK_COUNT="$(count_matches "$VK_REGEX")"
DL_COUNT="$(count_matches "$DL_REGEX")"
PF_COUNT="$(count_matches "$PF_REGEX")"

{
  echo "=== Pocket desktop Crash Parser ==="
  echo "Timestamp (UTC): $(date -u 2>/dev/null || date)"
  echo "Source:          ${INPUT_FILE:-live-logcat}"
  echo "Raw log saved:   $RAW_LOG"
  echo ""
  echo "Summary Counts:"
  echo "  Vulkan / ICD:      $VK_COUNT"
  echo "  dlopen / Linker:   $DL_COUNT"
  echo "  Page-Fault / Sig:  $PF_COUNT"
  echo ""
  echo "--- [1] Vulkan & Driver Errors ---"
  grep -iE "$VK_REGEX" "$RAW_LOG" | tail -n 100 || true
  echo ""
  echo "--- [2] dlopen & Dynamic Linker Errors ---"
  grep -iE "$DL_REGEX" "$RAW_LOG" | tail -n 100 || true
  echo ""
  echo "--- [3] Page Faults, Signals & Memory Errors ---"
  grep -iE "$PF_REGEX" "$RAW_LOG" | tail -n 100 || true
} > "$REPORT_FILE"

cat "$REPORT_FILE"
echo ""
echo "Report written to: $REPORT_FILE"
