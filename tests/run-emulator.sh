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
NEG_LOG="${NEG_LOG:-build/apk-emu/vk-probe-negative.log}"
BAD_ICD="${BAD_ICD:-build/apk-emu/libpocketnt_bad_icd.so}"
BAD_ICD_4K="${BAD_ICD_4K:-build/apk-emu/libpocketnt_bad_icd_4k.so}"
DIAG_LOG="${DIAG_LOG:-build/apk-emu/run-diagnostics.log}"
ALIVE_WAIT="${ALIVE_WAIT:-10}"
: > "$VK_PROBE_LOG"
: > "$NEG_LOG"
: > "$DIAG_LOG"

status=""
surface_result="not run"
screen_result="not run"
alive_result="not run"
vk_result="not run"
negative_result="not run"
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
    echo "- On-screen Vulkan swapchain: $surface_result"
    echo "- Screen check (Vulkan triangle pixels): $screen_result"
    echo "- App alive after ${ALIVE_WAIT}s: $alive_result"
    echo "- Vulkan offscreen triangle (probe): $vk_result"
    echo "- Negative ICD fallback: $negative_result"
    if [ -s "$CHECK_LOG" ]; then
      echo "- Check output: \`$(tail -n 1 "$CHECK_LOG")\`"
    fi
    echo "- Artifact files: screen.png, screen.raw, screen-check.log, pocketnt-logcat.txt, vk-probe.log, vk-probe-negative.log"
  } >> "$GITHUB_STEP_SUMMARY"
}
trap write_summary EXIT

capture_diagnostics() {
  {
    echo "== utc time =="
    date -u
    echo "== window focus =="
    adb shell dumpsys window 2>/dev/null | grep -E "mCurrentFocus|mFocusedApp" || true
    echo "== resumed activity =="
    adb shell dumpsys activity activities 2>/dev/null |
      grep -E "ResumedActivity|topResumedActivity" || true
    echo "== app pid =="
    adb shell pidof com.pocketnt.lab 2>/dev/null | tr -d '\r' || true
    echo "== crash buffer =="
    adb logcat -d -b crash -t 100 2>/dev/null | tail -n 60 || true
    echo "== process events =="
    adb logcat -d -b events 2>/dev/null | grep -E 'am_(crash|anr|kill|proc_died)' | tail -n 40 || true
    echo "== app process =="
    adb shell dumpsys activity processes 2>/dev/null | grep -i pocketnt | head -n 10 || true
    echo "== logcat tail =="
    adb logcat -d -t 300 2>/dev/null | tail -n 150 || true
  } > "$DIAG_LOG" 2>&1 || true
}

capture_artifacts() {
  adb logcat -d -s PocketNT:I > "$LOGCAT" 2>/dev/null || true
  adb exec-out screencap -p > "$PNG" 2>/dev/null || true
  [ -s "$PNG" ] || rm -f "$PNG"
  capture_diagnostics
}

run_negative_case() {
  local name="$1" envs="$2" pattern="$3" out="" rc=0
  out="$(adb shell "LD_LIBRARY_PATH=/data/local/tmp $envs /data/local/tmp/pocketnt_probe" 2>&1 | tr -d '\r')" || rc=$?
  {
    echo "== $name (rc=$rc) =="
    echo "$out"
  } >> "$NEG_LOG"
  if [ "$rc" -ne 0 ] || ! grep -q "PocketNT vk: status=0" <<<"$out" ||
     ! grep -q "PocketNT triangle: PASS" <<<"$out" ||
     ! grep -qF "$pattern" <<<"$out"; then
    echo "FAIL: negative ICD case '$name' did not fall back cleanly (rc=$rc)" >&2
    echo "$out" >&2
    return 1
  fi
  echo "negative case ok: $name"
  return 0
}

