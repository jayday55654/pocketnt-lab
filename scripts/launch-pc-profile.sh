#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PROFILE_FILE="${1:-$REPO_ROOT/profiles/default-pc.env}"

[ -f "$PROFILE_FILE" ] || { echo "ERROR: missing profile $PROFILE_FILE" >&2; exit 1; }

set -a
# shellcheck disable=SC1090
source "$PROFILE_FILE"
set +a

: "${GAME_NAME:?GAME_NAME must be set in profile}"
: "${COMPAT_TOOL:?COMPAT_TOOL must be set in profile}"

case "$COMPAT_TOOL" in
  proton|wine|umu|dxvk|custom) ;;
  *) echo "WARN: unrecognized COMPAT_TOOL=$COMPAT_TOOL" >&2 ;;
esac

export POCKET_GAME_NAME="$GAME_NAME"
export POCKET_COMPAT_TOOL="$COMPAT_TOOL"

if [ "${DRY_RUN:-1}" = "1" ]; then
  printf 'profile=%s game=%s compat=%s frame_cap=%s overlay=%s sync=%s\n' \
    "$PROFILE_FILE" "$GAME_NAME" "$COMPAT_TOOL" \
    "${FRAME_CAP:-0}" "${ENABLE_OVERLAY:-0}" "${ENABLE_SYNC:-auto}"
  exit 0
fi

if [ "$#" -ge 2 ]; then
  shift
  exec "$@"
fi
