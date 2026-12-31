#!/usr/bin/env bash
set -euo pipefail

usage() {
  echo "usage: $0 modes | apk-icon <apk> | app-lib <so> | so-align <dir> | screen <raw> [shim-yes]" >&2
  exit 2
}

check_modes() {
  local list mode failed=0 count=0
  list="$(find scripts tests -type f -name '*.sh' | sort)"
  if [ -z "$list" ]; then
    echo "FAIL: no shell scripts found" >&2
    return 1
  fi
  while IFS= read -r script; do
    [ -n "$script" ] || continue
    count=$((count + 1))
    mode=""
    if git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
      mode="$(git ls-files -s -- "$script" 2>/dev/null | awk '{print $1}' || true)"
    fi
    if [ ! -f "$script" ] || [ ! -x "$script" ] || { [ -n "$mode" ] && [ "$mode" != "100755" ]; }; then
      echo "FAIL: shell script is not executable: $script (git mode: ${mode:-untracked}, file: $(stat -c '%a' "$script" 2>/dev/null || echo missing))" >&2
      failed=1
    fi
  done <<< "$list"
  if [ "$failed" -ne 0 ]; then
    echo "script mode check failed" >&2
    return 1
  fi
  echo "script mode check ok: $count scripts are 100755"
}

check_apk_icon() {
  local apk="${1:-}" entries missing=0 density required path
  if [ -z "$apk" ] || [ ! -f "$apk" ]; then
    echo "FAIL: APK not found: ${apk:-<none>}" >&2
    return 1
  fi
  entries="$(unzip -Z1 "$apk")"
  required=("res/mipmap-anydpi-v26/ic_launcher.xml")
  for density in mdpi hdpi xhdpi xxhdpi xxxhdpi; do
    required+=(
      "res/mipmap-${density}-v4/ic_launcher.png"
      "res/mipmap-${density}-v4/ic_launcher_foreground.png"
      "res/mipmap-${density}-v4/ic_launcher_monochrome.png"
    )
  done
  for path in "${required[@]}"; do
    if ! grep -qxF "$path" <<< "$entries"; then
      echo "FAIL: launcher icon resource missing from APK: $path" >&2
      missing=1
    fi
  done
  if [ "$missing" -ne 0 ]; then
    echo "APK launcher icon check failed" >&2
    return 1
  fi
  echo "APK launcher icon check ok: ${#required[@]} icon resources present"
}

check_app_lib() {
  local so="${1:-}" size limit=102400 readelf needed cxx=0
  if [ -z "$so" ] || [ ! -f "$so" ]; then
    echo "FAIL: app library not found: ${so:-<none>}" >&2
    return 1
  fi
  size="$(stat -c '%s' "$so")"
  readelf="$(command -v readelf || true)"
  if [ -z "$readelf" ] && [ -n "${ANDROID_NDK_HOME:-}" ]; then
    readelf="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-readelf"
  fi
  if [ ! -x "$readelf" ]; then
    echo "FAIL: readelf not found" >&2
    return 1
  fi
  needed="$("$readelf" -dW "$so" 2>/dev/null | awk '/\(NEEDED\)/ { print $NF }' | tr -d '[]')"
  if [ -z "$needed" ]; then
    echo "FAIL: no NEEDED entries found in $so" >&2
    return 1
  fi
  while IFS= read -r lib; do
    [ -n "$lib" ] || continue
    if [[ "$lib" == *libc++* ]]; then
      echo "FAIL: $so depends on C++ runtime: $lib" >&2
      cxx=1
    fi
  done <<< "$needed"
  if [ "$size" -gt "$limit" ]; then
    echo "FAIL: $so is $size bytes, above limit $limit bytes (100 KB)" >&2
    return 1
  fi
  if [ "$cxx" -ne 0 ]; then
    return 1
  fi
  echo "app lib check ok: $size bytes, no libc++ dependency"
}

check_so_align() {
  local dir="${1:-}" readelf files f aligns a count=0 failed=0
  if [ -z "$dir" ] || [ ! -d "$dir" ]; then
    echo "FAIL: directory not found: ${dir:-<none>}" >&2
    return 1
  fi
  readelf="$(command -v readelf || true)"
  if [ -z "$readelf" ] && [ -n "${ANDROID_NDK_HOME:-}" ]; then
    readelf="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-readelf"
  fi
  if [ ! -x "$readelf" ]; then
    echo "FAIL: readelf not found" >&2
    return 1
  fi
  files="$(find "$dir" -type f -name '*.so' | sort)"
  if [ -z "$files" ]; then
    echo "FAIL: no .so files under $dir" >&2
    return 1
  fi
  while IFS= read -r f; do
    [ -n "$f" ] || continue
    count=$((count + 1))
    aligns="$("$readelf" -lW "$f" | awk '$1 == "LOAD" { print $NF }')"
    if [ -z "$aligns" ]; then
      echo "FAIL: no LOAD segments in $f" >&2
      failed=1
      continue
    fi
    while IFS= read -r a; do
      [ -n "$a" ] || continue
      if ! (( a >= 16384 && a % 16384 == 0 )); then
        echo "FAIL: LOAD segment not aligned to 16KB: $a ($f)" >&2
        failed=1
      fi
    done <<< "$aligns"
    echo "LOAD align: $(sort -u <<< "$aligns" | tr '\n' ' ' | sed 's/ $//') ($f)"
  done <<< "$files"
  if [ "$failed" -ne 0 ]; then
    return 1
  fi
  echo "16 KB LOAD alignment check ok: $count libraries"
}

