#!/usr/bin/env bash
# PocketNT Milestone 3 Bionic device smoke runner.
#
# Accepts the extracted m3-bionic-smoke-bundle artifact directory from
# .github/workflows/m3-bionic-bundle.yml, extracts the .wcp on the host,
# pushes to /data/local/tmp/pocketnt-m3 (never /sdcard), prints device ground
# truth first, checks missing Termux shared libraries caused by the .wcp
# RUNPATH, applies m3-box64-wow64.reg, runs hello_x64.exe and hello_i386.exe
# headless with WINEDEBUG=+loaddll, normalizes CRLF, and strictly asserts
# exit 0 plus the exact stdout markers.

set -euo pipefail

DEVICE_DIR=/data/local/tmp/pocketnt-m3
DEVICE_WINE="$DEVICE_DIR/wine"
DEVICE_PREFIX="$DEVICE_DIR/prefix/.wine"
DEVICE_HOME="$DEVICE_DIR/home"
DEVICE_TMP="$DEVICE_DIR/tmp"
DEVICE_BUNDLE="$DEVICE_DIR/bundle"
WINE_BIN="$DEVICE_WINE/lib/wine/aarch64-unix/wine"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

usage() {
  cat >&2 <<EOF
usage: $0 <m3-bionic-smoke-bundle-dir> [ANDROID_SERIAL]

The bundle directory is the extracted m3-bionic-smoke-bundle artifact from
.github/workflows/m3-bionic-bundle.yml. ANDROID_SERIAL can also be set in the
environment. The script pushes only to $DEVICE_DIR (never /sdcard).
EOF
}

fail() {
  echo "ERROR: $*" >&2
  exit 1
}

if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
  usage
  exit 2
fi
if [ -n "${2:-}" ]; then
  export ANDROID_SERIAL="$2"
fi

BUNDLE_INPUT="$1"
[ -d "$BUNDLE_INPUT" ] || fail "bundle directory not found: $BUNDLE_INPUT"
BUNDLE_DIR="$(cd "$BUNDLE_INPUT" && pwd)"

for tool in adb zstd tar xz sha256sum python3; do
  command -v "$tool" >/dev/null 2>&1 || fail "missing host tool: $tool"
done

ADB=(adb)
if [ -n "${ANDROID_SERIAL:-}" ]; then
  ADB=(adb -s "$ANDROID_SERIAL")
fi

if ! state="$("${ADB[@]}" get-state 2>&1 | tr -d '\r')"; then
  echo "ERROR: adb get-state failed${ANDROID_SERIAL:+ for serial $ANDROID_SERIAL}: $state" >&2
  exit 2
fi
if [ "$state" != "device" ]; then
  echo "ERROR: adb device state is '$state', expected 'device'${ANDROID_SERIAL:+ for serial $ANDROID_SERIAL}" >&2
  exit 2
fi

STAMP="$(date -u +%Y%m%dT%H%M%SZ)"
LOG_ROOT="${POCKETNT_M3_LOG_ROOT:-$REPO_ROOT/build/m3-device-logs}"
LOG_DIR="$LOG_ROOT/$STAMP"
if [ -e "$LOG_DIR" ]; then
  LOG_DIR="$LOG_DIR-$$"
fi
mkdir -p "$LOG_DIR" "$LOG_ROOT"
WORK_DIR="$(mktemp -d "$LOG_ROOT/.work.XXXXXX")"
trap 'rm -rf "$WORK_DIR"' EXIT

echo "Local logs: $LOG_DIR"
echo
echo "== Device ground truth =="
echo "serial: ${ANDROID_SERIAL:-<adb default>}"

GT_FAIL=0

capture_device() { # logfile remote_cmd
  local log="$1" cmd="$2" raw="$1.raw" rc
  set +e
  "${ADB[@]}" shell "$cmd" >"$raw" 2>&1
  rc=$?
  set -e
  tr -d '\r' < "$raw" > "$log"
  rm -f "$raw"
  cat "$log"
  if [ "$rc" -ne 0 ]; then
    echo "WARN: adb shell command failed with exit $rc: $cmd" | tee -a "$log"
  fi
  return "$rc"
}

