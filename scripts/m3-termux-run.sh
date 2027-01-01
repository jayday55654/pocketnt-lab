#!/usr/bin/env bash
# PocketNT Lab M3 S22 Termux runner (shortest path to a real Windows app).
#
# Runs inside Termux on the Galaxy S22 (aarch64 Android/Bionic). No PC, no adb,
# no root. It downloads the pinned runtime files (exact size + SHA-256),
# extracts .wcp + prefixPack.txz, stages the prefix, builds
# libandroid-sysvshm.so from pinned GameNative/proton-wine source, compiles
# hello_x64.exe / hello_i386.exe with Termux LLVM-MinGW, proves real .exe
# stdout, then starts Termux:X11 and launches notepad.exe (or --app <path>).
#
# Milestone 3 turns PASS only when hello_x64.exe and hello_i386.exe print the
# exact markers with exit 0 in the logs of this real device run.
set -u

usage() {
  cat <<'EOF'
Usage: scripts/m3-termux-run.sh [--no-gui] [--app <path-to-exe>]

  --no-gui        Stop after the hello_x64.exe / hello_i386.exe proof.
  --app <exe>     Launch this .exe on Termux:X11 instead of notepad.exe.
  -h, --help      Show this help.

Needs (Termux on the S22):
  pkg install -y x11-repo
  pkg install -y git python curl tar zstd xz-utils clang lld llvm-mingw-w64 \
                 libx11 libxext termux-x11-nightly libc++
  Termux:X11 app installed for the visible Notepad window.
Logs: ~/pocketnt-m3/logs/<timestamp>/
EOF
}

NO_GUI=0
APP_EXE=""
while [ $# -gt 0 ]; do
  case "$1" in
    --no-gui) NO_GUI=1 ;;
    --app)
      shift
      APP_EXE="${1:-}"
      [ -n "$APP_EXE" ] || { echo "ERROR: --app needs a path" >&2; exit 2; }
      ;;
    -h|--help) usage; exit 0 ;;
    *) echo "ERROR: unknown argument: $1" >&2; usage >&2; exit 2 ;;
  esac
  shift
done

TERMUX_PREFIX="${PREFIX:-/data/data/com.termux/files/usr}"
if [ ! -d "$TERMUX_PREFIX" ] || [ "$(uname -m 2>/dev/null)" != "aarch64" ]; then
  echo "ERROR: run this inside Termux on the ARM64 phone (PREFIX=$TERMUX_PREFIX, arch=$(uname -m 2>/dev/null))." >&2
  exit 1
fi
if [ "$TERMUX_PREFIX" != "/data/data/com.termux/files/usr" ]; then
  echo "WARN: PREFIX=$TERMUX_PREFIX; the .wcp RUNPATH is /data/data/com.termux/files/usr/lib." >&2
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="${POCKETNT_M3_REPO:-$(cd "$SCRIPT_DIR/.." && pwd)}"
MANIFEST="$REPO/config/runtime-manifest.json"
[ -f "$MANIFEST" ] || { echo "ERROR: manifest not found: $MANIFEST (run from a pocketnt-lab checkout)" >&2; exit 1; }
for src in tests/m3-smoke/hello_x64.c tests/m3-smoke/hello_i386.c; do
  [ -f "$REPO/$src" ] || { echo "ERROR: missing $REPO/$src" >&2; exit 1; }
done

MISSING_PKGS=""
need_cmd() { command -v "$1" >/dev/null 2>&1 || MISSING_PKGS="$MISSING_PKGS $2"; }
need_cmd python3 python
need_cmd curl curl
need_cmd tar tar
need_cmd zstd zstd
need_cmd xz xz-utils
need_cmd sha256sum coreutils
need_cmd stat coreutils
need_cmd clang clang
need_cmd x86_64-w64-mingw32-clang llvm-mingw-w64
need_cmd i686-w64-mingw32-clang llvm-mingw-w64
if [ -n "$MISSING_PKGS" ]; then
  echo "ERROR: install missing Termux packages first:" >&2
  echo "  pkg install -y x11-repo" >&2
  echo "  pkg install -y$MISSING_PKGS libx11 libxext termux-x11-nightly libc++" >&2
  exit 1
