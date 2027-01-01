#!/usr/bin/env bash
set -euo pipefail

# Compatibility entry point; all checks live in mars-master.sh.
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec "$SCRIPT_DIR/mars-master.sh" "$@"