ss_pid="$(adb shell pidof system_server 2>/dev/null | tr -d '\r' | awk '{print $1}' || true)"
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
if ! grep -qE 'cpu: abi=[A-Z0-9_]+ gate=(pass|blocked|n/a) hwcap=0x[0-9a-f]+ fp=[01] crc32=[01] missing="[A-Z0-9_,]*"' "$LOGCAT"; then
  echo "FAIL: missing PocketNT cpu gate line in logcat" >&2
  capture_artifacts
  exit 1
fi
echo "cpu line: $(grep -E 'cpu: abi=' "$LOGCAT" | tail -n 1)"

surface_line=""
for i in $(seq 1 30); do
  surface_line="$(adb logcat -d -s PocketNT:I | grep -E 'surface: (PASS|FAIL)' | tail -n 1 || true)"
  case "$surface_line" in
    *"surface: PASS"*) break ;;
    *"surface: FAIL"*) break ;;
  esac
  sleep 1
done
adb logcat -d -s PocketNT:I > "$LOGCAT" || true
if ! grep -qE 'surface: PASS provider=[a-z0-9_]+ device="[^"]*" size=[0-9]+x[0-9]+ format=[0-9]+ present=[a-z]+ images=[0-9]+ frame=[0-9]+' "$LOGCAT"; then
  echo "FAIL: missing on-screen Vulkan swapchain line: surface: PASS ..." >&2
  adb logcat -d -s PocketNT:I | tail -n 5 || true
  capture_artifacts
  exit 1
fi
surface_result="PASS"
echo "surface line: $(grep -E 'surface: PASS' "$LOGCAT" | tail -n 1)"

extract_app_report() {
  awk '
    {
      i = index($0, "PocketNT report: ")
      if (i > 0) {
        buf = substr($0, i + length("PocketNT report: "))
        have = 1
        next
      }
      j = index($0, "PocketNT report+: ")
      if (j > 0 && have) {
        buf = buf substr($0, j + length("PocketNT report+: "))
      }
    }
    END { if (have) print buf }
  ' "$LOGCAT"
}

app_report=""
for i in $(seq 1 10); do
  adb logcat -d -s PocketNT:I > "$LOGCAT" || true
  app_report="$(extract_app_report || true)"
  if [ -n "$app_report" ] &&
     printf '%s\n' "$app_report" | python3 tests/device_report_schema.py - > /dev/null 2>&1; then
    break
  fi
  sleep 1
done
if [ -z "$app_report" ]; then
  echo "FAIL: missing app PocketNT report JSON lines in logcat" >&2
  capture_artifacts
  exit 1
fi
if ! printf '%s\n' "$app_report" | python3 tests/device_report_schema.py -; then
  echo "FAIL: app report JSON failed schema validation" >&2
  capture_artifacts
  exit 1
fi
if ! printf '%s\n' "$app_report" | python3 -c '
import json, sys
r = json.load(sys.stdin)
assert r["surface"]["status"] == "pass", r["surface"]
assert r["surface"]["vk_result"] == "VK_SUCCESS", r["surface"]
assert r["requirements"]["android_surface"] == "pass", r["requirements"]
'; then
  echo "FAIL: app report does not show the passed on-screen surface" >&2
  capture_artifacts
  exit 1
fi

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
  if ./tests/ci-check.sh screen "$SCREEN" > "$CHECK_LOG" 2>&1; then
    screen_ok=1
    break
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
pid=""
focus=""
alive_result="FAIL"
for attempt in 1 2 3; do
  pid="$(adb shell pidof com.pocketnt.lab | tr -d '\r' || true)"
  focus="$(adb shell dumpsys window | grep -m1 mCurrentFocus || true)"
  if [ -n "$pid" ] && echo "$focus" | grep -q "com.pocketnt.lab" &&
     ! echo "$focus" | grep -q "Application Not Responding"; then
    alive_result="PASS"
    break
  fi
  if echo "$focus" | grep -q "Application Not Responding"; then
    echo "ANR dialog in front during alive check; recovering (attempt $attempt)"
    adb shell am force-stop com.google.android.apps.nexuslauncher || true
    adb shell am start -n com.pocketnt.lab/android.app.NativeActivity > /dev/null || true
  elif [ -n "$pid" ]; then
    echo "app not focused during alive check; bringing it back (attempt $attempt)"
    adb shell am start -n com.pocketnt.lab/android.app.NativeActivity > /dev/null || true
  else
    break
  fi
  sleep 2