fi
# winex11.so NEEDED names are unversioned libX11.so / libXext.so (Termux ships
# libX11.so + libX11.so.6 and libXext.so).
for lib in libX11.so libXext.so; do
  if [ ! -e "$TERMUX_PREFIX/lib/$lib" ]; then
    echo "ERROR: missing $TERMUX_PREFIX/lib/$lib. Run: pkg install -y libx11 libxext (and pkg install -y x11-repo for termux-x11-nightly)" >&2
    exit 1
  fi
done

RUN="$HOME/pocketnt-m3"
DL="$RUN/downloads"
RUNTIME="$RUN/runtime"
PFX="$RUN/prefix"
PREFIX_WINE="$PFX/.wine"
BIN="$RUN/bin"
WINE_HOME="$RUN/home"
TMP="$RUN/tmp"
SRC="$RUN/src"
LIB="$RUN/lib"
STAMP="$(date +%Y%m%d-%H%M%S)"
LOG="$RUN/logs/$STAMP"
mkdir -p "$DL" "$RUN" "$BIN" "$WINE_HOME" "$TMP" "$SRC" "$LIB" "$LOG"
export TMPDIR="$TMP"

echo "== PocketNT Lab M3 Termux runner =="
echo "device : $(uname -a)"
echo "prefix : $TERMUX_PREFIX"
echo "repo   : $REPO"
echo "logs   : $LOG"
echo

python3 - "$MANIFEST" > "$RUN/files.txt" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as fh:
    manifest = json.load(fh)
for part in manifest.get("required", []):
    for item in part.get("files", []):
        print(item["name"], item["url"], item["sha256"], item["size_bytes"])
PY
[ -s "$RUN/files.txt" ] || { echo "ERROR: no required files in $MANIFEST" >&2; exit 1; }

download_pinned() { # name url sha size
  local name="$1" url="$2" sha="$3" size="$4" dest="$DL/$1" got act
  if [ -f "$dest" ]; then
    got="$(stat -c '%s' "$dest" 2>/dev/null || echo 0)"
    act="$(sha256sum "$dest" 2>/dev/null | cut -d' ' -f1)"
    if [ "$got" = "$size" ] && [ "$act" = "$sha" ]; then
      echo "cached  : $name ($size bytes, sha256 ok)"
      return 0
    fi
  fi
  echo "download: $name ($size bytes) ..."
  rm -f "$dest.part"
  if ! curl -fL --retry 5 --retry-delay 3 -o "$dest.part" "$url"; then
    rm -f "$dest.part"
    echo "ERROR: download failed: $name ($url)" >&2
    exit 1
  fi
  got="$(stat -c '%s' "$dest.part")"
  if [ "$got" != "$size" ]; then
    rm -f "$dest.part"
    echo "ERROR: size mismatch for $name: got $got, expected $size" >&2
    exit 1
  fi
  act="$(sha256sum "$dest.part" | cut -d' ' -f1)"
  if [ "$act" != "$sha" ]; then
    rm -f "$dest.part"
    echo "ERROR: SHA-256 mismatch for $name: got $act, expected $sha" >&2
    exit 1
  fi
  mv -f "$dest.part" "$dest"
  echo "verified: $name"
}

while read -r name url sha size; do
  [ -n "$name" ] || continue
  download_pinned "$name" "$url" "$sha" "$size"
done < "$RUN/files.txt"
echo

SYSVSHM_COMMIT=ad1a826e2c9932c0a4478450ffecf8ba79245e52
SYSVSHM_DIR="$SRC/android_sysvshm"
mkdir -p "$SYSVSHM_DIR/sys"
fetch_pinned_src() { # url dest sha
  local url="$1" dest="$2" sha="$3" act
  if [ -f "$dest" ]; then
    act="$(sha256sum "$dest" | cut -d' ' -f1)"
    if [ "$act" = "$sha" ]; then return 0; fi
  fi
  rm -f "$dest.part"
  curl -fsSL --retry 5 --retry-delay 3 -o "$dest.part" "$url" || return 1
  act="$(sha256sum "$dest.part" | cut -d' ' -f1)"
  if [ "$act" != "$sha" ]; then
    rm -f "$dest.part"
    return 1
  fi
  mv -f "$dest.part" "$dest"
  return 0
}
echo "source  : pinned android_sysvshm.c + sys/shm.h (GameNative/proton-wine $SYSVSHM_COMMIT)"
fetch_pinned_src \
  "https://raw.githubusercontent.com/GameNative/proton-wine/$SYSVSHM_COMMIT/android/android_sysvshm/android_sysvshm.c" \
  "$SYSVSHM_DIR/android_sysvshm.c" \
  d64750d46671bd463253d261db74d582d7351ab202530deec44e85e329f48fed \
  || { echo "ERROR: pinned android_sysvshm.c fetch/checksum failed" >&2; exit 1; }
