#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROUTER="$SCRIPT_DIR/mars-launch-exe.sh"
HOME_DIR="${HOME:-/data/data/com.termux/files/home}"
PREFIX_DIR="${PREFIX:-/data/data/com.termux/files/usr}"
REQUIRE_ARM64=0
REQUIRE_PC=0
DRY_RUN=0
EXE_PATH=""

usage() {
  cat <<'USAGE'
Usage: scripts/mars-smoke-probe.sh [--require-arm64] [--require-pc] [--dry-run] [path-to.exe [args...]]

Checks:
  - POCKETNT_ARM64_BIN (default: $HOME/pocketnt-arm64)
  - MARS_BOX64_BIN and MARS_WINE_BIN (with Termux $PREFIX, DroidDesk, PATH fallbacks)
  - Vulkan ICD candidates (MARS_VK_ICD, MARS_VK_ICD_DIR, Turnip/Adreno/system paths)

If path-to.exe is provided, calls scripts/mars-launch-exe.sh after preflight checks.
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
  if [ -n "$explicit" ]; then
    if [ -x "$explicit" ]; then
      echo "$explicit"
      return 0
    fi
    if command -v "$explicit" >/dev/null 2>&1; then
      command -v "$explicit"
      return 0
    fi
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

ARM64_BIN="${POCKETNT_ARM64_BIN:-$HOME_DIR/pocketnt-arm64}"
ARM64_OK=0
if check_exec "POCKETNT_ARM64_BIN" "$ARM64_BIN" 2>/dev/null; then
  ARM64_OK=1
else
  echo "[smoke] WARN POCKETNT_ARM64_BIN not set or not executable"
fi

BOX64_FOUND="$(resolve_optional "${MARS_BOX64_BIN:-}" "box64" \
  "$PREFIX_DIR/bin/box64" \
  "$PREFIX_DIR/opt/box64/bin/box64" \
  "$HOME_DIR/.local/bin/box64" \
  "$HOME_DIR/DroidDesk/bin/box64" \
  "/data/data/com.termux/files/usr/bin/box64" \
  "/data/data/com.termux/files/usr/glibc/bin/box64" \
  "/data/data/com.droiddesk/files/usr/bin/box64" \
  "/data/data/com.droiddesk/files/home/bin/box64" \
  "/data/data/com.droiddesk/files/rootfs/usr/local/bin/box64" \
  "/data/data/com.droiddesk/files/rootfs/usr/bin/box64" \
  "/sdcard/DroidDesk/bin/box64" || true)"
WINE_FOUND="$(resolve_optional "${MARS_WINE_BIN:-}" "wine" \
  "$PREFIX_DIR/bin/wine" \
  "$PREFIX_DIR/bin/wine64" \
  "$PREFIX_DIR/opt/wine/bin/wine" \
  "$PREFIX_DIR/opt/wine/bin/wine64" \
  "$HOME_DIR/.local/bin/wine" \
  "$HOME_DIR/DroidDesk/wine/bin/wine" \
  "$HOME_DIR/DroidDesk/wine/bin/wine64" \
  "/data/data/com.termux/files/usr/bin/wine" \
  "/data/data/com.termux/files/usr/glibc/bin/wine" \
  "/data/data/com.termux/files/usr/opt/wine/bin/wine" \
  "/data/data/com.droiddesk/files/usr/bin/wine" \
  "/data/data/com.droiddesk/files/rootfs/opt/wine/bin/wine" \
  "/data/data/com.droiddesk/files/rootfs/opt/wine/bin/wine64" \
  "/data/data/com.droiddesk/files/rootfs/usr/bin/wine" \
  "/data/data/com.droiddesk/files/rootfs/usr/bin/wine64" \
  "/sdcard/DroidDesk/wine/bin/wine" || true)"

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
if [ -n "${MARS_VK_ICD_DIR:-}" ]; then
  for match in "$MARS_VK_ICD_DIR"/*.json; do
    if [ -e "$match" ]; then
      ICD_CANDIDATES+=("$match")
    fi
  done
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
