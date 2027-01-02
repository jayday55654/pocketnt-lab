#!/usr/bin/env bash
# Item 2 toolchain check: CMakeLists.txt must require Android NDK r27+ and set
# 16 KB ELF LOAD alignment flags, CI must run ELF alignment checks, and every
# ELF passed after the source dir must have all PT_LOAD p_align >= 16384 and a
# multiple of 16384 (checked with readelf or llvm-readelf).
set -euo pipefail

SRC="${1:-.}"
shift || true
FAILED=0

fail() {
  echo "FAIL: $*" >&2
  FAILED=1
}

CMAKE="$SRC/CMakeLists.txt"
CI="$SRC/.github/workflows/ci.yml"

grep -qF -- '-Wl,-z,max-page-size=16384' "$CMAKE" ||
  fail "CMakeLists.txt lacks -Wl,-z,max-page-size=16384"
grep -qF -- '-Wl,-z,common-page-size=16384' "$CMAKE" ||
  fail "CMakeLists.txt lacks -Wl,-z,common-page-size=16384"
grep -qF 'ANDROID_NDK_MAJOR' "$CMAKE" ||
  fail "CMakeLists.txt does not read the Android NDK major version"
grep -qE 'POCKETNT_NDK_MAJOR LESS 27' "$CMAKE" ||
  fail "CMakeLists.txt does not require NDK r27 or newer"

for pat in 'ci-check.sh so-align' 'ci-check.sh probe-align' 'ci-check.sh apk-align'; do
  grep -qF -- "$pat" "$CI" || fail "ci.yml lacks CI step: $pat"
done
grep -qF 'host_toolchain_check.sh' "$CI" ||
  fail "ci.yml android job does not run host_toolchain_check.sh"

READELF=""
for candidate in llvm-readelf readelf; do
  if command -v "$candidate" >/dev/null 2>&1; then
    READELF="$(command -v "$candidate")"
    break
  fi
done
if [ -z "$READELF" ] && [ -n "${ANDROID_NDK_HOME:-}" ]; then
  for candidate in \
    "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-readelf" \
    "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/darwin-x86_64/bin/llvm-readelf"; do
    if [ -x "$candidate" ]; then READELF="$candidate"; break; fi
  done
fi
if [ -z "$READELF" ]; then
  fail "no readelf or llvm-readelf found for ELF LOAD alignment check"
fi

for elf in "$@"; do
  if [ ! -f "$elf" ]; then
    fail "ELF not found: $elf"
    continue
  fi
  if [ -n "$READELF" ]; then
    aligns="$("$READELF" -lW "$elf" 2>/dev/null | awk '$1 == "LOAD" { print $NF }')"
    if [ -z "$aligns" ]; then
      fail "no PT_LOAD segments in $elf"
      continue
    fi
    bad=0
    while IFS= read -r a; do
      [ -n "$a" ] || continue
      if ! (( a >= 16384 && a % 16384 == 0 )); then
        fail "PT_LOAD p_align $a is not 16 KB aligned in $elf"
        bad=1
      fi
    done <<< "$aligns"
    if [ "$bad" -eq 0 ]; then
      echo "16 KB LOAD alignment ok: $(sort -u <<< "$aligns" | tr '\n' ' ' | sed 's/ $//') ($elf)"
    fi
  fi
done

if [ "$FAILED" -ne 0 ]; then
  echo "toolchain check failed" >&2
  exit 1
fi
echo "toolchain check ok: NDK r27+, 16 KB flags, CI alignment steps, ELF LOAD check"