run_gt() { # logfile remote_cmd
  local log="$1" cmd="$2"
  echo "\$ adb shell $cmd"
  if ! capture_device "$log" "$cmd"; then
    GT_FAIL=1
  fi
}

run_gt "$LOG_DIR/device-uname.txt" "uname -a"
run_gt "$LOG_DIR/device-page-size.txt" "getconf PAGE_SIZE"
run_gt "$LOG_DIR/device-model.txt" "getprop ro.product.model"
run_gt "$LOG_DIR/device-sdk.txt" "getprop ro.build.version.sdk"
run_gt "$LOG_DIR/device-release.txt" "getprop ro.build.version.release"
run_gt "$LOG_DIR/device-ntsync.txt" "if [ -e /dev/ntsync ]; then echo '/dev/ntsync=present'; else echo '/dev/ntsync=absent'; fi"
echo

PAGE_SIZE="$(grep -E '^[0-9]+$' "$LOG_DIR/device-page-size.txt" | head -n 1 || true)"
if [ -n "$PAGE_SIZE" ]; then
  echo "Device page size: $PAGE_SIZE bytes"
  if [ "$PAGE_SIZE" = "16384" ]; then
    echo "NOTE: 16 KB page device. The published .wcp wine-preloader ELF is 4 KB-aligned; this script installs bundle/wine-preloader-16k (rebuilt from loader/preloader.c only) before pushing."
  elif [ "$PAGE_SIZE" = "4096" ]; then
    echo "NOTE: 4 KB page device (not 16 KB). The 16 KB alignment gate is not exercised by this device page size."
  else
    echo "NOTE: unexpected PAGE_SIZE=$PAGE_SIZE."
  fi
else
  echo "WARN: getconf PAGE_SIZE did not return a number (see device-page-size.txt)"
fi
echo

echo "== Bundle checks =="
for rel in proton-11.0-3-arm64ec.wcp box64ec.dll wowbox64.dll hello_x64.exe hello_i386.exe m3-box64-wow64.reg wine-preloader-16k sha256.txt; do
  [ -f "$BUNDLE_DIR/$rel" ] || fail "bundle file missing: $BUNDLE_DIR/$rel"
done
if ! (cd "$BUNDLE_DIR" && sha256sum --check sha256.txt) > "$LOG_DIR/bundle-sha256-check.txt" 2>&1; then
  cat "$LOG_DIR/bundle-sha256-check.txt" >&2
  fail "bundle sha256.txt verification failed"
fi
cat "$LOG_DIR/bundle-sha256-check.txt"
WCP_SHA256="$(sha256sum "$BUNDLE_DIR/proton-11.0-3-arm64ec.wcp" | awk '{print $1}')"
echo "wcp_sha256=$WCP_SHA256"
python3 - "$BUNDLE_DIR/wine-preloader-16k" <<'PY'
import struct
import sys

path = sys.argv[1]
data = open(path, "rb").read()
if data[:4] != b"\x7fELF" or data[4] != 2 or data[5] != 1:
    raise SystemExit("FAIL: wine-preloader-16k is not ELF64 little-endian")
machine = struct.unpack_from("<H", data, 18)[0]
if machine != 183:
    raise SystemExit(f"FAIL: wine-preloader-16k machine {machine} is not EM_AARCH64")
phoff = struct.unpack_from("<Q", data, 32)[0]
phentsize = struct.unpack_from("<H", data, 54)[0]
phnum = struct.unpack_from("<H", data, 56)[0]
aligns = []
for i in range(phnum):
    off = phoff + i * phentsize
    if off + 56 > len(data):
        raise SystemExit("FAIL: truncated program header table")
    p_type = struct.unpack_from("<I", data, off)[0]
    p_align = struct.unpack_from("<Q", data, off + 48)[0]
    if p_type == 1:
        aligns.append(p_align)
if len(aligns) < 2 or any(a < 16384 or a % 16384 != 0 for a in aligns):
    raise SystemExit(f"FAIL: wine-preloader-16k PT_LOAD alignments are not 16 KB: {aligns}")
print("wine-preloader-16k PT_LOAD alignments: " + ",".join(hex(a) for a in aligns) + " (16 KB OK)")
PY

