#!/usr/bin/env bash
set -euo pipefail

GEN="${1:?usage: $0 <report_check_bin> <schema.py>}"
SCHEMA="${2:?usage: $0 <report_check_bin> <schema.py>}"

for i in 0 1 2 3 4; do
  "$GEN" "$i" | python3 "$SCHEMA" -
done

if printf '{"schema":1}' | python3 "$SCHEMA" - >/dev/null 2>&1; then
  echo "FAIL: schema validator accepted a broken report" >&2
  exit 1
fi

if "$GEN" 0 | python3 -c '
import json, sys
r = json.load(sys.stdin)
r["vulkan"]["single_process"] = not r["vulkan"]["single_process"]
json.dump(r, sys.stdout)
' | python3 "$SCHEMA" - >/dev/null 2>&1; then
  echo "FAIL: schema validator accepted an inconsistent report" >&2
  exit 1
fi

if "$GEN" 0 | python3 -c '
import json, sys
r = json.load(sys.stdin)
r["requirements"]["page_size_4k"] = (
    "fail" if r["requirements"]["page_size_4k"] == "pass" else "pass")
json.dump(r, sys.stdout)
' | python3 "$SCHEMA" - >/dev/null 2>&1; then
  echo "FAIL: schema validator accepted an inconsistent requirement verdict" >&2
  exit 1
fi

echo "device report check ok: 5 reports valid, broken and inconsistent reports rejected"