fetch_pinned_src \
  "https://raw.githubusercontent.com/GameNative/proton-wine/$SYSVSHM_COMMIT/android/android_sysvshm/sys/shm.h" \
  "$SYSVSHM_DIR/sys/shm.h" \
  2f27ccff10255fccded9a789a86f47c23330cf962fe6a9558d130663c9841327 \
  || { echo "ERROR: pinned sys/shm.h fetch/checksum failed" >&2; exit 1; }
echo "build   : libandroid-sysvshm.so (Termux clang, 16 KB ELF alignment)"
clang -Wall -std=gnu99 -shared -fPIC -I"$SYSVSHM_DIR" \
  -Wl,-soname,libandroid-sysvshm.so \
  -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384 \
  -o "$LIB/libandroid-sysvshm.so" "$SYSVSHM_DIR/android_sysvshm.c" \
  || { echo "ERROR: libandroid-sysvshm.so build failed" >&2; exit 1; }
echo

WCP_NAME="proton-11.0-3-arm64ec.wcp"
WCP_SHA="$(while read -r n u s z; do [ "$n" = "$WCP_NAME" ] && echo "$s"; done < "$RUN/files.txt")"
if [ ! -f "$RUNTIME/lib/wine/aarch64-unix/ntdll.so" ] || [ "$(cat "$RUNTIME/.wcp-sha" 2>/dev/null || true)" != "$WCP_SHA" ]; then
  echo "extract : $WCP_NAME -> $RUNTIME"
  rm -rf "$RUNTIME"
  mkdir -p "$RUNTIME"
  zstd -dc "$DL/$WCP_NAME" | tar -xf - -C "$RUNTIME" \
    || { echo "ERROR: .wcp extract failed" >&2; exit 1; }
  printf '%s\n' "$WCP_SHA" > "$RUNTIME/.wcp-sha"
else
  echo "cached  : extracted .wcp runtime"
fi
for p in bin/wineserver lib/wine/aarch64-unix/wine lib/wine/aarch64-unix/ntdll.so \
         lib/wine/aarch64-windows/ntdll.dll lib/wine/i386-windows/ntdll.dll \
         prefixPack.txz profile.json; do
  [ -e "$RUNTIME/$p" ] || { echo "ERROR: extracted .wcp missing $p" >&2; exit 1; }
done
install -m 755 "$DL/wine-preloader-16k" "$RUNTIME/lib/wine/aarch64-unix/wine-preloader"
chmod 755 "$RUNTIME/lib/wine/aarch64-unix/wine" "$RUNTIME/bin/wineserver" 2>/dev/null || true
install -m 644 "$LIB/libandroid-sysvshm.so" "$RUNTIME/lib/wine/aarch64-unix/libandroid-sysvshm.so"
cp -f "$LIB/libandroid-sysvshm.so" "$TERMUX_PREFIX/lib/libandroid-sysvshm.so" \
  || { echo "ERROR: cannot install libandroid-sysvshm.so into $TERMUX_PREFIX/lib" >&2; exit 1; }
cp -f "$DL/box64ec.dll" "$DL/wowbox64.dll" "$RUNTIME/lib/wine/aarch64-windows/"
echo

if [ ! -f "$PREFIX_WINE/system.reg" ] || [ ! -d "$PREFIX_WINE/drive_c/windows/system32" ]; then
  echo "extract : prefixPack.txz -> $PFX"
  rm -rf "$PFX"
  mkdir -p "$PFX"
  xz -dc "$RUNTIME/prefixPack.txz" | tar -xf - -C "$PFX" \
    || { echo "ERROR: prefixPack.txz extract failed" >&2; exit 1; }
else
  echo "cached  : extracted prefix"
fi
[ -f "$PREFIX_WINE/system.reg" ] || { echo "ERROR: prefix extraction missing .wine/system.reg" >&2; exit 1; }