check_screen() {
  local raw="${1:-}" mode="${2:-}"
  if [ -z "$raw" ] || [ ! -f "$raw" ]; then
    echo "FAIL: screencap not found: ${raw:-<none>}" >&2
    return 1
  fi
  if [ -n "$mode" ] && [ "$mode" != "shim-yes" ]; then
    echo "FAIL: unknown screen mode: $mode" >&2
    return 1
  fi
  python3 - "$raw" "$mode" <<'PY'
import struct
import sys

path = sys.argv[1]
mode = sys.argv[2] if len(sys.argv) > 2 else ""
data = open(path, "rb").read()
parsed = None
for hdr in (16, 12):
    if len(data) < hdr:
        continue
    w, h, fmt = struct.unpack_from("<III", data, 0)
    bpp = 2 if fmt == 4 else 4
    if 0 < w <= 10000 and 0 < h <= 10000 and len(data) == hdr + w * h * bpp:
        parsed = (w, h, fmt, data[hdr:])
        break
if parsed is None:
    sys.exit(f"FAIL: unrecognized raw screencap: {path} ({len(data)} bytes)")
w, h, fmt, px = parsed

targets = {
    "background": (0x0F, 0x1B, 0x2D),
    "title": (0x7F, 0xD1, 0xFF),
    "body": (0xEA, 0xF2, 0xFF),
    "ok": (0x7C, 0xE3, 0x8B),
    "warning": (0xFF, 0xB4, 0x54),
    "shim_yes": (0xFF, 0xE0, 0x66),
}
counts = {name: 0 for name in targets}
tol = 16
if fmt == 4:
    for i in range(0, len(px), 2):
        v = px[i] | (px[i + 1] << 8)
        r = ((v >> 11) & 0x1F) * 255 // 31
        g = ((v >> 5) & 0x3F) * 255 // 63
        b = (v & 0x1F) * 255 // 31
        for name, (tr, tg, tb) in targets.items():
            if abs(r - tr) <= tol and abs(g - tg) <= tol and abs(b - tb) <= tol:
                counts[name] += 1
else:
    for i in range(0, len(px), 4):
        if fmt == 5:
            b, g, r = px[i], px[i + 1], px[i + 2]
        else:
            r, g, b = px[i], px[i + 1], px[i + 2]
        for name, (tr, tg, tb) in targets.items():
            if abs(r - tr) <= tol and abs(g - tg) <= tol and abs(b - tb) <= tol:
                counts[name] += 1

total = w * h
status = counts["ok"] + counts["warning"]
failures = []
if counts["background"] < total // 4:
    failures.append(f"background pixels too few: {counts['background']} of {total}")
if counts["title"] < 20:
    failures.append(f"title pixels too few: {counts['title']}")
if counts["body"] < 100:
    failures.append(f"body text pixels too few: {counts['body']}")
if status < 20:
    failures.append(f"Vulkan status pixels too few: {status}")
if mode == "shim-yes" and counts["shim_yes"] < 20:
    failures.append(f"16 KB SHIM NEEDED: YES not visible on screen: "
                    f"{counts['shim_yes']} pixels")
if failures:
    sys.exit("FAIL: screen output check: " + "; ".join(failures))
print(f"screen output check ok: {w}x{h} format={fmt} "
      f"bg={counts['background']} title={counts['title']} "
      f"body={counts['body']} status={status} shim_yes={counts['shim_yes']}")
PY
}

[ "$#" -ge 1 ] || usage
case "$1" in
  modes)
    [ "$#" -eq 1 ] || usage
    check_modes
    ;;
  apk-icon)
    [ "$#" -eq 2 ] || usage
    check_apk_icon "$2"
    ;;
  app-lib)
    [ "$#" -eq 2 ] || usage
    check_app_lib "$2"
    ;;
  so-align)
    [ "$#" -eq 2 ] || usage
    check_so_align "$2"
    ;;
  screen)
    [ "$#" -ge 2 ] && [ "$#" -le 3 ] || usage
    check_screen "$2" "${3:-}"
    ;;
  *)
    usage
    ;;
esac
