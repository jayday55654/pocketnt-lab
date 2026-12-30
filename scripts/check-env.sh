#!/usr/bin/env bash
set -euo pipefail

LOG_DIR="${1:-logs}"
mkdir -p "$LOG_DIR"

STAMP="$(date -u +%Y%m%dT%H%M%SZ)"
LOG_FILE="$LOG_DIR/env-${STAMP}-$$.log"

page_size="$(getconf PAGESIZE 2>/dev/null || echo unknown)"

soc_model="unknown"
if [ -r /proc/cpuinfo ]; then
  soc_model="$(awk -F': ' '/^Hardware|^model name/ {print $2; exit}' /proc/cpuinfo || true)"
fi
if [ -z "$soc_model" ]; then
  soc_model="$(uname -m 2>/dev/null || echo unknown)"
fi

if command -v getprop >/dev/null 2>&1; then
  vulkan_prop="$(getprop ro.hardware.vulkan 2>/dev/null || true)"
else
  vulkan_prop="unavailable (no getprop on host)"
fi

{
  echo "Timestamp: $STAMP"
  echo "Host: $(uname -srm 2>/dev/null || echo unknown)"
  echo "Page size: $page_size"
  echo "SoC model: $soc_model"
  echo "ro.hardware.vulkan: ${vulkan_prop:-unknown}"
} > "$LOG_FILE"

echo "$LOG_FILE"
