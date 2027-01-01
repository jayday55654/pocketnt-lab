#!/usr/bin/env bash
set -euo pipefail

EXE_PATH="${1:-}"
shift || true

if [ -z "$EXE_PATH" ] || [ ! -f "$EXE_PATH" ]; then
  echo "Usage: $0 <path-to-windows.exe> [args...]" >&2
  exit 1
fi

# Read COFF machine field (uint16 LE) from PE header via python3 or od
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
    echo "[mars-router] Selected engine: PC Game Translator (Wine + Box64/FEX + DXVK/VKD3D)"
    if command -v "${MARS_BOX64_BIN:-box64}" >/dev/null 2>&1 && command -v "${MARS_WINE_BIN:-wine}" >/dev/null 2>&1; then
      exec "${MARS_BOX64_BIN:-box64}" "${MARS_WINE_BIN:-wine}" "$EXE_PATH" "$@"
    else
      echo "[mars-router] Ready to dispatch, but box64/wine binaries are not installed in PATH." >&2
      echo "[mars-router] Install or point MARS_BOX64_BIN and MARS_WINE_BIN to your container binaries." >&2
      exit 3
    fi
    ;;
  *)
    echo "[mars-router] Unsupported or invalid PE header: $MACHINE" >&2
    exit 4
    ;;
esac
