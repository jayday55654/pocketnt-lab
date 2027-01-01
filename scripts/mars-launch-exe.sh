#!/usr/bin/env bash
set -euo pipefail

EXE_PATH="${1:-}"
shift || true

if [ -z "$EXE_PATH" ] || [ ! -f "$EXE_PATH" ]; then
  echo "Usage: $0 <path-to-windows.exe> [args...]" >&2
  exit 1
fi

# Read COFF machine field (uint16 LE) from the PE header via python3.
# Plain 0x8664 goes to Wine+Box64. ARM64EC/ARM64X hybrid images keep 0x8664
# and carry CHPE metadata in the Load Config directory; route them to ARM64.
detect_machine() {
  local f="$1"
  if command -v python3 >/dev/null 2>&1; then
    python3 - "$f" <<'PY'
import os
import struct
import sys

path = sys.argv[1]


def has_chpe_metadata(fp, size, pe_off):
    def rd(off, n):
        if off < 0 or n < 0 or off + n > size:
            return None
        fp.seek(off)
        data = fp.read(n)
        return data if len(data) == n else None

    coff = rd(pe_off + 4, 20)
    if coff is None:
        return False
    nsec = struct.unpack_from("<H", coff, 2)[0]
    opt_size = struct.unpack_from("<H", coff, 16)[0]
    if opt_size < 240 or nsec == 0 or nsec > 96:
        return False
    opt = rd(pe_off + 24, 240)
    if opt is None or struct.unpack_from("<H", opt, 0)[0] != 0x20B:
        return False
    num_dirs = struct.unpack_from("<I", opt, 108)[0]
    image_base = struct.unpack_from("<Q", opt, 24)[0]
    size_of_image = struct.unpack_from("<I", opt, 56)[0]
    if num_dirs < 11 or image_base == 0 or size_of_image == 0:
        return False
    lc_rva, lc_size = struct.unpack_from("<II", opt, 192)
    if lc_rva == 0 or lc_size < 208:
        return False
    sec_off = pe_off + 24 + opt_size
    if sec_off + nsec * 40 > size:
        return False
    sections = []
    for i in range(nsec):
        sh = rd(sec_off + i * 40, 40)
        if sh is None:
            return False
        vsize, va, raw_size, raw = struct.unpack_from("<IIII", sh, 8)
        sections.append((va, vsize, raw, raw_size))

    def rva_to_off(rva, need):
        for va, vsize, raw, raw_size in sections:
            span = max(vsize, raw_size)
            if span == 0 or rva < va:
                continue
            delta = rva - va
            if delta >= span:
                continue
            if delta > raw_size or need > raw_size - delta:
                return None
            off = raw + delta
            if off > size or need > size - off:
                return None
            return off
        return None

    lc_off = rva_to_off(lc_rva, 208)
    if lc_off is None:
        return False
    ptr = rd(lc_off + 200, 8)
    if ptr is None:
        return False
    chpe_va = struct.unpack("<Q", ptr)[0]
    if chpe_va < image_base:
        return False
    chpe_rva = chpe_va - image_base
    if chpe_rva >= size_of_image or chpe_rva > 0xFFFFFFFF:
        return False
    chpe_off = rva_to_off(chpe_rva, 4)
    if chpe_off is None:
        return False
    version_raw = rd(chpe_off, 4)
    if version_raw is None:
        return False
    version = struct.unpack("<I", version_raw)[0]
    return 1 <= version <= 3


with open(path, "rb") as fp:
    size = os.fstat(fp.fileno()).st_size
    dos = fp.read(0x40) if size >= 0x40 else b""
    if len(dos) < 0x40 or dos[:2] != b"MZ":
        print("INVALID")
        sys.exit(0)
    pe_off = struct.unpack_from("<I", dos, 0x3C)[0]
    if pe_off < 0x40 or pe_off + 24 > size:
        print("INVALID")
        sys.exit(0)
    fp.seek(pe_off)
    pe = fp.read(24)
    if len(pe) < 24 or pe[:4] != b"PE\x00\x00":
        print("INVALID")
        sys.exit(0)
    machine = struct.unpack_from("<H", pe, 4)[0]
    if machine == 0x8664 and has_chpe_metadata(fp, size, pe_off):
        print("0x8664-CHPE")
    else:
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
  0xAA64|0xA641|0xA64E|0x8664-CHPE)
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
