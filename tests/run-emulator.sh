#!/usr/bin/env bash
set -euo pipefail

MODE="${1:-}"
case "$MODE" in
  "")
    PATTERN='host_page=[0-9]+ requires_16k_shim=[01] vk_probe=-?[0-9]+'
    ;;
  shim-yes)
    PATTERN='host_page=[0-9]+ requires_16k_shim=1 vk_probe=-?[0-9]+'
    ;;
  *)
    echo "usage: $0 [shim-yes]" >&2
    exit 2
    ;;
esac

APK="${APK:-build/apk-emu/pocketnt-lab-debug.apk}"
SCREEN="${SCREEN:-build/apk-emu/screen.raw}"

adb install -r "$APK"
adb shell wm dismiss-keyguard || true
adb shell input keyevent 82 || true
adb logcat -c
adb shell am start -W -n com.pocketnt.lab/android.app.NativeActivity
status=""
for i in $(seq 1 30); do
  status="$(adb logcat -d -s PocketNT:I | grep -E "$PATTERN" | tail -n 1 || true)"
  [ -n "$status" ] && break
  sleep 1
done
adb logcat -d -s PocketNT:I
if [ -z "$status" ]; then
  echo "FAIL: missing PocketNT status line: $PATTERN" >&2
  exit 1
fi
echo "status line: $status"
sleep 2
adb exec-out screencap > "$SCREEN"
if [ "$MODE" = "shim-yes" ]; then
  ./tests/ci-check.sh screen "$SCREEN" shim-yes
else
  ./tests/ci-check.sh screen "$SCREEN"
fi