done
if [ "$alive_result" != "PASS" ]; then
  ss_now="$(adb shell pidof system_server 2>/dev/null | tr -d '\r' | awk '{print $1}' || true)"
  crash_buf="$(adb logcat -d -b crash -t 200 2>/dev/null || true)"
  app_crash=0
  if grep -qE 'Cmdline: (com\.pocketnt\.lab|pocketnt)' <<<"$crash_buf"; then
    app_crash=1
  fi
  if [ "$app_crash" -eq 0 ]; then
    if [ -n "$ss_pid" ] && [ -n "$ss_now" ] && [ "$ss_pid" != "$ss_now" ]; then
      echo "emulator framework restarted (system_server pid '$ss_pid' -> '$ss_now'); relaunching app and re-checking"
    else
      echo "app process gone without an app crash (emulator memory pressure or system restart); relaunching app and re-checking"
    fi
    for i in $(seq 1 30); do
      adb shell pm path com.pocketnt.lab > /dev/null 2>&1 && break
      sleep 2
    done
    adb shell svc power stayon true || true
    adb shell wm dismiss-keyguard || true
    adb logcat -c || true
    adb shell am start -W -n com.pocketnt.lab/android.app.NativeActivity || true
    surface_line=""
    for i in $(seq 1 30); do
      surface_line="$(adb logcat -d -s PocketNT:I | grep -E 'surface: (PASS|FAIL)' | tail -n 1 || true)"
      case "$surface_line" in
        *"surface: PASS"*|*"surface: FAIL"*) break ;;
      esac
      sleep 1
    done
    adb logcat -d -s PocketNT:I > "$LOGCAT" || true
    if ! grep -qE 'surface: PASS provider=[a-z0-9_]+ device="[^"]*" size=[0-9]+x[0-9]+ format=[0-9]+ present=[a-z]+ images=[0-9]+ frame=[0-9]+' "$LOGCAT"; then
      capture_artifacts
      echo "FAIL: missing on-screen Vulkan swapchain line after relaunch" >&2
      exit 1
    fi
    echo "surface line after restart: $(grep -E 'surface: PASS' "$LOGCAT" | tail -n 1)"
    screen_ok=0
    for attempt in $(seq 1 15); do
      sleep 2
      adb exec-out screencap > "$SCREEN"
      if ./tests/ci-check.sh screen "$SCREEN" > "$CHECK_LOG" 2>&1; then
        screen_ok=1
        break
      fi
      echo "screen not ready after relaunch (attempt $attempt)"
    done
    cat "$CHECK_LOG"
    if [ "$screen_ok" -ne 1 ]; then
      capture_artifacts
      echo "FAIL: app screen not visible after relaunch" >&2
      exit 1
    fi
    sleep "$ALIVE_WAIT"
    pid="$(adb shell pidof com.pocketnt.lab | tr -d '\r' || true)"
    focus="$(adb shell dumpsys window | grep -m1 mCurrentFocus || true)"
    if [ -n "$pid" ] && echo "$focus" | grep -q "com.pocketnt.lab" &&
       ! echo "$focus" | grep -q "Application Not Responding"; then
      alive_result="PASS"
      echo "app alive after ${ALIVE_WAIT}s following relaunch: pid=$pid"
    fi
  fi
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
    if ! grep -qE '^PocketNT cpu: abi=[A-Z0-9_]+ gate=(pass|blocked|n/a) hwcap=0x[0-9a-f]+ fp=[01] crc32=[01] missing="[A-Z0-9_,]*"' "$VK_PROBE_LOG"; then
      echo "FAIL: missing PocketNT cpu gate line from probe" >&2
      probe_rc=1
    fi
    report_line="$(grep -m 1 '^PocketNT report: ' "$VK_PROBE_LOG" || true)"
    if [ -z "$report_line" ]; then
      echo "FAIL: missing PocketNT report JSON line from probe" >&2
      probe_rc=1
    elif ! printf '%s\n' "${report_line#PocketNT report: }" | python3 tests/device_report_schema.py -; then
      echo "FAIL: probe JSON report failed schema validation" >&2
      probe_rc=1
    fi
    case "$probe_rc" in
      0) vk_result="PASS" ;;
      2) vk_result="NO VULKAN"; probe_rc=0 ;;
      *) vk_result="FAIL" ;;
    esac
  else
    vk_result="FAIL"
    probe_rc=1
    echo "FAIL: could not push Vulkan probe" | tee "$VK_PROBE_LOG" >&2
  fi