REG="$BUNDLE_DIR/m3-box64-wow64.reg"
grep -Fq 'Wow64\amd64' "$REG" || fail "m3-box64-wow64.reg is missing Wow64\\amd64"
grep -Fq 'box64ec.dll' "$REG" || fail "m3-box64-wow64.reg is missing box64ec.dll"
grep -Fq 'Wow64\x86' "$REG" || fail "m3-box64-wow64.reg is missing Wow64\\x86"
grep -Fq 'wowbox64.dll' "$REG" || fail "m3-box64-wow64.reg is missing wowbox64.dll"
if grep -Fq 'HODLL64' "$REG"; then
  fail "m3-box64-wow64.reg must not contain HODLL64"
fi
echo "Registry file: both Wow64 keys present; no HODLL64"

if [ -f "$BUNDLE_DIR/wcp-elf-align.txt" ]; then
  {
    echo "== Bundle wcp-elf-align.txt failures/summary =="
    grep -E '^(FAIL|# summary)' "$BUNDLE_DIR/wcp-elf-align.txt" || true
  } | tee "$LOG_DIR/bundle-elf-audit.txt"
fi
if [ -f "$BUNDLE_DIR/wcp-layout.txt" ]; then
  cp "$BUNDLE_DIR/wcp-layout.txt" "$LOG_DIR/wcp-layout.txt"
fi
if [ -f "$BUNDLE_DIR/README-RUN.txt" ]; then
  cp "$BUNDLE_DIR/README-RUN.txt" "$LOG_DIR/README-RUN.txt"
fi
echo

