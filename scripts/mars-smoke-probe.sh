#!/usr/bin/env bash
set -euo pipefail

ROUTER="./scripts/mars-launch-exe.sh"
PREFIX_DIR="${PREFIX:-/data/data/com.termux/files/usr}"
REQUIRE_ARM64=0
REQUIRE_PC=0
DRY_RUN=0
EXE_PATH=""

usage() {
  cat <<'USAGE'
Usage: scripts/mars-smoke-probe.sh [--require-arm64] [--require-pc] [--dry-run] [path-to.exe [args...]]

Checks:
  - POCKETNT_ARM64_BIN
  - MARS_BOX64_BIN and MARS_WINE_BIN (with Termux $PREFIX / PATH fallbacks)
  - Vulkan ICD candidates (MARS_VK_ICD, Turnip/Adreno/system paths)

If path-to.exe is provided, calls ./scripts/mars-launch-exe.sh after preflight checks.
USAGE
}

while [ "$#" -gt 0 ]; do
  case "$1" in
    --help|-h)
      usage
      exit 0
      ;;
    --require-arm64)
      REQUIRE_ARM64=1
      shift
      ;;
    --require-pc)
      REQUIRE_PC=1
      shift
      ;;
    --dry-run)
      DRY_RUN=1
      shift
      ;;
    --)
      shift
      break
      ;;
    -*)
      echo "[smoke] Unknown flag: $1" >&2
      usage >&2
      exit 2
      ;;
    *)
      EXE_PATH="$1"
      shift
      break
      ;;
  esac
done

check_exec() {
  local label="$1"
  local val="${2:-}"
  if [ -n "$val" ] && [ -x "$val" ]; then
    echo "[smoke] OK   $label -> $val"
    return 0
  fi
  echo "[smoke] MISS $label (${val:-unset})" >&2
  return 1
}

resolve_optional() {
  local explicit="${1:-}"
  local name="$2"
  shift 2
  if [ -n "$explicit" ] && [ -x "$explicit" ]; then
    echo "$explicit"
    return 0
  fi
  local p
  for p in "$@"; do
    if [ -x "$p" ]; then
      echo "$p"
      return 0
    fi
  done
  if command -v "$name" >/dev/null 2>&1; then
    command -v "$name"
    return 0
  fi
  return 1
}

echo "=== Mars Termux Preflight ==="
echo "[smoke] Host page size: $(getconf PAGESIZE 2>/dev/null || echo unknown)"
echo "[smoke] Router:         $ROUTER"
test -x "$ROUTER" || { echo "[smoke] FAIL router not executable: $ROUTER" >&2; exit 1; }

ARM64_OK=0
if check_exec "POCKETNT_ARM64_BIN" "${POCKETNT_ARM64_BIN:-}" 2>/dev/null; then
  ARM64_OK=1
else
  echo "[smoke] WARN POCKETNT_ARM64_BIN not set or not executable"
fi

BOX64_FOUND="$(resolve_optional "${MARS_BOX64_BIN:-}" "box64" \
  "$PREFIX_DIR/bin/box64" \
  "$PREFIX_DIR/glibc/bin/box64" || true)"
WINE_FOUND="$(resolve_optional "${MARS_WINE_BIN:-}" "wine" \
  "$PREFIX_DIR/bin/wine" \
  "$PREFIX_DIR/bin/wine64" \
  "$PREFIX_DIR/glibc/bin/wine" || true)"

PC_OK=0
if [ -n "$BOX64_FOUND" ] && [ -n "$WINE_FOUND" ]; then
  echo "[smoke] OK   box64 -> $BOX64_FOUND"
  echo "[smoke] OK   wine  -> $WINE_FOUND"
  PC_OK=1
else
  [ -n "$BOX64_FOUND" ] && echo "[smoke] OK   box64 -> $BOX64_FOUND" || echo "[smoke] WARN box64 not found"
  [ -n "$WINE_FOUND" ]  && echo "[smoke] OK   wine  -> $WINE_FOUND"  || echo "[smoke] WARN wine not found"
fi

echo "=== Vulkan ICD Probe ==="
ICD_FOUND=0
ICD_CANDIDATES=()
if [ -n "${MARS_VK_ICD:-}" ]; then
  ICD_CANDIDATES+=("$MARS_VK_ICD")
fi
for pattern in \
  "$PREFIX_DIR/share/vulkan/icd.d/*.json" \
  "$PREFIX_DIR/lib/libvulkan_freedreno.so" \
  "$PREFIX_DIR/lib/libvulkan_turnip.so" \
  "/vendor/etc/vulkan/icd.d/*.json" \
  "/vendor/lib64/hw/vulkan.*.so" \
  "/system/lib64/hw/vulkan.*.so"; do
  for match in $pattern; do
    if [ -e "$match" ]; then
      ICD_CANDIDATES+=("$match")
    fi
  done
done

if [ "${#ICD_CANDIDATES[@]}" -eq 0 ]; then
  echo "[smoke] WARN no Vulkan ICD files matched Termux/system paths"
else
  for icd in "${ICD_CANDIDATES[@]}"; do
    if [ -r "$icd" ]; then
      echo "[smoke] OK   icd -> $icd"
      ICD_FOUND=1
    else
      echo "[smoke] SKIP icd unreadable (Android sandbox): $icd"
    fi
  done
fi

if [ "$REQUIRE_ARM64" -eq 1 ] && [ "$ARM64_OK" -ne 1 ]; then
  echo "[smoke] FAIL --require-arm64 not satisfied" >&2
  exit 1
fi
if [ "$REQUIRE_PC" -eq 1 ] && [ "$PC_OK" -ne 1 ]; then
  echo "[smoke] FAIL --require-pc not satisfied" >&2
  exit 1
fi

if [ -n "$EXE_PATH" ]; then
  test -f "$EXE_PATH" || { echo "[smoke] FAIL target exe missing: $EXE_PATH" >&2; exit 1; }
  if [ "$DRY_RUN" -eq 1 ]; then
    echo "[smoke] DRY-RUN would invoke: $ROUTER $EXE_PATH $*"
    exit 0
  fi
  echo "[smoke] Launching via $ROUTER ..."
  exec "$ROUTER" "$EXE_PATH" "$@"
fi

if [ "$ARM64_OK" -eq 0 ] && [ "$PC_OK" -eq 0 ] && [ "$ICD_FOUND" -eq 0 ]; then
  echo "[smoke] RESULT: no runtimes or readable ICDs detected yet (exit 2)" >&2
  exit 2
fi

echo "[smoke] RESULT: preflight complete"