echo "stage   : copying PE files into prefix system32/syswow64 ..."
python3 - "$RUNTIME" "$PREFIX_WINE" <<'PY'
import os
import shutil
import sys

runtime, pfx = sys.argv[1:3]
pairs = [
    (os.path.join(runtime, "lib/wine/aarch64-windows"),
     os.path.join(pfx, "drive_c/windows/system32"), "system32"),
    (os.path.join(runtime, "lib/wine/i386-windows"),
     os.path.join(pfx, "drive_c/windows/syswow64"), "syswow64"),
]
for src, dst, label in pairs:
    os.makedirs(dst, exist_ok=True)
    count = 0
    for name in sorted(os.listdir(src)):
        sp = os.path.join(src, name)
        dp = os.path.join(dst, name)
        if os.path.islink(sp) or not os.path.isfile(sp) or name.endswith(".a"):
            continue
        shutil.copy2(sp, dp)
        count += 1
    print(f"{label}: copied {count} files")
PY
cp -f "$DL/box64ec.dll" "$DL/wowbox64.dll" "$PREFIX_WINE/drive_c/windows/system32/"
rm -rf "$PREFIX_WINE/dosdevices"
mkdir -p "$PREFIX_WINE/dosdevices"
ln -s ../drive_c "$PREFIX_WINE/dosdevices/c:"
ln -s / "$PREFIX_WINE/dosdevices/z:"
echo

echo "compile : hello_x64.exe / hello_i386.exe (Termux LLVM-MinGW)"
x86_64-w64-mingw32-clang -O2 -o "$BIN/hello_x64.exe" "$REPO/tests/m3-smoke/hello_x64.c" \
  || { echo "ERROR: hello_x64.exe compile failed" >&2; exit 1; }
i686-w64-mingw32-clang -O2 -o "$BIN/hello_i386.exe" "$REPO/tests/m3-smoke/hello_i386.c" \
  || { echo "ERROR: hello_i386.exe compile failed" >&2; exit 1; }
REG="$BIN/m3-box64-wow64.reg"
python3 - "$REG" <<'PY'
import sys

path = sys.argv[1]
text = (
    "REGEDIT4\r\n\r\n"
    "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\amd64]\r\n"
    "@=\"box64ec.dll\"\r\n\r\n"
    "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\x86]\r\n"
    "@=\"wowbox64.dll\"\r\n"
)
with open(path, "wb") as fh:
    fh.write(text.encode("utf-8"))
PY
echo

WINE="$RUNTIME/lib/wine/aarch64-unix/wine"
wine_base_env() {
  unset HODLL HODLL64 WAYLAND_DISPLAY XDG_SESSION_TYPE LD_LIBRARY_PATH WINEDEBUG DISPLAY
  export HOME="$WINE_HOME"
  export WINEPREFIX="$PREFIX_WINE"
  export TMPDIR="$TMP"
  export PATH="$RUNTIME/bin:$PATH"
  export WINESERVER="$RUNTIME/bin/wineserver"
  export WINELOADER="$WINE"
  export WINEDLLOVERRIDES="mscoree,mshtml="
  export WINEDEBUG="+loaddll"
  export BOX64_NOBANNER=1
  export BOX64_LOG=0
}
run_wine() { # logfile args...
  local log="$1"
  shift
  ( wine_base_env; "$WINE" "$@" ) > "$log" 2>&1
}
show_errors() { # logfile
  grep -niE 'CANNOT LINK|not found|dlopen|dl_load|could not|failed|failure|loader: |unsupported|error|fatal' "$1" | head -n 40 || true
}

echo "run     : wine reg import m3-box64-wow64.reg"
run_wine "$LOG/reg-import.log" reg import "$REG" || echo "WARN: wine reg import exit $? (see $LOG/reg-import.log)"
run_wine "$LOG/reg-query-amd64.log" reg query 'HKLM\Software\Microsoft\Wow64\amd64' /ve || true
run_wine "$LOG/reg-query-x86.log" reg query 'HKLM\Software\Microsoft\Wow64\x86' /ve || true
if grep -qi 'box64ec\.dll' "$LOG/reg-query-amd64.log" && grep -qi 'wowbox64\.dll' "$LOG/reg-query-x86.log"; then
  echo "registry: PASS (amd64 -> box64ec.dll, x86 -> wowbox64.dll)"