echo "== RUNPATH / missing shared library preflight =="
PREFLIGHT_LIBS="libandroid-sysvshm.so libX11.so libXext.so libasound.so libpulse.so libc++_shared.so libavutil.so.59 libavcodec.so.61 libavformat.so.61 libglib-2.0.so.0 libgobject-2.0.so.0 libgio-2.0.so.0 libgstreamer-1.0.so libgstbase-1.0.so libgstvideo-1.0.so libgstaudio-1.0.so libgstapp-1.0.so libgstgl-1.0.so libgsttag-1.0.so"
preflight_cmd="
echo 'The .wcp Bionic ELFs have RUNPATH /data/data/com.termux/files/usr/lib.'
echo 'Stock Android does not ship Termux libraries; optional Wine drivers will fail dlopen if loaded.'
echo '--- ls -ld /data/data/com.termux/files/usr/lib ---'
ls -ld /data/data/com.termux/files/usr/lib 2>&1 || true
echo '--- /system/lib64 checks for .wcp NEEDED libs not shipped by .wcp ---'
for f in $PREFLIGHT_LIBS; do
  if [ -e \"/system/lib64/\$f\" ]; then echo \"FOUND /system/lib64/\$f\"; else echo \"MISSING /system/lib64/\$f\"; fi
done
"
capture_device "$LOG_DIR/preflight-missing-libs.txt" "$preflight_cmd" >/dev/null || true
cat "$LOG_DIR/preflight-missing-libs.txt"
MISSING_LIBS="$(grep '^MISSING ' "$LOG_DIR/preflight-missing-libs.txt" | awk '{print $2}' | tr '\n' ' ' || true)"
if [ -n "$MISSING_LIBS" ]; then
  echo "NOTE: missing Termux libs on this device: $MISSING_LIBS"
else
  echo "NOTE: none of the checked Termux libs were found missing in /system/lib64."
fi
echo "NOTE: exact linker/dlopen stderr will be printed live and kept in the logs; errors are not ignored."
echo

echo "== Host extraction and staging =="
PREP_LOG="$LOG_DIR/host-prep.txt"
: > "$PREP_LOG"
mkdir -p "$WORK_DIR/wine" "$WORK_DIR/prefix" "$WORK_DIR/bundle"

echo "Extracting .wcp (Zstandard-compressed tar) on host ..."
if ! zstd -dc "$BUNDLE_DIR/proton-11.0-3-arm64ec.wcp" | tar -xf - -C "$WORK_DIR/wine" >> "$PREP_LOG" 2>&1; then
  tail -n 40 "$PREP_LOG" >&2
  fail "failed to extract .wcp on host (zstd -dc | tar -xf -)"
fi
for p in bin/wineserver lib/wine/aarch64-unix/wine lib/wine/aarch64-unix/wine-preloader \
         lib/wine/aarch64-unix/ntdll.so lib/wine/aarch64-windows/ntdll.dll \
         lib/wine/i386-windows/ntdll.dll prefixPack.txz profile.json; do
  [ -e "$WORK_DIR/wine/$p" ] || fail ".wcp extracted layout is missing expected path: $p"
done
install -m 755 "$BUNDLE_DIR/wine-preloader-16k" \
  "$WORK_DIR/wine/lib/wine/aarch64-unix/wine-preloader"
cmp "$BUNDLE_DIR/wine-preloader-16k" \
  "$WORK_DIR/wine/lib/wine/aarch64-unix/wine-preloader"
echo "Extracted .wcp layout verified (bin/, lib/wine/aarch64-unix, aarch64-windows, i386-windows, prefixPack.txz, profile.json); installed wine-preloader-16k." | tee -a "$PREP_LOG"

# Avoid pushing bin/* symlinks: the runner invokes the real aarch64-unix/wine
# and aarch64-unix/wine-preloader directly, and bin/wineserver stays a real file.
find "$WORK_DIR/wine/bin" -mindepth 1 -maxdepth 1 -type l -print -delete >> "$PREP_LOG" 2>&1

echo "Extracting prefixPack.txz on host ..."
if ! tar -xJf "$WORK_DIR/wine/prefixPack.txz" -C "$WORK_DIR/prefix" >> "$PREP_LOG" 2>&1; then
  tail -n 40 "$PREP_LOG" >&2
  fail "failed to extract prefixPack.txz on host (tar -xJf)"
fi
[ -f "$WORK_DIR/prefix/.wine/system.reg" ] || fail "prefixPack.txz did not extract .wine/system.reg"
find "$WORK_DIR/prefix" -name '._*' -type f -delete >> "$PREP_LOG" 2>&1 || true
# Do not push symlinks in dosdevices: adb push may dereference them. The device
# step recreates c: -> ../drive_c and z: -> / with ln -s.
rm -rf "$WORK_DIR/prefix/.wine/dosdevices"
mkdir -p "$WORK_DIR/prefix/.wine/dosdevices"

SYSTEM32="$WORK_DIR/prefix/.wine/drive_c/windows/system32"
SYSWOW64="$WORK_DIR/prefix/.wine/drive_c/windows/syswow64"
mkdir -p "$SYSTEM32" "$SYSWOW64"

copy_pe() { # src dst label
  python3 - "$1" "$2" "$3" >> "$PREP_LOG" 2>&1 <<'PY'
import os
import shutil
import sys

src, dst, label = sys.argv[1:4]
os.makedirs(dst, exist_ok=True)
count = 0
total = 0
for name in sorted(os.listdir(src)):
    sp = os.path.join(src, name)
    dp = os.path.join(dst, name)
    if os.path.islink(sp) or not os.path.isfile(sp):
        continue
    if name.endswith(".a"):
        continue
    shutil.copy2(sp, dp)
    count += 1
    total += os.path.getsize(sp)
print(f"{label}: copied {count} files, {total / 1048576:.1f} MiB -> {dst}")
PY
}

echo "Staging common PE DLLs into the prefix (system32 and syswow64) ..."
copy_pe "$WORK_DIR/wine/lib/wine/aarch64-windows" "$SYSTEM32" "system32 common PE files"
copy_pe "$WORK_DIR/wine/lib/wine/i386-windows" "$SYSWOW64" "syswow64 i386 PE files"
cp -f "$BUNDLE_DIR/box64ec.dll" "$BUNDLE_DIR/wowbox64.dll" "$SYSTEM32/"
cp -f "$BUNDLE_DIR/box64ec.dll" "$BUNDLE_DIR/wowbox64.dll" "$WORK_DIR/wine/lib/wine/aarch64-windows/"
cmp "$BUNDLE_DIR/box64ec.dll" "$SYSTEM32/box64ec.dll"
cmp "$BUNDLE_DIR/wowbox64.dll" "$SYSTEM32/wowbox64.dll"
cmp "$BUNDLE_DIR/box64ec.dll" "$WORK_DIR/wine/lib/wine/aarch64-windows/box64ec.dll"
cmp "$BUNDLE_DIR/wowbox64.dll" "$WORK_DIR/wine/lib/wine/aarch64-windows/wowbox64.dll"
echo "Translator DLLs staged in prefix system32 and wine lib/wine/aarch64-windows." | tee -a "$PREP_LOG"

for f in box64ec.dll wowbox64.dll hello_x64.exe hello_i386.exe m3-box64-wow64.reg \
         wine-preloader-16k wine-preloader-16k.readelf.txt sha256.txt \
         wcp-layout.txt wcp-elf-align.txt README-RUN.txt; do
  if [ -f "$BUNDLE_DIR/$f" ]; then
    cp "$BUNDLE_DIR/$f" "$WORK_DIR/bundle/"
  fi
done
du -sh "$WORK_DIR/wine" "$WORK_DIR/prefix" >> "$PREP_LOG" 2>&1 || true
echo "Host staging done; extraction/staging log: $PREP_LOG"
echo

echo "== Pushing bundle and staged Wine to $DEVICE_DIR =="
PUSH_LOG="$LOG_DIR/push.txt"
echo "Removing previous $DEVICE_DIR and creating it (never /sdcard) ..."
if ! "${ADB[@]}" shell "rm -rf '$DEVICE_DIR' && mkdir -p '$DEVICE_DIR' '$DEVICE_DIR/home' '$DEVICE_DIR/tmp'" >> "$PUSH_LOG" 2>&1; then
  tail -n 40 "$PUSH_LOG" >&2
  fail "could not prepare $DEVICE_DIR on device"
fi

push_dir() { # host_dir label
  local src="$1" label="$2"
  echo "Pushing $label ..."
  echo "### push $label: $src -> $DEVICE_DIR/" >> "$PUSH_LOG"
  if ! "${ADB[@]}" push "$src" "$DEVICE_DIR/" >> "$PUSH_LOG" 2>&1; then
    echo "ERROR: adb push failed for $label" >&2
    tail -n 40 "$PUSH_LOG" >&2
    exit 1
  fi
}

push_dir "$WORK_DIR/bundle" "bundle payload (without .wcp; extracted on host)"
push_dir "$WORK_DIR/wine" "extracted .wcp tree"
push_dir "$WORK_DIR/prefix" "extracted prefixPack.txz with common PE files"

echo "Preparing dosdevices and verifying staged device paths ..."
STAGE_LOG="$LOG_DIR/device-stage.txt"
setup_cmd="
set -e
mkdir -p '$DEVICE_HOME' '$DEVICE_TMP' '$DEVICE_PREFIX'
rm -rf '$DEVICE_PREFIX/dosdevices'
mkdir -p '$DEVICE_PREFIX/dosdevices'
ln -s ../drive_c '$DEVICE_PREFIX/dosdevices/c:'
ln -s / '$DEVICE_PREFIX/dosdevices/z:'
chmod 755 '$DEVICE_WINE/lib/wine/aarch64-unix/wine' '$DEVICE_WINE/lib/wine/aarch64-unix/wine-preloader' '$DEVICE_WINE/bin/wineserver'
test -f '$DEVICE_WINE/lib/wine/aarch64-unix/wine'
test -f '$DEVICE_WINE/lib/wine/aarch64-unix/wine-preloader'
test -f '$DEVICE_WINE/bin/wineserver'
test -f '$DEVICE_WINE/lib/wine/aarch64-windows/ntdll.dll'
test -f '$DEVICE_WINE/lib/wine/aarch64-windows/reg.exe'
test -f '$DEVICE_WINE/lib/wine/aarch64-windows/box64ec.dll'
test -f '$DEVICE_WINE/lib/wine/aarch64-windows/wowbox64.dll'
test -f '$DEVICE_PREFIX/drive_c/windows/system32/ntdll.dll'
test -f '$DEVICE_PREFIX/drive_c/windows/system32/reg.exe'
test -f '$DEVICE_PREFIX/drive_c/windows/system32/box64ec.dll'
test -f '$DEVICE_PREFIX/drive_c/windows/system32/wowbox64.dll'
test -f '$DEVICE_PREFIX/drive_c/windows/system32/wow64.dll'
test -f '$DEVICE_PREFIX/drive_c/windows/system32/wow64win.dll'
test -f '$DEVICE_PREFIX/drive_c/windows/syswow64/ntdll.dll'
test -f '$DEVICE_BUNDLE/hello_x64.exe'
test -f '$DEVICE_BUNDLE/hello_i386.exe'
test -f '$DEVICE_BUNDLE/m3-box64-wow64.reg'
ls -la '$DEVICE_PREFIX/dosdevices'
echo DEVICE_STAGE_OK
"
if ! capture_device "$STAGE_LOG" "$setup_cmd" >/dev/null; then
  cat "$STAGE_LOG" >&2
  fail "device staging check failed (see $STAGE_LOG)"
fi
if ! grep -Fq 'DEVICE_STAGE_OK' "$STAGE_LOG"; then
  cat "$STAGE_LOG" >&2
  fail "device staging check did not print DEVICE_STAGE_OK (see $STAGE_LOG)"
fi
echo "Device staging OK under $DEVICE_DIR"
echo

device_env_setup() {
  cat <<EOF
unset HODLL HODLL64 DISPLAY WAYLAND_DISPLAY XDG_SESSION_TYPE LD_LIBRARY_PATH WINEDEBUG
export HOME='$DEVICE_HOME'
export WINEPREFIX='$DEVICE_PREFIX'
export TMPDIR='$DEVICE_TMP'
export PATH='$DEVICE_WINE/bin':"\$PATH"
export WINESERVER='$DEVICE_WINE/bin/wineserver'
export WINEDEBUG='+loaddll'
export WINEDLLOVERRIDES='mscoree,mshtml='
export BOX64_NOBANNER=1
export BOX64_LOG=0
EOF
}

run_adb_shell_log() { # logfile remote_cmd
  local log="$1" cmd="$2" rc
  set +e
  "${ADB[@]}" shell "$cmd" 2>&1 | tr -d '\r' | tee "$log"
  rc=${PIPESTATUS[0]}
  set -e
  return "$rc"
}

LAST_ADB_RC=0
LAST_REMOTE_RC=""
LAST_LOG=""

run_wine_command() { # logfile description extra_env command_args
  local log="$1" desc="$2" extra="$3" args="$4" cmd marker
  cmd="$(device_env_setup)"
  if [ -n "$extra" ]; then
    cmd="$cmd
$extra"
  fi
  cmd="$cmd
'$WINE_BIN' $args
rc=\$?
echo \"POCKETNT_M3_RC=\$rc\"
exit \$rc"
  echo
  echo "-- $desc --"
  if run_adb_shell_log "$log" "$cmd"; then
    LAST_ADB_RC=0
  else
    LAST_ADB_RC=$?
  fi
  marker="$(grep -oE 'POCKETNT_M3_RC=[0-9]+' "$log" 2>/dev/null | tail -n 1 | cut -d= -f2 || true)"
  LAST_REMOTE_RC="$marker"
  LAST_LOG="$log"
  echo "[$desc] adb_exit=$LAST_ADB_RC remote_exit=${marker:-missing}"
}

print_error_excerpt() {
  local log="$1"
  echo "--- exact error lines from $log (if any) ---"
  grep -niE 'CANNOT LINK|not found|dlopen|dl_load|could not|failed|failure|loader: |unsupported|ENOENT|error|fatal' "$log" | head -n 60 || true
  echo "--- end error lines ---"
}

run_ok() { # token
  local token="$1"
  [ "$LAST_ADB_RC" -eq 0 ] && [ "$LAST_REMOTE_RC" = "0" ] && grep -Fxq "$token" "$LAST_LOG"
}

echo "== Applying m3-box64-wow64.reg =="
run_wine_command "$LOG_DIR/reg-import.log" "wine reg import" "" "reg import '$DEVICE_BUNDLE/m3-box64-wow64.reg'"
IMPORT_ADB_RC="$LAST_ADB_RC"
IMPORT_REMOTE_RC="$LAST_REMOTE_RC"
if [ "$IMPORT_ADB_RC" -eq 0 ] && [ "$IMPORT_REMOTE_RC" = "0" ]; then
  echo "reg import: command exit 0"
else
  echo "WARN: wine reg import did not exit cleanly (adb=$IMPORT_ADB_RC remote=${IMPORT_REMOTE_RC:-missing}); exact output is in $LOG_DIR/reg-import.log"
fi

run_wine_command "$LOG_DIR/reg-query-amd64.log" "wine reg query Wow64\\amd64" "" "reg query 'HKLM\Software\Microsoft\Wow64\amd64' /ve"
Q1_ADB_RC="$LAST_ADB_RC"
Q1_REMOTE_RC="$LAST_REMOTE_RC"
run_wine_command "$LOG_DIR/reg-query-x86.log" "wine reg query Wow64\\x86" "" "reg query 'HKLM\Software\Microsoft\Wow64\x86' /ve"
Q2_ADB_RC="$LAST_ADB_RC"
Q2_REMOTE_RC="$LAST_REMOTE_RC"

REG_OK=0
if [ "$Q1_ADB_RC" -eq 0 ] && [ "$Q1_REMOTE_RC" = "0" ] && grep -Fqi 'box64ec.dll' "$LOG_DIR/reg-query-amd64.log" \
   && [ "$Q2_ADB_RC" -eq 0 ] && [ "$Q2_REMOTE_RC" = "0" ] && grep -Fqi 'wowbox64.dll' "$LOG_DIR/reg-query-x86.log"; then
  REG_OK=1
  echo "Registry check: PASS (amd64 -> box64ec.dll, x86 -> wowbox64.dll)"
else
  echo "Registry check: FAIL (see $LOG_DIR/reg-import.log and $LOG_DIR/reg-query-*.log)"
fi
echo

X64_OK=0
I386_OK=0
I386_PRIMARY_OK=0
I386_FALLBACK_TRIED=0
I386_FALLBACK_OK=0

echo "== hello_x64.exe (headless, WINEDEBUG=+loaddll, registry amd64 -> box64ec.dll, no HODLL/HODLL64) =="
run_wine_command "$LOG_DIR/hello_x64.log" "hello_x64.exe" "" "'$DEVICE_BUNDLE/hello_x64.exe'"
X64_ADB_RC="$LAST_ADB_RC"
X64_REMOTE_RC="$LAST_REMOTE_RC"
if run_ok 'POCKETNT_M3_OK_X64'; then
  X64_OK=1
  echo "hello_x64: PASS (exit 0 + exact line POCKETNT_M3_OK_X64)"
  if grep -Fqi 'box64ec.dll' "$LOG_DIR/hello_x64.log"; then
    echo "loaddll evidence: box64ec.dll appears in hello_x64.log"
  else
    echo "NOTE: +loaddll log does not show box64ec.dll (run still passed exit 0 and marker)"
  fi
else
  echo "hello_x64: FAIL (adb=$X64_ADB_RC remote=${X64_REMOTE_RC:-missing}; marker line $(grep -Fxq 'POCKETNT_M3_OK_X64' "$LOG_DIR/hello_x64.log" && echo found || echo missing))"
  print_error_excerpt "$LOG_DIR/hello_x64.log"
fi
echo

echo "== hello_i386.exe primary (headless, WINEDEBUG=+loaddll, registry x86 -> wowbox64.dll, no HODLL) =="
run_wine_command "$LOG_DIR/hello_i386.log" "hello_i386.exe (registry default)" "" "'$DEVICE_BUNDLE/hello_i386.exe'"
I386_ADB_RC="$LAST_ADB_RC"
I386_REMOTE_RC="$LAST_REMOTE_RC"
if run_ok 'POCKETNT_M3_OK_I386'; then
  I386_PRIMARY_OK=1
  I386_OK=1
  echo "hello_i386 primary: PASS (exit 0 + exact line POCKETNT_M3_OK_I386; registry x86 default used; HODLL fallback not needed)"
  if grep -Fqi 'wowbox64.dll' "$LOG_DIR/hello_i386.log"; then
    echo "loaddll evidence: wowbox64.dll appears in hello_i386.log"
  else
    echo "NOTE: +loaddll log does not show wowbox64.dll (run still passed exit 0 and marker)"
  fi
else
  echo "hello_i386 primary: FAIL (adb=$I386_ADB_RC remote=${I386_REMOTE_RC:-missing}; marker line $(grep -Fxq 'POCKETNT_M3_OK_I386' "$LOG_DIR/hello_i386.log" && echo found || echo missing))"
  print_error_excerpt "$LOG_DIR/hello_i386.log"
  I386_FALLBACK_TRIED=1
  echo
  echo "== hello_i386.exe fallback (i386 only: HODLL=wowbox64.dll; HODLL64 is NOT set) =="
  run_wine_command "$LOG_DIR/hello_i386_hodll_fallback.log" "hello_i386.exe (HODLL=wowbox64.dll fallback)" "export HODLL='wowbox64.dll'" "'$DEVICE_BUNDLE/hello_i386.exe'"
  FB_ADB_RC="$LAST_ADB_RC"
  FB_REMOTE_RC="$LAST_REMOTE_RC"
  if run_ok 'POCKETNT_M3_OK_I386'; then
    I386_FALLBACK_OK=1
    I386_OK=1
    echo "hello_i386 fallback: PASS with HODLL=wowbox64.dll (i386-only fallback; note in report)"
    if grep -Fqi 'wowbox64.dll' "$LOG_DIR/hello_i386_hodll_fallback.log"; then
      echo "loaddll evidence: wowbox64.dll appears in hello_i386_hodll_fallback.log"
    else
      echo "NOTE: +loaddll log does not show wowbox64.dll (run still passed exit 0 and marker)"
    fi
  else
    echo "hello_i386 fallback: FAIL (adb=$FB_ADB_RC remote=${FB_REMOTE_RC:-missing}; marker line $(grep -Fxq 'POCKETNT_M3_OK_I386' "$LOG_DIR/hello_i386_hodll_fallback.log" && echo found || echo missing))"
    print_error_excerpt "$LOG_DIR/hello_i386_hodll_fallback.log"
  fi
fi
echo

echo "== Stopping wineserver (best effort) =="
KILL_CMD="unset LD_LIBRARY_PATH
export HOME='$DEVICE_HOME'
export WINEPREFIX='$DEVICE_PREFIX'
export PATH='$DEVICE_WINE/bin':\"\$PATH\"
'$DEVICE_WINE/bin/wineserver' -k
"
if run_adb_shell_log "$LOG_DIR/wineserver-kill.log" "$KILL_CMD"; then
  echo "wineserver -k: completed"
else
  echo "NOTE: wineserver -k returned non-zero (see $LOG_DIR/wineserver-kill.log)"
fi
echo

MODEL="$(tr '\r\n' '  ' < "$LOG_DIR/device-model.txt" | sed 's/[[:space:]]*$//' || true)"
SDK="$(tr '\r\n' '  ' < "$LOG_DIR/device-sdk.txt" | sed 's/[[:space:]]*$//' || true)"
RESULT=FAIL
if [ "$X64_OK" -eq 1 ] && [ "$I386_OK" -eq 1 ]; then
  RESULT=PASS
fi
echo "== M3 device smoke summary =="
{
  echo "serial=${ANDROID_SERIAL:-<adb default>}"
  echo "page_size=${PAGE_SIZE:-unknown}"
  echo "model=$MODEL"
  echo "sdk=$SDK"
  echo "wcp_sha256=$WCP_SHA256"
  echo "reg_import_adb_exit=$IMPORT_ADB_RC reg_import_remote_exit=${IMPORT_REMOTE_RC:-missing}"
  echo "reg_ok=$REG_OK"
  echo "x64_ok=$X64_OK"
  echo "i386_primary_ok=$I386_PRIMARY_OK"
  echo "i386_fallback_tried=$I386_FALLBACK_TRIED"
  echo "i386_fallback_ok=$I386_FALLBACK_OK"
  echo "i386_ok=$I386_OK"
  echo "logs=$LOG_DIR"
  echo "result=$RESULT"
} | tee "$LOG_DIR/summary.txt"
echo

if [ "$RESULT" = "PASS" ]; then
  echo "PASS: real x64 and i386 .exe runs printed POCKETNT_M3_OK_X64 and POCKETNT_M3_OK_I386 with exit 0."
  echo "Full logs saved in $LOG_DIR"
  exit 0
fi
echo "FAIL: x64/i386 smoke checks did not both pass. Full logs saved in $LOG_DIR" >&2
exit 1
