#!/usr/bin/env bash
set -euo pipefail

# Runs the PocketNT probe on a connected phone over adb, pulls the
# machine-readable JSON device report, validates it against the schema, and
# saves it to OUT (default build/device-report.json).
OUT="${1:-build/device-report.json}"
PROBE="${PROBE:-build/apk/pocketnt_probe}"
PROBE_LIB="${PROBE_LIB:-build/apk/native/libpocketnt_gpu_vk.so}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SCHEMA="${SCHEMA:-$ROOT/tests/device_report_schema.py}"

if ! command -v adb >/dev/null 2>&1; then
  echo "FAIL: adb not found in PATH" >&2
  exit 2
fi
if [ ! -f "$PROBE" ]; then
  echo "FAIL: probe not found: $PROBE (run ./scripts/build-apk.sh build/apk)" >&2
  exit 2
fi
if [ ! -f "$PROBE_LIB" ]; then
  echo "FAIL: probe library not found: $PROBE_LIB (run ./scripts/build-apk.sh build/apk)" >&2
  exit 2
fi
if [ ! -f "$SCHEMA" ]; then
  echo "FAIL: schema validator not found: $SCHEMA" >&2
  exit 2
fi
STATE="$(adb get-state 2>&1 | tr -d '\r' || true)"
if [ "$STATE" != "device" ]; then
  echo "FAIL: no ready Android device or emulator (adb get-state: ${STATE:-empty})" >&2
  exit 2
fi

echo "Pushing probe to /data/local/tmp ..."
adb push "$PROBE" /data/local/tmp/pocketnt_probe >/dev/null
adb push "$PROBE_LIB" /data/local/tmp/libpocketnt_gpu_vk.so >/dev/null
adb shell chmod 755 /data/local/tmp/pocketnt_probe

RAW="$(adb shell "LD_LIBRARY_PATH=/data/local/tmp /data/local/tmp/pocketnt_probe" 2>&1 | tr -d '\r' || true)"
RAW_LOG="${OUT%.json}.log"
mkdir -p "$(dirname "$OUT")"
printf '%s\n' "$RAW" > "$RAW_LOG"

REPORT_LINE="$(printf '%s\n' "$RAW" | grep -m 1 '^PocketNT report: ' || true)"
if [ -z "$REPORT_LINE" ]; then
  echo "FAIL: probe did not emit a 'PocketNT report: ' line" >&2
  printf '%s\n' "$RAW" >&2
  exit 1
fi
printf '%s\n' "${REPORT_LINE#PocketNT report: }" > "$OUT"
if ! python3 "$SCHEMA" "$OUT"; then
  echo "FAIL: pulled device report does not match the schema: $OUT" >&2
  exit 1
fi
echo "device report: $OUT"
echo "raw probe log: $RAW_LOG"
python3 - "$OUT" <<'PY'
import json
import sys

report = json.load(open(sys.argv[1], "r", encoding="utf-8"))
cpu = report["cpu"]
vk = report["vulkan"]
print(f"arch={report['arch']['abi']} page={report['page']['size_bytes']} "
      f"shim={report['page']['requires_16k_shim']} cpu_gate={cpu['gate']}")
if vk["status"] == 0:
    print(f"vulkan={vk['api_version']} provider={vk['provider']} "
          f"driver=\"{vk['driver']}\" device=\"{vk['device']}\" "
          f"vendor={vk['vendor']} gpu_family={vk['gpu_family']}")
    print(f"android_surface={vk['android_surface']} bcn={vk['bcn']} "
          f"external_memory_fd={vk['external_memory_fd']} dma_buf={vk['dma_buf']} "
          f"gpl={vk['gpl']} software={vk['software']}")
else:
    print(f"vulkan=unavailable fallback_reason=\"{vk['fallback_reason']}\"")
print(f"triangle={report['triangle']['status']} turnip_ready={report['turnip']['ready']}")
PY