else
  echo "Vulkan probe binary not found; skipping"
  vk_result="NOT RUN"
fi

negative_rc=0
if [ "$vk_result" = "PASS" ]; then
  if [ -f "$BAD_ICD" ] && [ -f "$BAD_ICD_4K" ]; then
    : > "$NEG_LOG"
    adb push "$BAD_ICD" /data/local/tmp/libpocketnt_bad_icd.so > /dev/null 2>&1 || true
    adb push "$BAD_ICD_4K" /data/local/tmp/libpocketnt_bad_icd_4k.so > /dev/null 2>&1 || true
    adb shell 'printf "not an elf" > /data/local/tmp/pocketnt_bad_icd.bin; printf "not a zip" > /data/local/tmp/pocketnt_bad_turnip.zip; rm -rf /data/local/tmp/pocketnt-data' || true
    negative_ok=1
    run_negative_case "corrupt-icd" \
      "POCKETNT_VK_ICD=/data/local/tmp/pocketnt_bad_icd.bin" \
      'fallback_reason="custom=not a valid ELF64 file"' || negative_ok=0
    run_negative_case "bad-icd-init" \
      "POCKETNT_VK_ICD=/data/local/tmp/libpocketnt_bad_icd.so" \
      'fallback_reason="custom=ICD interface negotiation failed"' || negative_ok=0
    run_negative_case "four-k-icd" \
      "POCKETNT_VK_ICD=/data/local/tmp/libpocketnt_bad_icd_4k.so" \
      'fallback_reason="custom=bad 16K ELF alignment"' || negative_ok=0
    run_negative_case "sdcard-icd" \
      "POCKETNT_VK_ICD=/sdcard/pocketnt_evil.so" \
      'fallback_reason="custom=blocked shared-storage path"' || negative_ok=0
    run_negative_case "corrupt-turnip-zip" \
      "POCKETNT_DATA_DIR=/data/local/tmp/pocketnt-data POCKETNT_TURNIP_ZIP=/data/local/tmp/pocketnt_bad_turnip.zip" \
      'PocketNT turnip: NONE' || negative_ok=0
    cat "$NEG_LOG" || true
    if [ "$negative_ok" -eq 1 ]; then
      negative_result="PASS"
    else
      negative_result="FAIL"
      negative_rc=1
    fi
  else
    echo "FAIL: negative ICD fixtures missing ($BAD_ICD, $BAD_ICD_4K)" >&2
    negative_result="FAIL"
    negative_rc=1
  fi
elif [ "$vk_result" = "NOT RUN" ]; then
  negative_result="NOT RUN"
fi
capture_artifacts
if [ "$probe_rc" -ne 0 ]; then
  exit 1
fi
if [ "$negative_rc" -ne 0 ]; then
  exit 1
fi
