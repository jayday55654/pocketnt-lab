#!/usr/bin/env bash
set -euo pipefail

usage() {
  echo "usage: $0 modes | apk-icon <apk> | app-lib <so>" >&2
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
  *)
    usage
    ;;
esac