else
  echo "registry: WARN (queries did not show both translators; see $LOG/reg-query-*.log)"
fi
echo

X64_OK=0
I386_OK=0

echo "== hello_x64.exe (real x64 .exe stdout) =="
run_wine "$LOG/hello_x64.log" "$BIN/hello_x64.exe"
rc=$?
grep -Fq 'POCKETNT_M3_OK_X64' "$LOG/hello_x64.log" && marker=found || marker=missing
echo "hello_x64: exit=$rc marker=$marker log=$LOG/hello_x64.log"
if [ "$rc" -eq 0 ] && [ "$marker" = found ]; then
  X64_OK=1
  if grep -qi 'box64ec\.dll' "$LOG/hello_x64.log"; then
    echo "loaddll : box64ec.dll appears in hello_x64.log"
  else
    echo "WARN: +loaddll log does not show box64ec.dll"
  fi
else
  echo "FAIL hello_x64.exe (see $LOG/hello_x64.log)"
  show_errors "$LOG/hello_x64.log"
fi
echo

echo "== hello_i386.exe (real i386 .exe stdout) =="
run_wine "$LOG/hello_i386.log" "$BIN/hello_i386.exe"
rc=$?
grep -Fq 'POCKETNT_M3_OK_I386' "$LOG/hello_i386.log" && marker=found || marker=missing
echo "hello_i386: exit=$rc marker=$marker log=$LOG/hello_i386.log"
if [ "$rc" -eq 0 ] && [ "$marker" = found ]; then
  I386_OK=1
  if grep -qi 'wowbox64\.dll' "$LOG/hello_i386.log"; then
    echo "loaddll : wowbox64.dll appears in hello_i386.log"
  else
    echo "WARN: +loaddll log does not show wowbox64.dll"
  fi
else
  echo "FAIL hello_i386.exe (see $LOG/hello_i386.log)"
  show_errors "$LOG/hello_i386.log"
fi
echo

x64_text=FAIL; i386_text=FAIL
[ "$X64_OK" -eq 1 ] && x64_text=PASS
[ "$I386_OK" -eq 1 ] && i386_text=PASS
echo "POCKETNT_M3_TERMUX_RESULT x64=$x64_text i386=$i386_text"
echo "Logs: $LOG"

if [ "$X64_OK" -ne 1 ] || [ "$I386_OK" -ne 1 ]; then
  echo "Milestone 3 real-device stdout proof: NOT PROVEN (fix the log errors above, then rerun)."
  exit 1
fi
echo "Milestone 3 real-device stdout proof: PASS (keep these logs and attach them to the repo report)."
echo

if [ "$NO_GUI" -eq 1 ]; then
  echo "GUI: skipped (--no-gui)."
  exit 0
fi
if ! command -v termux-x11 >/dev/null 2>&1; then
  echo "GUI: termux-x11 is not installed; console proof passed. Install the Termux:X11 app and run:"
  echo "  pkg install -y x11-repo && pkg install -y termux-x11-nightly"
  echo "then rerun this script to open Notepad."
  exit 0
fi

TARGET="${APP_EXE:-notepad.exe}"
echo "== GUI: $TARGET on Termux:X11 =="
echo ">>> Open the Termux:X11 app on the phone now. Close the app window to end this script. <<<"
if [ -f "$RUN/termux-x11.pid" ] && kill -0 "$(cat "$RUN/termux-x11.pid")" 2>/dev/null; then
  echo "termux-x11 :0 already running"
else
  nohup termux-x11 :0 > "$LOG/termux-x11.log" 2>&1 &
  echo $! > "$RUN/termux-x11.pid"
  sleep 2
fi
( wine_base_env; export DISPLAY=:0; "$WINE" "$TARGET" ) > "$LOG/gui.log" 2>&1
grc=$?
if [ "$grc" -eq 0 ]; then
  echo "GUI: '$TARGET' exited 0 (log: $LOG/gui.log)"
else
  echo "GUI: '$TARGET' exited $grc (see $LOG/gui.log and $LOG/termux-x11.log)"
  show_errors "$LOG/gui.log"
fi
echo "POCKETNT_M3_TERMUX_GUI target=$TARGET exit=$grc log=$LOG/gui.log"
