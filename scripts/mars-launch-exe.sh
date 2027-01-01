#!/usr/bin/env bash
set -euo pipefail

EXE_PATH="${1:-}"
shift || true

if [ -z "$EXE_PATH" ] || [ ! -f "$EXE_PATH" ]; then
  echo "Usage: $0 <path-to-windows.exe> [args...]" >&2
  exit 1
fi

# Read COFF machine field (uint16 LE) from PE header via python3
detect_machine() {
  local f="$1"
  if command -v python3 >/dev/null 2>&1; then
    python3 - "$f" <<'PY'
import struct, sys
with open(sys.argv[1], "rb") as fp:
    data = fp.read(4096)
if len(data) < 0x40 or data[:2] != b"MZ":
    print("INVALID")
    sys.exit(0)
pe_off = struct.unpack_from("<I", data, 0x3C)[0]
if pe_off + 6 > len(data):
    with open(sys.argv[1], "rb") as fp:
        fp.seek(pe_off)
        hdr = fp.read(6)
else:
    hdr = data[pe_off:pe_off+6]
if len(hdr) < 6 or hdr[:4] != b"PE\x00\x00":
    print("INVALID")
    sys.exit(0)
machine = struct.unpack_from("<H", hdr, 4)[0]
print(f"0x{machine:04X}")
PY
  else
    echo "NO_PYTHON"
  fi
}

# Resolve a binary from an explicit override, Termux/DroidDesk paths, or PATH
resolve_bin() {
  local explicit="$1"
  local name="$2"
  shift 2
  local candidate

  # 1. Explicit env var override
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

  # 2. Known Termux / DroidDesk locations
  for candidate in "$@"; do
    if [ -x "$candidate" ]; then
      echo "$candidate"
      return 0
    fi
  done

  # 3. Fallback to PATH
  if command -v "$name" >/dev/null 2>&1; then
    command -v "$name"
    return 0
  fi

  return 1
}

TERMUX_PREFIX="${PREFIX:-/data/data/com.termux/files/usr}"
TERMUX_HOME="${HOME:-/data/data/com.termux/files/home}"

BOX64_CANDIDATES=(
  "$TERMUX_PREFIX/bin/box64"
  "$TERMUX_PREFIX/opt/box64/bin/box64"
  "$TERMUX_HOME/.local/bin/box64"
  "$TERMUX_HOME/DroidDesk/bin/box64"
  "/data/data/com.termux/files/usr/bin/box64"
  "/data/data/com.termux/files/usr/glibc/bin/box64"
  "/data/data/com.droiddesk/files/usr/bin/box64"
  "/data/data/com.droiddesk/files/home/bin/box64"
  "/data/data/com.droiddesk/files/rootfs/usr/local/bin/box64"
  "/data/data/com.droiddesk/files/rootfs/usr/bin/box64"
  "/sdcard/DroidDesk/bin/box64"
)

WINE_CANDIDATES=(
  "$TERMUX_PREFIX/bin/wine"
  "$TERMUX_PREFIX/bin/wine64"
  "$TERMUX_PREFIX/opt/wine/bin/wine"
  "$TERMUX_PREFIX/opt/wine/bin/wine64"
  "$TERMUX_HOME/.local/bin/wine"
  "$TERMUX_HOME/DroidDesk/wine/bin/wine"
  "$TERMUX_HOME/DroidDesk/wine/bin/wine64"
  "/data/data/com.termux/files/usr/bin/wine"
  "/data/data/com.termux/files/usr/glibc/bin/wine"
  "/data/data/com.termux/files/usr/opt/wine/bin/wine"
  "/data/data/com.droiddesk/files/usr/bin/wine"
  "/data/data/com.droiddesk/files/rootfs/opt/wine/bin/wine"
  "/data/data/com.droiddesk/files/rootfs/opt/wine/bin/wine64"
  "/data/data/com.droiddesk/files/rootfs/usr/bin/wine"
  "/data/data/com.droiddesk/files/rootfs/usr/bin/wine64"
  "/sdcard/DroidDesk/wine/bin/wine"
)

MACHINE="$(detect_machine "$EXE_PATH")"
echo "[mars-router] Target:  $EXE_PATH"
echo "[mars-router] Machine: $MACHINE"

case "$MACHINE" in
  0xAA64|0xA641|0xA64E)
    echo "[mars-router] Selected engine: ARM64 User-Mode NT (no VM)"
    if [ -n "${POCKETNT_ARM64_BIN:-}" ] && [ -x "${POCKETNT_ARM64_BIN}" ]; then
      exec "$POCKETNT_ARM64_BIN" "$EXE_PATH" "$@"
    else
      echo "[mars-router] Ready to dispatch, but POCKETNT_ARM64_BIN is not set yet." >&2
      echo "[mars-router] Export POCKETNT_ARM64_BIN=/path/to/runner to launch natively." >&2
      exit 2
    fi
    ;;
  0x8664|0x014C)
    echo "[mars-router] Selected engine: PC Game Translator (Wine + Box64 + DXVK/VKD3D)"
    BOX64_BIN="$(resolve_bin "${MARS_BOX64_BIN:-}" "box64" "${BOX64_CANDIDATES[@]}" || true)"
    WINE_BIN="$(resolve_bin "${MARS_WINE_BIN:-}" "wine" "${WINE_CANDIDATES[@]}" || true)"

    if [ -n "$BOX64_BIN" ] && [ -n "$WINE_BIN" ]; then
      echo "[mars-router] Found box64: $BOX64_BIN"
      echo "[mars-router] Found wine:  $WINE_BIN"
      exec "$BOX64_BIN" "$WINE_BIN" "$EXE_PATH" "$@"
    else
      [ -z "$BOX64_BIN" ] && echo "[mars-router] Missing box64 (checked MARS_BOX64_BIN, Termux, DroidDesk, PATH)." >&2
      [ -z "$WINE_BIN" ]  && echo "[mars-router] Missing wine (checked MARS_WINE_BIN, Termux, DroidDesk, PATH)." >&2
      echo "[mars-router] Install them or export MARS_BOX64_BIN and MARS_WINE_BIN." >&2
      exit 3
    fi
    ;;
  *)
    echo "[mars-router] Unsupported or invalid PE header: $MACHINE" >&2
    exit 4
    ;;
esac
