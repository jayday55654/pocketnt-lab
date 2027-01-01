#!/usr/bin/env bash
set -euo pipefail

usage() {
  echo "usage: $0 modes | apk-icon <apk> | apk-align <apk> | app-lib <so> | so-align <dir> | probe-align <file> | screen <raw>" >&2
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

check_apk_align() {
  local apk="${1:-}"
  if [ -z "$apk" ] || [ ! -f "$apk" ]; then
    echo "FAIL: APK not found: ${apk:-<none>}" >&2
    return 1
  fi
  python3 - "$apk" <<'PY'
import struct
import sys
import zipfile

apk = sys.argv[1]
try:
    zf = zipfile.ZipFile(apk)
except Exception as exc:
    sys.exit(f"FAIL: cannot open APK: {apk}: {exc}")
entries = [i for i in zf.infolist()
           if i.filename.startswith("lib/") and i.filename.endswith(".so")]
if not entries:
    sys.exit(f"FAIL: no lib/*/*.so entries in APK: {apk}")
failed = []
with open(apk, "rb") as fh:
    for info in sorted(entries, key=lambda i: i.filename):
        fh.seek(info.header_offset)
        local = fh.read(30)
        if len(local) != 30 or local[:4] != b"PK\x03\x04":
            failed.append(f"{info.filename}: invalid local header")
            continue
        nlen = struct.unpack_from("<H", local, 26)[0]
        elen = struct.unpack_from("<H", local, 28)[0]
        data_off = info.header_offset + 30 + nlen + elen
        if info.compress_type != 0:
            failed.append(f"{info.filename}: compressed (method {info.compress_type})")
            continue
        if data_off % 16384 != 0:
            failed.append(f"{info.filename}: data offset {data_off} not 16 KB aligned")
            continue
        print(f"APK entry 16 KB aligned: {info.filename} offset={data_off}")
if failed:
    for line in failed:
        print(f"FAIL: {line}", file=sys.stderr)
    sys.exit(1)
print(f"APK zip entry 16 KB alignment check ok: {len(entries)} .so entries")
PY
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

check_probe_align() {
  local probe="${1:-}" readelf machine aligns a
  if [ -z "$probe" ] || [ ! -f "$probe" ]; then
    echo "FAIL: probe binary not found: ${probe:-<none>}" >&2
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
  machine="$("$readelf" -hW "$probe" 2>/dev/null | awk -F: '/Machine:/ { gsub(/^[ \t]+|[ \t]+$/, "", $2); print $2 }')"
  if [ "$machine" != "AArch64" ]; then
    echo "FAIL: probe is not arm64-v8a: machine=${machine:-unknown} ($probe)" >&2
    return 1
  fi
  aligns="$("$readelf" -lW "$probe" | awk '$1 == "LOAD" { print $NF }')"
  if [ -z "$aligns" ]; then
    echo "FAIL: no LOAD segments in $probe" >&2
    return 1
  fi
  while IFS= read -r a; do
    [ -n "$a" ] || continue
    if ! (( a >= 16384 && a % 16384 == 0 )); then
      echo "FAIL: LOAD segment not aligned to 16KB: $a ($probe)" >&2
      return 1
    fi
  done <<< "$aligns"
  echo "PASS: arm64-v8a pocketnt_probe 16 KB LOAD alignment ok: $(sort -u <<< "$aligns" | tr '\n' ' ' | sed 's/ $//') ($probe)"
}

check_screen() {
  local raw="${1:-}"
  if [ -z "$raw" ] || [ ! -f "$raw" ]; then
    echo "FAIL: screencap not found: ${raw:-<none>}" >&2
    return 1
  fi
  python3 - "$raw" <<'PY'
import struct
import sys

path = sys.argv[1]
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


def sample(x, y):
    x = max(0, min(w - 1, int(x)))
    y = max(0, min(h - 1, int(y)))
    if fmt == 4:
        i = (y * w + x) * 2
        v = px[i] | (px[i + 1] << 8)
        return (((v >> 11) & 0x1F) * 255 // 31,
                ((v >> 5) & 0x3F) * 255 // 63,
                (v & 0x1F) * 255 // 31)
    i = (y * w + x) * 4
    if fmt == 5:
        return (px[i + 2], px[i + 1], px[i])
    return (px[i], px[i + 1], px[i + 2])


# The app renders a Vulkan triangle on a dark clear color:
# red (1.0, 0.25, 0.2) top, green (0.2, 1.0, 0.7) bottom-right,
# blue-cyan (0.25, 0.9, 1.0) bottom-left.
red = green = blue = background = 0
if fmt == 4:
    for i in range(0, len(px), 2):
        v = px[i] | (px[i + 1] << 8)
        r = ((v >> 11) & 0x1F) * 255 // 31
        g = ((v >> 5) & 0x3F) * 255 // 63
        b = (v & 0x1F) * 255 // 31
        if r > 170 and g < 140 and b < 130:
            red += 1
        elif g > 170 and r < 140 and b < 190:
            green += 1
        elif b > 170 and r < 140 and g < 190:
            blue += 1
        elif max(r, g, b) < 70:
            background += 1
else:
    for i in range(0, len(px), 4):
        if fmt == 5:
            b, g, r = px[i], px[i + 1], px[i + 2]
        else:
            r, g, b = px[i], px[i + 1], px[i + 2]
        if r > 170 and g < 140 and b < 130:
            red += 1
        elif g > 170 and r < 140 and b < 190:
            green += 1
        elif b > 170 and r < 140 and g < 190:
            blue += 1
        elif max(r, g, b) < 70:
            background += 1

total = w * h
min_px = max(300, total // 4000)
failures = []


def is_clear(r, g, b):
    return max(r, g, b) < 70


def check_point(name, u, v, pred, detail):
    r, g, b = sample(u * w, v * h)
    if not pred(r, g, b):
        failures.append(f"{name} at ({u:.2f},{v:.2f}) {detail}: "
                        f"rgb=({r},{g},{b})")


check_point("corner", 0.1, 0.1, is_clear, "is not clear color")
check_point("corner", 0.9, 0.1, is_clear, "is not clear color")
check_point("corner", 0.1, 0.9, is_clear, "is not clear color")
check_point("corner", 0.9, 0.9, is_clear, "is not clear color")
check_point("above triangle", 0.5, 0.08, is_clear, "is not clear color")
check_point("left of triangle", 0.08, 0.5, is_clear, "is not clear color")
check_point("right of triangle", 0.92, 0.5, is_clear, "is not clear color")
check_point("below triangle", 0.5, 0.92, is_clear, "is not clear color")
if background < total // 4:
    failures.append(f"clear color pixels too few: {background} of {total}")
check_point("triangle top", 0.5, 0.20,
            lambda r, g, b: r > 170 and g < 140 and b < 130,
            "is not red")
check_point("triangle bottom-left", 0.25, 0.80,
            lambda r, g, b: b > 170 and r < 140 and g < 190,
            "is not blue")
check_point("triangle bottom-right", 0.75, 0.80,
            lambda r, g, b: g > 170 and r < 140 and b < 190,
            "is not green")
check_point("triangle center", 0.5, 0.55,
            lambda r, g, b: max(r, g, b) > 100, "is not colored")
if red < min_px:
    failures.append(f"triangle red pixels too few: {red} (need {min_px})")
if green < min_px:
    failures.append(f"triangle green pixels too few: {green} (need {min_px})")
if blue < min_px:
    failures.append(f"triangle blue pixels too few: {blue} (need {min_px})")
if failures:
    sys.exit("FAIL: screen output check: " + "; ".join(failures))
print(f"screen output check ok: {w}x{h} format={fmt} "
      f"vulkan_triangle bg={background} red={red} "
      f"green={green} blue={blue}")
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
  apk-align)
    [ "$#" -eq 2 ] || usage
    check_apk_align "$2"
    ;;
  app-lib)
    [ "$#" -eq 2 ] || usage
    check_app_lib "$2"
    ;;
  so-align)
    [ "$#" -eq 2 ] || usage
    check_so_align "$2"
    ;;
  probe-align)
    [ "$#" -eq 2 ] || usage
    check_probe_align "$2"
    ;;
  screen)
    [ "$#" -eq 2 ] || usage
    check_screen "$2"
    ;;
  *)
    usage
    ;;
esac
