#!/usr/bin/env bash
set -euo pipefail

./scripts/check-env.sh logs >/dev/null
LATEST_LOG="$(ls -1t logs/env-*.log | head -n 1)"
echo "Latest probe: $LATEST_LOG"

grep -E "Page size:|SoC model:|ro\.hardware\.vulkan" "$LATEST_LOG" || true

MISSING=0
for pattern in "Page size:" "SoC model:" "ro.hardware.vulkan"; do
  if ! grep -qF "$pattern" "$LATEST_LOG"; then
    echo "missing expected log line: ${pattern}" >&2
    MISSING=1
  fi
done
if [ "$MISSING" -ne 0 ]; then
  echo "smoke check failed: required lines missing from $LATEST_LOG" >&2
  exit 1
fi

for script in scripts/check-env.sh scripts/build-pocketnt-lab.sh scripts/parse-game-crash.sh; do
  if [ -f "$script" ]; then
    bash -n "$script"
    echo "syntax ok: $script"
  else
    echo "script missing: $script"
  fi
done

if [ -x scripts/parse-game-crash.sh ]; then
  if scripts/parse-game-crash.sh --help >/dev/null 2>&1; then
    echo "help ok: scripts/parse-game-crash.sh --help"
  else
    # Fallback check: verify usage/error handling on a missing file without failing CI
    set +e
    OUT="$(scripts/parse-game-crash.sh /nonexistent-smoke-check.log 2>&1)"
    RC=$?
    set -e
    if [ "$RC" -ne 0 ] && echo "$OUT" | grep -qiE "usage|not found|error"; then
      echo "usage check ok: scripts/parse-game-crash.sh (rc=$RC)"
    else
      echo "usage check failed: scripts/parse-game-crash.sh (rc=$RC)" >&2
      exit 1
    fi
  fi
fi

if [ -f tests/check-upstreams-test.py ]; then
  python3 tests/check-upstreams-test.py
fi

MISSING_TOOL=0
for tool in cmake ninja; do
  if command -v "$tool" >/dev/null 2>&1; then
    echo "tool ok: $tool"
  else
    echo "tool missing: $tool" >&2
    MISSING_TOOL=1
  fi
done
if [ "$MISSING_TOOL" -ne 0 ]; then
  echo "smoke check failed: required tools missing" >&2
  exit 1
fi
