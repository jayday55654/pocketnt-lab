#!/usr/bin/env bash
set -euo pipefail

MODE="${1:-}"
case "$MODE" in
  "")
    JOB="emulator"
    PATTERN='host_page=[0-9]+ requires_16k_shim=[01] vk_probe=-?[0-9]+'
    ;;
  shim-yes)
    JOB="emulator-16k"
    PATTERN='host_page=[0-9]+ requires_16k_shim=1 vk_probe=-?[0-9]+'
    ;;
  *)
    echo "usage: $0 [shim-yes]" >&2
    exit 2
    ;;
esac

APK="${APK:-build/apk-emu/pocketnt-lab-debug.apk}"
SCREEN="${SCREEN:-build/apk-emu/screen.raw}"
PNG="${PNG:-build/apk-emu/screen.png}"
CHECK_LOG="${CHECK_LOG:-build/apk-emu/screen-check.log}"
LOGCAT="${LOGCAT:-build/apk-emu/pocketnt-logcat.txt}"
PROBE="${PROBE:-build/apk-emu/pocketnt_probe}"
PROBE_LIB="${PROBE_LIB:-build/apk-emu/libpocketnt_gpu_vk.so}"
VK_PROBE_LOG="${VK_PROBE_LOG:-build/apk-emu/vk-probe.log}"
ALIVE_WAIT="${ALIVE_WAIT:-10}"

status=""
screen_result="not run"
alive_result="not run"
vk_result="not run"
summary_written=0

write_summary() {
  [ -n "${GITHUB_STEP_SUMMARY:-}" ] || return 0
  [ "$summary_written" -eq 0 ] || return 0
  summary_written=1
  {
    echo "### Emulator result ($JOB)"
    echo ""
    if [ -n "$status" ]; then
      echo "- PocketNT line: \`$status\`"
    else
      echo "- PocketNT line: missing"
    fi
    echo "- Screen check: $screen_result"
    echo "- App alive after ${ALIVE_WAIT}s: $alive_result"
    echo "- Vulkan triangle: $vk_result"
    if [ -s "$CHECK_LOG" ]; then
      echo "- Check output: \`$(tail -n 1 "$CHECK_LOG")\`"
    fi
    echo "- Artifact files: screen.png, screen.raw, screen-check.log, pocketnt-logcat.txt, vk-probe.log"
  } >> "$GITHUB_STEP_SUMMARY"
}
trap write_summary EXIT

capture_artifacts() {
  adb logcat -d -s PocketNT:I > "$LOGCAT" 2>/dev/null || true
  adb exec-out screencap -p > "$PNG" 2>/dev/null || true
  [ -s "$PNG" ] || rm -f "$PNG"
}

adb install -r "$APK"
adb shell svc power stayon true || true
adb shell input keyevent 224 || true
adb shell wm dismiss-keyguard || true
adb shell input keyevent 82 || true
adb shell settings put global hide_error_dialogs 1 || true
adb logcat -c
adb shell am start -W -n com.pocketnt.lab/android.app.NativeActivity
for i in $(seq 1 30); do
  status="$(adb logcat -d -s PocketNT:I | grep -E "$PATTERN" | tail -n 1 || true)"
  [ -n "$status" ] && break
  sleep 1
done
adb logcat -d -s PocketNT:I | tee "$LOGCAT" || true
if [ -z "$status" ]; then
  echo "FAIL: missing PocketNT status line: $PATTERN" >&2
  capture_artifacts
  exit 1
fi
echo "status line: $status"

screen_ok=0
for attempt in $(seq 1 15); do
  focus="$(adb shell dumpsys window | grep -m1 mCurrentFocus || true)"
  if echo "$focus" | grep -q "Application Not Responding"; then
    echo "ANR dialog in front; closing launcher dialog"
    adb shell am force-stop com.google.android.apps.nexuslauncher || true
    adb shell am start -n com.pocketnt.lab/android.app.NativeActivity > /dev/null || true
  fi
  sleep 2
  adb exec-out screencap > "$SCREEN"
  if [ "$MODE" = "shim-yes" ]; then
    if ./tests/ci-check.sh screen "$SCREEN" shim-yes > "$CHECK_LOG" 2>&1; then
      screen_ok=1
      break
    fi
  else
    if ./tests/ci-check.sh screen "$SCREEN" > "$CHECK_LOG" 2>&1; then
      screen_ok=1
      break
    fi
  fi
  echo "screen not ready (attempt $attempt)"
done
if [ "$screen_ok" -eq 1 ]; then
  screen_result="PASS"
else
  screen_result="FAIL"
fi
cat "$CHECK_LOG"
if [ "$screen_ok" -ne 1 ]; then
  echo "FAIL: app screen not visible after 15 attempts" >&2
  adb shell dumpsys window | grep -E "mCurrentFocus|mFocusedApp" || true
  adb logcat -d -s PocketNT:I | tail -n 5 || true
  capture_artifacts
  exit 1
fi

sleep "$ALIVE_WAIT"
pid="$(adb shell pidof com.pocketnt.lab | tr -d '\r' || true)"
focus="$(adb shell dumpsys window | grep -m1 mCurrentFocus || true)"
if [ -n "$pid" ] && echo "$focus" | grep -q "com.pocketnt.lab" &&
   ! echo "$focus" | grep -q "Application Not Responding"; then
  alive_result="PASS"
else
  alive_result="FAIL"
fi
if [ "$alive_result" != "PASS" ]; then
  capture_artifacts
  echo "FAIL: app not alive after ${ALIVE_WAIT}s: pid='$pid' focus='$focus'" >&2
  adb logcat -d -s PocketNT:I | tail -n 5 || true
  exit 1
fi
echo "app alive after ${ALIVE_WAIT}s: pid=$pid"

probe_rc=0
if [ -f "$PROBE" ] && [ -f "$PROBE_LIB" ]; then
  echo "running PocketNT Vulkan probe"
  if adb push "$PROBE" /data/local/tmp/pocketnt_probe > /dev/null 2>&1 &&
     adb push "$PROBE_LIB" /data/local/tmp/libpocketnt_gpu_vk.so > /dev/null 2>&1; then
    adb shell chmod 755 /data/local/tmp/pocketnt_probe || true
    adb shell "LD_LIBRARY_PATH=/data/local/tmp /data/local/tmp/pocketnt_probe" 2>&1 | tr -d '\r' > "$VK_PROBE_LOG" || probe_rc=$?
    cat "$VK_PROBE_LOG" || true
    case "$probe_rc" in
      0) vk_result="PASS" ;;
      2) vk_result="NO VULKAN"; probe_rc=0 ;;
      *) vk_result="FAIL" ;;
    esac
  else
    vk_result="FAIL"
    probe_rc=1
    echo "FAIL: could not push Vulkan probe" >&2
  fi
else
  echo "Vulkan probe binary not found; skipping"
  vk_result="NOT RUN"
fi
capture_artifacts
if [ "$probe_rc" -ne 0 ]; then
  exit 1
fi
