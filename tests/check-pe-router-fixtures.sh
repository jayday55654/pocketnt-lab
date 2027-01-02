#!/usr/bin/env bash
# Item 11 fixture check: compiles real x64, i386, ARM64 and ARM64EC PE console
# programs from tests/m3-smoke with LLVM-MinGW (in PATH) and checks
# scripts/mars-launch-exe.sh: argument guard, COFF machine detection, engine
# selection and the missing-engine exit codes. It does not run Windows code
# and bundles no engine binary or Windows file.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ROUTER="$ROOT/scripts/mars-launch-exe.sh"
FIX="${TMPDIR:-/tmp}/pocketnt-pe-fixtures"
rm -rf "$FIX"
mkdir -p "$FIX"

fail() { echo "FAIL: $*" >&2; exit 1; }

for tool in x86_64-w64-mingw32-clang i686-w64-mingw32-clang \
            aarch64-w64-mingw32-clang arm64ec-w64-mingw32-clang; do
  command -v "$tool" >/dev/null 2>&1 || fail "missing compiler: $tool"
done

x86_64-w64-mingw32-clang -O2 -o "$FIX/hello_x64.exe" \
  "$ROOT/tests/m3-smoke/hello_x64.c"
i686-w64-mingw32-clang -O2 -o "$FIX/hello_i386.exe" \
  "$ROOT/tests/m3-smoke/hello_i386.c"
aarch64-w64-mingw32-clang -O2 -o "$FIX/hello_arm64.exe" \
  "$ROOT/tests/m3-smoke/hello_arm64.c"
arm64ec-w64-mingw32-clang -O2 -o "$FIX/hello_arm64ec.exe" \
  "$ROOT/tests/m3-smoke/hello_x64.c"
printf 'MZ' > "$FIX/not_a_pe.exe"

# Missing engines must be deterministic on any host.
export POCKETNT_ARM64_BIN="$FIX/no-such-arm64-runner"
export MARS_BOX64_BIN="$FIX/no-such-box64"
export MARS_WINE_BIN="$FIX/no-such-wine"

run_router() {
  set +e
  OUT="$("$ROUTER" "$1" 2>&1)"
  RC=$?
  set -e
}

expect_contains() { # label needle
  if ! grep -Fq -- "$2" <<< "$OUT"; then
    printf '%s\n' "$OUT" >&2
    fail "$1: missing output: $2"
  fi
}

expect_rc() { # label want
  if [ "$RC" -ne "$2" ]; then
    printf '%s\n' "$OUT" >&2
    fail "$1: exit=$RC want=$2"
  fi
}

# Guard: no argument exits 1 with usage text.
set +e
OUT="$("$ROUTER" 2>&1)"
RC=$?
set -e
expect_rc guard 1
expect_contains guard "Usage:"
echo "ROUTER_GUARD_OK=1"

# Real x64 PE: Wine+Box64 engine selected; both engines missing on this host.
run_router "$FIX/hello_x64.exe"
expect_rc hello_x64 3
expect_contains hello_x64 "Machine: 0x8664"
expect_contains hello_x64 "Selected engine: PC Game Translator (Wine + Box64 + DXVK/VKD3D)"
expect_contains hello_x64 "Missing box64"
expect_contains hello_x64 "Missing wine"
echo "ROUTER_X64_OK=1"

# Real i386 PE: same Wine+Box64 engine.
run_router "$FIX/hello_i386.exe"
expect_rc hello_i386 3
expect_contains hello_i386 "Machine: 0x014C"
expect_contains hello_i386 "Selected engine: PC Game Translator (Wine + Box64 + DXVK/VKD3D)"
echo "ROUTER_I386_OK=1"

# Real ARM64 PE: native ARM64 engine, runner not configured.
run_router "$FIX/hello_arm64.exe"
expect_rc hello_arm64 2
expect_contains hello_arm64 "Machine: 0xAA64"
expect_contains hello_arm64 "Selected engine: ARM64 User-Mode NT (no VM)"
expect_contains hello_arm64 "POCKETNT_ARM64_BIN is not set yet"
echo "ROUTER_ARM64_OK=1"

# Real ARM64EC hybrid PE (COFF 0x8664 + CHPE metadata): routed to ARM64.
run_router "$FIX/hello_arm64ec.exe"
expect_rc hello_arm64ec 2
expect_contains hello_arm64ec "Machine: 0x8664-CHPE"
expect_contains hello_arm64ec "Selected engine: ARM64 User-Mode NT (no VM)"
echo "ROUTER_ARM64EC_OK=1"

# Invalid header is rejected.
run_router "$FIX/not_a_pe.exe"
expect_rc not_a_pe 4
expect_contains not_a_pe "Machine: INVALID"
echo "ROUTER_INVALID_OK=1"

# Dispatch handoff: /bin/echo stands in only to show the argv the ARM64
# branch would pass to the real engine (no Windows code runs here).
set +e
OUT="$(POCKETNT_ARM64_BIN=/bin/echo "$ROUTER" "$FIX/hello_arm64.exe" 2>&1)"
RC=$?
set -e
expect_rc arm64_dispatch 0
if [ "$(tail -n 1 <<< "$OUT")" != "$FIX/hello_arm64.exe" ]; then
  printf '%s\n' "$OUT" >&2
  fail "arm64_dispatch: engine argv did not receive the fixture path"
fi
echo "ROUTER_ARM64_DISPATCH_OK=1"

echo "PE_ROUTER_FIXTURES_OK=1"
