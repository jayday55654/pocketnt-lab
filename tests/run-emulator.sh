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
UI_PNG="${UI_PNG:-build/apk-emu/screen-ui.png}"
UI_HOME_PNG="${UI_HOME_PNG:-build/apk-emu/screen-home.png}"
UI_SETUP_PNG="${UI_SETUP_PNG:-build/apk-emu/screen-setup.png}"
UI_DESKTOP_PNG="${UI_DESKTOP_PNG:-build/apk-emu/screen-desktop.png}"
UI_SPLASH_PNG="${UI_SPLASH_PNG:-build/apk-emu/screen-splash.png}"
UI_START_PNG="${UI_START_PNG:-build/apk-emu/screen-start.png}"
UI_GUIDE_PNG="${UI_GUIDE_PNG:-build/apk-emu/screen-guide.png}"
UI_LOG="${UI_LOG:-build/apk-emu/ui-smoke.log}"
SHELL_FILES_PNG="${SHELL_FILES_PNG:-build/apk-emu/screen-files.png}"
SHELL_SETUP_PNG="${SHELL_SETUP_PNG:-build/apk-emu/screen-setup.png}"
SHELL_PROGRAMS_PNG="${SHELL_PROGRAMS_PNG:-build/apk-emu/screen-programs.png}"
SHELL_TERMINAL_PNG="${SHELL_TERMINAL_PNG:-build/apk-emu/screen-terminal.png}"
SHELL_LAUNCHLOG_PNG="${SHELL_LAUNCHLOG_PNG:-build/apk-emu/screen-launchlog.png}"
SHELL_WINDOWS_PNG="${SHELL_WINDOWS_PNG:-build/apk-emu/screen-windows.png}"
SHELL_TASKVIEW_PNG="${SHELL_TASKVIEW_PNG:-build/apk-emu/screen-taskview.png}"
SHELL_SEARCH_PNG="${SHELL_SEARCH_PNG:-build/apk-emu/screen-search.png}"
SHELL_STARTMENU_PNG="${SHELL_STARTMENU_PNG:-build/apk-emu/screen-startmenu.png}"
SHELL_TRACKPAD_PNG="${SHELL_TRACKPAD_PNG:-build/apk-emu/screen-trackpad.png}"
SHELL_BROWSER_PNG="${SHELL_BROWSER_PNG:-build/apk-emu/screen-browser.png}"
UI_TRIANGLE_RAW="${UI_TRIANGLE_RAW:-build/apk-emu/ui-triangle.raw}"
UI_AFTER_EXIT_PNG="${UI_AFTER_EXIT_PNG:-build/apk-emu/ui-after-exit.png}"
UI_SETTLE="${UI_SETTLE:-2}"
ALIVE_WAIT="${ALIVE_WAIT:-10}"
UI_STATE_TIMEOUT="${UI_STATE_TIMEOUT:-45}"
: > "$VK_PROBE_LOG"
: > "$NEG_LOG"
: > "$DIAG_LOG"
: > "$UI_LOG"

status=""
surface_result="not run"
screen_result="not run"
alive_result="not run"
vk_result="not run"
negative_result="not run"
ui_nav_result="not run"
ui_ui_result="not run"
ui_home_result="not run"
ui_setup_result="not run"
ui_desktop_result="not run"
ui_splash_result="not run"
ui_start_result="not run"
ui_guide_result="not run"
shell_multi_result="not run"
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
    echo "- UI navigation (tap/Back/Menu enter, Back exit): $ui_nav_result"
    echo "- UI screens (--es screen): ui=$ui_ui_result home=$ui_home_result setup=$ui_setup_result desktop=$ui_desktop_result splash=$ui_splash_result start=$ui_start_result guide=$ui_guide_result"
    echo "- Shell multitasking smoke (floating windows, Files, Setup, Programs, Terminal, Launch Log, Task View): $shell_multi_result"
    if [ -s "$CHECK_LOG" ]; then
      echo "- Check output: \`$(tail -n 1 "$CHECK_LOG")\`"
    fi
    if [ -s "$UI_LOG" ]; then
      grep -E '^(ui screen check ok|ui landscape check ok|ok: UI navigation smoke)' "$UI_LOG" | sed 's/^/- UI check: /' || true
    fi
    echo "- Artifact files: screen.png, screen.raw, screen-check.log, screen-ui.png, screen-home.png, screen-setup.png, screen-desktop.png, screen-guide.png, screen-splash.png, screen-start.png, screen-files.png, screen-programs.png, screen-terminal.png, screen-launchlog.png, screen-windows.png, screen-taskview.png, screen-search.png, screen-startmenu.png, screen-trackpad.png, screen-browser.png, ui-smoke.log, pocketnt-logcat.txt, vk-probe.log, vk-probe-negative.log"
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

ui_log() {
  printf '%s\n' "$*" >> "$UI_LOG"
  printf '%s\n' "$*"
}

app_pid() {
  adb shell pidof com.pocketnt.lab 2>/dev/null | tr -d '\r' | awk '{print $1}' || true
}

app_focus() {
  adb shell dumpsys window 2>/dev/null | grep -m1 mCurrentFocus || true
}

app_crash_detected() {
  local crash log
  crash="$(adb logcat -d -b crash -t 200 2>/dev/null || true)"
  if grep -qE 'Cmdline: (com\.pocketnt\.lab|pocketnt)|Process: com\.pocketnt\.lab' <<<"$crash"; then
    return 0
  fi
  log="$(adb logcat -d -s AndroidRuntime:E 2>/dev/null || true)"
  if grep -A 2 'FATAL EXCEPTION' <<<"$log" | grep -qE 'Process: com\.pocketnt\.lab|com\.pocketnt\.lab'; then
    return 0
  fi
  return 1
}

verify_app_healthy() {
  local label="$1" expect_pid="${2:-}" pid focus
  pid="$(app_pid)"
  focus="$(app_focus)"
  if [ -z "$pid" ]; then
    ui_log "FAIL: $label: app process is gone"
    return 1
  fi
  if [ -n "$expect_pid" ] && [ "$pid" != "$expect_pid" ]; then
    ui_log "FAIL: $label: app restarted (pid $expect_pid -> $pid)"
    return 1
  fi
  if ! grep -q 'com.pocketnt.lab' <<<"$focus" ||
     grep -q 'Application Not Responding' <<<"$focus"; then
    ui_log "FAIL: $label: app is not focused: $focus"
    return 1
  fi
  if app_crash_detected; then
    ui_log "FAIL: $label: crash or FATAL EXCEPTION in logcat"
    return 1
  fi
  ui_log "ok: $label: app alive pid=$pid and focused"
  return 0
}

wait_for_pocketnt_log() {
  local pattern="$1" timeout="${2:-20}" line=""
  for _ in $(seq 1 "$timeout"); do
    line="$(adb logcat -d -s PocketNT:I 2>/dev/null | grep -E "$pattern" | tail -n 1 || true)"
    if [ -n "$line" ]; then
      printf '%s\n' "$line"
      return 0
    fi
    sleep 1
  done
  return 1
}

dump_ui_diag() {
  {
    echo "== UI diagnostic: $1 =="
    date -u
    echo "pid=$(app_pid)"
    echo "focus=$(app_focus)"
    adb logcat -d -b crash -t 80 2>/dev/null | tail -n 40 || true
    adb logcat -d -s PocketNT:I AndroidRuntime:E 2>/dev/null | tail -n 80 || true
  } >> "$UI_LOG" 2>&1 || true
}

screen_size_xy() {
  local size w h
  size="$(adb shell wm size 2>/dev/null | tr -d '\r' | grep -oE '[0-9]+x[0-9]+' | tail -n 1 || true)"
  if [ -z "$size" ]; then
    size="1080x2400"
  fi
  w="${size%x*}"
  h="${size#*x}"
  printf '%s %s\n' "$w" "$h"
}

check_triangle_visible() {
  local label="$1" attempts="${2:-10}" out=""
  for _ in $(seq 1 "$attempts"); do
    adb exec-out screencap > "$UI_TRIANGLE_RAW" 2>/dev/null || true
    if out="$(./tests/ci-check.sh screen "$UI_TRIANGLE_RAW" 2>&1)"; then
      ui_log "ok: $label: $out"
      return 0
    fi
    sleep 1
  done
  ui_log "FAIL: $label: Vulkan triangle not visible"
  [ -n "$out" ] && ui_log "$out"
  return 1
}

check_nonblank_screen() {
  local label="$1" out="" surface=""
  adb exec-out screencap -p > "$UI_AFTER_EXIT_PNG" 2>/dev/null || true
  if [ ! -s "$UI_AFTER_EXIT_PNG" ]; then
    ui_log "FAIL: $label: screenshot missing or empty"
    return 1
  fi
  if ! out="$(./tests/ci-check.sh ui-screen "$UI_AFTER_EXIT_PNG" 2>&1)"; then
    ui_log "FAIL: $label: screen is blank or failed pixel variance check"
    ui_log "$out"
    return 1
  fi
  surface="$(adb logcat -d -s PocketNT:I 2>/dev/null | grep -E 'surface: (PASS|FAIL)' | tail -n 1 || true)"
  if [ -n "$surface" ]; then
    ui_log "info: $label: $surface"
  fi
  ui_log "ok: $label: $out"
  return 0
}

launch_default_view() {
  local surface_line=""
  adb shell am force-stop com.pocketnt.lab >/dev/null 2>&1 || true
  for _ in $(seq 1 10); do
    [ -z "$(app_pid)" ] && break
    sleep 1
  done
  adb logcat -c >/dev/null 2>&1 || true
  adb shell am start -W -n com.pocketnt.lab/.PocketntActivity --es mode smoke >/dev/null 2>&1
  for _ in $(seq 1 30); do
    surface_line="$(adb logcat -d -s PocketNT:I 2>/dev/null | grep -E 'surface: PASS provider=' | tail -n 1 || true)"
    [ -n "$surface_line" ] && break
    sleep 1
  done
  if [ -z "$surface_line" ]; then
    ui_log "FAIL: default launch: missing surface: PASS line"
    return 1
  fi
  ui_log "default launch: $surface_line"
  sleep 2
  return 0
}

nav_entry() {
  local kind="$1" name="$2" w h line="" pattern='ui: opened by tap screen=0'
  ui_log "== UI navigation ($kind): $name =="
  adb logcat -c >/dev/null 2>&1 || true
  case "$kind" in
    tap)
      read -r w h <<<"$(screen_size_xy)"
      adb shell input tap $((w / 2)) $((h / 2)) >/dev/null 2>&1 || true
      ;;
    back-key)
      adb shell input keyevent 4 >/dev/null 2>&1 || true
      pattern='ui: opened by key screen=0'
      ;;
    menu-key)
      adb shell input keyevent 82 >/dev/null 2>&1 || true
      pattern='ui: opened by key screen=0'
      ;;
  esac
  if ! line="$(wait_for_pocketnt_log "$pattern" 15)"; then
    ui_log "FAIL: $name: missing '$pattern'"
    dump_ui_diag "$name enter"
    return 1
  fi
  ui_log "ok: $name enter: $line"
  sleep 1
  if ! verify_app_healthy "$name after enter" ""; then
    dump_ui_diag "$name after enter"
    return 1
  fi
  adb logcat -c >/dev/null 2>&1 || true
  adb shell input keyevent 4 >/dev/null 2>&1 || true
  if ! line="$(wait_for_pocketnt_log 'ui: closed - back to Vulkan view' 15)"; then
    ui_log "FAIL: $name: missing 'ui: closed - back to Vulkan view'"
    dump_ui_diag "$name exit"
    return 1
  fi
  ui_log "ok: $name exit: $line"
  sleep 1
  if ! verify_app_healthy "$name after exit" ""; then
    dump_ui_diag "$name after exit"
    return 1
  fi
  if ! check_nonblank_screen "$name after exit"; then
    dump_ui_diag "$name screen"
    return 1
  fi
  if ! check_triangle_visible "$name after exit" 10; then
    dump_ui_diag "$name after exit triangle"
    return 1
  fi
  if grep -q 'VK_ERROR_NATIVE_WINDOW_IN_USE_KHR' "$UI_LOG"; then
    ui_log "FAIL: $name: ui-smoke.log contains VK_ERROR_NATIVE_WINDOW_IN_USE_KHR"
    return 1
  fi
  return 0
}

run_ui_nav_smoke() {
  ui_log "== UI navigation smoke: tap, Back key, Menu key enter; Back exits =="
  if ! launch_default_view; then
    dump_ui_diag "nav default launch"
    return 1
  fi
  sleep 1
  if ! verify_app_healthy "nav default view" ""; then
    dump_ui_diag "nav default view"
    return 1
  fi
  if ! check_triangle_visible "nav default view" 10; then
    dump_ui_diag "nav default triangle"
    return 1
  fi
  if ! nav_entry tap "tap triangle"; then return 1; fi
  if ! nav_entry back-key "Back key"; then return 1; fi
  if ! nav_entry menu-key "Menu key"; then return 1; fi
  if grep -q 'VK_ERROR_NATIVE_WINDOW_IN_USE_KHR' "$UI_LOG"; then
    ui_log "FAIL: ui-smoke.log contains VK_ERROR_NATIVE_WINDOW_IN_USE_KHR"
    return 1
  fi
  ui_log "ok: UI navigation smoke passed (tap, Back, Menu enter; Back exit; Vulkan triangle restored)"
  return 0
}

run_ui_intent_screen() {
  local name="$1" expect_screen="$2" out_png="$3"
  local label="--es screen $name"
  local line="" ready_line="" pid="" check_out=""
  ui_log "== UI screen launch: $label =="
  adb shell am force-stop com.pocketnt.lab >/dev/null 2>&1 || true
  for _ in $(seq 1 10); do
    [ -z "$(app_pid)" ] && break
    sleep 1
  done
  adb logcat -c >/dev/null 2>&1 || true
  rm -f "$out_png"
  adb shell am start -W -n com.pocketnt.lab/.PocketntActivity --es screen "$name" >/dev/null 2>&1 || true
  if ! line="$(wait_for_pocketnt_log "ui: opened by intent screen=$expect_screen" 20)"; then
    ui_log "FAIL: $label: missing 'ui: opened by intent screen=$expect_screen'"
    dump_ui_diag "$label start"
    return 1
  fi
  ui_log "ok: $label: $line"
  ready_line="$(adb logcat -d -s PocketNT:I 2>/dev/null | grep -E 'ui: ready games=' | tail -n 1 || true)"
  if [ -z "$ready_line" ]; then
    ui_log "FAIL: $label: missing 'ui: ready' line"
    dump_ui_diag "$label ready"
    return 1
  fi
  ui_log "ok: $label: $ready_line"
  pid="$(app_pid)"
  sleep "$UI_SETTLE"
  if ! verify_app_healthy "$label after ${UI_SETTLE}s" "$pid"; then
    dump_ui_diag "$label alive"
    return 1
  fi
  adb exec-out screencap -p > "$out_png" 2>/dev/null || true
  if [ ! -s "$out_png" ]; then
    ui_log "FAIL: $label: screenshot missing or empty: $out_png"
    dump_ui_diag "$label screenshot"
    return 1
  fi
  if ! check_out="$(./tests/ci-check.sh ui-screen "$out_png" 2>&1)"; then
    ui_log "$check_out"
    ui_log "FAIL: $label: PNG is blank or failed pixel variance check"
    dump_ui_diag "$label variance"
    return 1
  fi
  ui_log "$check_out"
  if ! check_out="$(./tests/ci-check.sh ui-landscape "$out_png" 2>&1)"; then
    ui_log "$check_out"
    ui_log "FAIL: $label: PNG is not a landscape shell screenshot"
    dump_ui_diag "$label landscape"
    return 1
  fi
  ui_log "$check_out"
  if ! verify_app_healthy "$label after screenshot" "$pid"; then
    dump_ui_diag "$label after screenshot"
    return 1
  fi
  return 0
}

run_shell_intent_screen() {
  local name="$1" expect_log="$2" out_png="$3"
  local label="--es screen $name (Java shell)"
  local line="" ready_line="" pid="" check_out=""
  ui_log "== UI shell launch: $label =="
  adb shell am force-stop com.pocketnt.lab >/dev/null 2>&1 || true
  for _ in $(seq 1 10); do
    [ -z "$(app_pid)" ] && break
    sleep 1
  done
  adb logcat -c >/dev/null 2>&1 || true
  rm -f "$out_png"
  adb shell am start -W -n com.pocketnt.lab/.PocketntActivity --es screen "$name" >/dev/null 2>&1 || true
  if ! line="$(wait_for_pocketnt_log "shell: opened screen=$expect_log" 20)"; then
    ui_log "FAIL: $label: missing 'shell: opened screen=$expect_log'"
    dump_ui_diag "$label start"
    return 1
  fi
  ui_log "ok: $label: $line"
  ready_line=""
  for _ in $(seq 1 20); do
    ready_line="$(adb logcat -d -s PocketNT:I 2>/dev/null | grep -E 'shell: ready [0-9]+x[0-9]+ orientation=landscape' | tail -n 1 || true)"
    [ -n "$ready_line" ] && break
    sleep 1
  done
  if [ -z "$ready_line" ]; then
    ui_log "FAIL: $label: missing landscape 'shell: ready' line"
    dump_ui_diag "$label ready"
    return 1
  fi
  ui_log "ok: $label: $ready_line"
  pid="$(app_pid)"
  sleep "$UI_SETTLE"
  if ! verify_app_healthy "$label after ${UI_SETTLE}s" "$pid"; then
    dump_ui_diag "$label alive"
    return 1
  fi
  adb exec-out screencap -p > "$out_png" 2>/dev/null || true
  if [ ! -s "$out_png" ]; then
    ui_log "FAIL: $label: screenshot missing or empty: $out_png"
    dump_ui_diag "$label screenshot"
    return 1
  fi
  if ! check_out="$(./tests/ci-check.sh ui-screen "$out_png" 2>&1)"; then
    ui_log "$check_out"
    ui_log "FAIL: $label: PNG is blank or failed pixel variance check"
    dump_ui_diag "$label variance"
    return 1
  fi
  ui_log "$check_out"
  if ! check_out="$(./tests/ci-check.sh ui-landscape "$out_png" 2>&1)"; then
    ui_log "$check_out"
    ui_log "FAIL: $label: PNG is not landscape"
    dump_ui_diag "$label landscape"
    return 1
  fi
  ui_log "$check_out"
  if ! verify_app_healthy "$label after screenshot" "$pid"; then
    dump_ui_diag "$label after screenshot"
    return 1
  fi
  return 0
}

density_px_per_dp() {
  local d=""
  d="$(adb shell wm density 2>/dev/null | tr -d '\r' | grep -oE 'density: [0-9]+' | grep -oE '[0-9]+' | tail -n 1 || true)"
  [ -n "$d" ] || d=420
  awk -v d="$d" 'BEGIN { printf "%.4f", d / 160.0 }'
}

px_dp() {
  awk -v v="$1" -v d="$2" 'BEGIN { printf "%d", v * d + 0.5 }'
}

sc_xy() {
  adb logcat -d -s PocketNT:I 2>/dev/null |
    grep -E "shell: desktop shortcut $1 cx=[0-9]+ cy=[0-9]+" | tail -n 1 |
    sed -nE 's/.*cx=([0-9]+) cy=([0-9]+).*/\1 \2/p' || true
}

taskbar_xy() {
  adb logcat -d -s PocketNT:I 2>/dev/null |
    grep -E 'shell: taskbar ' | tail -n 1 |
    grep -oE "taskview cx=[0-9]+ cy=[0-9]+|start cx=[0-9]+ cy=[0-9]+|win=$1 cx=[0-9]+ cy=[0-9]+" |
    tail -n 1 | sed -nE 's/.*cx=([0-9]+) cy=([0-9]+).*/\1 \2/p' || true
}

taskview_xy() {
  adb logcat -d -s PocketNT:I 2>/dev/null |
    grep -E 'shell: taskbar ' | tail -n 1 |
    grep -oE 'taskview cx=[0-9]+ cy=[0-9]+' | head -n 1 |
    sed -nE 's/.*cx=([0-9]+) cy=([0-9]+).*/\1 \2/p' || true
}

start_xy() {
  adb logcat -d -s PocketNT:I 2>/dev/null |
    grep -E 'shell: taskbar ' | tail -n 1 |
    grep -oE 'start cx=[0-9]+ cy=[0-9]+' | head -n 1 |
    sed -nE 's/.*cx=([0-9]+) cy=([0-9]+).*/\1 \2/p' || true
}

menu_xy() {
  adb logcat -d -s PocketNT:I 2>/dev/null |
    grep -E 'shell: taskbar ' | tail -n 1 |
    grep -oE 'menu cx=[0-9]+ cy=[0-9]+' | head -n 1 |
    sed -nE 's/.*cx=([0-9]+) cy=([0-9]+).*/\1 \2/p' || true
}

quickmenu_trackpad_xy() {
  adb logcat -d -s PocketNT:I 2>/dev/null |
    grep -E 'shell: quickmenu trackpad ' | tail -n 1 |
    sed -nE 's/.*cx=([0-9]+) cy=([0-9]+).*/\1 \2/p' || true
}

program_open_xy() {
  adb logcat -d -s PocketNT:I 2>/dev/null |
    grep -E "shell: programs open id=$1 cx=[0-9]+ cy=[0-9]+" | tail -n 1 |
    sed -nE 's/.*cx=([0-9]+) cy=([0-9]+).*/\1 \2/p' || true
}

trackpad_ctl_xy() {
  adb logcat -d -s PocketNT:I 2>/dev/null |
    grep -E 'shell: trackpad overlay ' | tail -n 1 |
    grep -oE "$1=[0-9]+,[0-9]+" | head -n 1 |
    sed -nE 's/.*=([0-9]+),([0-9]+).*/\1 \2/p' || true
}

rect_line() {
  adb logcat -d -s PocketNT:I 2>/dev/null |
    grep -E "shell: window rect id=$1 " | tail -n 1 || true
}

parse_rect() {
  RX=0
  RY=0
  RW=0
  RH=0
  if [[ "$1" =~ x=([0-9]+)\ y=([0-9]+)\ w=([0-9]+)\ h=([0-9]+) ]]; then
    RX="${BASH_REMATCH[1]}"
    RY="${BASH_REMATCH[2]}"
    RW="${BASH_REMATCH[3]}"
    RH="${BASH_REMATCH[4]}"
  fi
}

window_state_line() {
  local id="$1" state="$2"
  adb logcat -d -s PocketNT:I 2>/dev/null |
    grep -E "shell: window state id=$id $state" | tail -n 1 || true
}

window_state_count() {
  local id="$1" state="$2"
  adb logcat -d -s PocketNT:I 2>/dev/null |
    grep -cE "shell: window state id=$id $state" || true
}

wait_for_window_state_after() {
  local id="$1" state="$2" baseline="$3" timeout="${4:-8}" line="" count=0
  for _ in $(seq 1 "$timeout"); do
    line="$(window_state_line "$id" "$state")"
    count="$(window_state_count "$id" "$state")"
    if [ -n "$line" ] && [ "$count" -gt "$baseline" ]; then
      printf '%s\n' "$line"
      return 0
    fi
    sleep 1
  done
  return 1
}

wait_for_window_rect_change() {
  local id="$1" before="$2" timeout="${3:-10}" line=""
  for _ in $(seq 1 "$timeout"); do
    line="$(rect_line "$id")"
    if [ -n "$line" ] && [ "$line" != "$before" ]; then
      printf '%s\n' "$line"
      return 0
    fi
    sleep 1
  done
  return 1
}

# Tap a window title-bar control and wait, with a bounded total timeout, for
# the requested state transition. Each attempt re-reads the current window
# rect so a stale geometry snapshot or a slow emulator frame cannot make the
# test fail on a single timing point. Result details stay in TAP_LAST_*.
tap_window_control_for_state() {
  local id="$1" state="$2" control="$3" d="$4" timeout="${5:-$UI_STATE_TIMEOUT}"
  local start now elapsed remaining rect rx ry rw rh tx ty baseline
  local wait_seconds attempt=0 last_rect="" last_tx=0 last_ty=0
  start=$SECONDS
  while :; do
    now=$SECONDS
    elapsed=$((now - start))
    remaining=$((timeout - elapsed))
    if [ "$attempt" -gt 0 ] && [ "$remaining" -le 0 ]; then
      break
    fi
    attempt=$((attempt + 1))
    rect="$(rect_line "$id")"
    parse_rect "$rect"
    rx=$RX; ry=$RY; rw=$RW; rh=$RH
    if [ "$rw" -le 0 ] || [ "$rh" -le 0 ]; then
      sleep 1
      continue
    fi
    case "$control" in
      max) tx=$((rx + rw - $(px_dp 46 "$d"))) ;;
      min) tx=$((rx + rw - $(px_dp 74 "$d"))) ;;
      close) tx=$((rx + rw - $(px_dp 18 "$d"))) ;;
      *) return 2 ;;
    esac
    ty=$((ry + $(px_dp 15 "$d")))
    last_rect="$rect"
    last_tx="$tx"
    last_ty="$ty"
    baseline="$(window_state_count "$id" "$state")"
    adb shell input tap "$tx" "$ty" >/dev/null 2>&1 || true
    wait_seconds=$((timeout - (SECONDS - start)))
    [ "$wait_seconds" -gt 8 ] && wait_seconds=8
    [ "$wait_seconds" -lt 1 ] && wait_seconds=1
    if wait_for_window_state_after "$id" "$state" "$baseline" "$wait_seconds" >/dev/null; then
      TAP_LAST_RECT="$rect"
      TAP_LAST_X="$tx"
      TAP_LAST_Y="$ty"
      return 0
    fi
    sleep 1
  done
  TAP_LAST_RECT="${last_rect:-$(rect_line "$id")}"
  TAP_LAST_X="$last_tx"
  TAP_LAST_Y="$last_ty"
  return 1
}

setup_launchlog_xy() {
  local rect="$1" d="$2" line bx by
  # v0.3.0-alpha Setup & Checks logs the real Launch Log button center as it
  # draws the first-run card; use those exact screen pixels.
  line="$(adb logcat -d -s PocketNT:I 2>/dev/null | grep -E 'shell: setup launchlog cx=[0-9]+ cy=[0-9]+' | tail -n 1 || true)"
  if [[ "$line" =~ cx=([0-9]+)\ cy=([0-9]+) ]]; then
    printf '%s %s\n' "${BASH_REMATCH[1]}" "${BASH_REMATCH[2]}"
    return 0
  fi
  # Fallback geometry for the left setup card bottom row (old grid layout).
  parse_rect "$rect"
  bx=$((RX + RW - $(px_dp 44 "$d")))
  by=$((RY + RH - $(px_dp 54 "$d")))
  printf '%s %s\n' "$bx" "$by"
}

smoke_png() {
  local label="$1" out="$2" check
  adb exec-out screencap -p > "$out" 2>/dev/null || true
  if [ ! -s "$out" ]; then
    ui_log "FAIL: $label: screenshot missing or empty: $out"
    return 1
  fi
  if ! check="$(./tests/ci-check.sh ui-screen "$out" 2>&1)"; then
    ui_log "FAIL: $label: $check"
    return 1
  fi
  if ! check="$(./tests/ci-check.sh ui-landscape "$out" 2>&1)"; then
    ui_log "FAIL: $label: $check"
    return 1
  fi
  ui_log "ok: $label: $check"
  return 0
}

run_shell_multitasking_smoke() {
  local label="shell multitasking smoke" d line rect rx ry rw rh x y w h cx cy mx my bx by pid oldx oldy oldw oldh
  ui_log "== Shell multitasking smoke: floating windows, Files, Setup, Programs, Terminal, Launch Log, Task View =="
  adb shell am force-stop com.pocketnt.lab >/dev/null 2>&1 || true
  for _ in $(seq 1 10); do
    [ -z "$(app_pid)" ] && break
    sleep 1
  done
  adb logcat -c >/dev/null 2>&1 || true
  adb shell am start -W -n com.pocketnt.lab/.PocketntActivity --es screen desktop >/dev/null 2>&1
  if ! line="$(wait_for_pocketnt_log 'shell: ready [0-9]+x[0-9]+ orientation=landscape' 20)"; then
    ui_log "FAIL: $label: missing shell ready line"
    dump_ui_diag "$label start"
    return 1
  fi
  ui_log "ok: $label start: $line"
  wait_for_pocketnt_log 'ui: ready games=' 20 >/dev/null
  sleep 1
  wait_for_pocketnt_log 'shell: layout rtl=[01] pointer_speed=[0-9]+ captured_mouse=[01] one_finger_draws=[01]' 15 >/dev/null || {
    ui_log "FAIL: $label: missing layout/prefs log"
    return 1
  }
  wait_for_pocketnt_log 'shell: desktop shortcut files cx=[0-9]+ cy=[0-9]+' 15 >/dev/null || {
    ui_log "FAIL: $label: missing desktop shortcut layout log"
    dump_ui_diag "$label shortcuts"
    return 1
  }
  sleep 1
  pid="$(app_pid)"
  d="$(density_px_per_dp)"
  ui_log "info: density px/dp=$d"

  # 1. Open Files window from the real desktop shortcut.
  read -r cx cy <<<"$(sc_xy files)"
  if [ -z "${cx:-}" ] || [ -z "${cy:-}" ]; then
    ui_log "FAIL: $label: missing files shortcut coordinates"
    return 1
  fi
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  if ! line="$(wait_for_pocketnt_log 'shell: window open id=files' 15)"; then
    ui_log "FAIL: $label: Files window did not open"
    dump_ui_diag "$label files open"
    return 1
  fi
  ui_log "ok: $label files window: $line"
  if ! line="$(wait_for_pocketnt_log 'shell: files c count=[0-9]+' 15)"; then
    ui_log "FAIL: $label: C: listing did not log a real entry count"
    return 1
  fi
  ui_log "ok: $label C: listing: $line"
  sleep 1
  if ! smoke_png "Files floating window" "$SHELL_FILES_PNG"; then return 1; fi

  # 2. Maximize and restore the Files window via its title bar buttons.
  rect="$(rect_line files)"
  parse_rect "$rect"
  rx=$RX; ry=$RY; rw=$RW; rh=$RH
  mx=$((rx + rw - $(px_dp 46 "$d")))
  my=$((ry + $(px_dp 15 "$d")))
  max_ok=0
  for attempt in 1 2 3; do
    adb shell input tap "$mx" "$my" >/dev/null 2>&1 || true
    if wait_for_pocketnt_log 'shell: window state id=files maximized' 4 >/dev/null; then
      max_ok=1
      break
    fi
    sleep 1
  done
  if [ "$max_ok" -ne 1 ]; then
    ui_log "FAIL: $label: maximize did not fire at $mx,$my"
    return 1
  fi
  sleep 1
  rect="$(rect_line files)"
  parse_rect "$rect"
  if [ "$RW" -le "$rw" ] || [ "$RH" -le "$rh" ]; then
    ui_log "FAIL: $label: maximize did not grow window ($rw x $rh -> $RW x $RH)"
    return 1
  fi
  ui_log "ok: $label maximize: ${rw}x${rh} -> ${RW}x${RH}"
  rx=$RX; ry=$RY; rw=$RW; rh=$RH
  mx=$((rx + rw - $(px_dp 46 "$d")))
  my=$((ry + $(px_dp 15 "$d")))
  adb shell input tap "$mx" "$my" >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: window state id=files restored' 10 >/dev/null; then
    ui_log "FAIL: $label: restore from maximize did not fire"
    return 1
  fi
  sleep 1
  ui_log "ok: $label restore from maximize"

  # 3. Drag the window by its title bar.
  rect="$(rect_line files)"
  parse_rect "$rect"
  rx=$RX; ry=$RY; rw=$RW; rh=$RH
  x=$((rx + rw / 2))
  y=$((ry + $(px_dp 15 "$d")))
  mx=$((x + $(px_dp 48 "$d")))
  my=$((y + $(px_dp 36 "$d")))
  adb shell input swipe "$x" "$y" "$mx" "$my" 500 >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: window moved id=files' 10 >/dev/null; then
    ui_log "FAIL: $label: title bar drag did not move the window"
    return 1
  fi
  sleep 1
  rect="$(rect_line files)"
  parse_rect "$rect"
  if [ "$RX" = "$rx" ] && [ "$RY" = "$ry" ]; then
    ui_log "FAIL: $label: window rect unchanged after drag ($RX,$RY)"
    return 1
  fi
  ui_log "ok: $label drag: ($rx,$ry) -> ($RX,$RY)"

  # 4. Resize the window from its bottom-right grip.
  rx=$RX; ry=$RY; rw=$RW; rh=$RH
  x=$((rx + rw - $(px_dp 30 "$d")))
  y=$((ry + rh - $(px_dp 30 "$d")))
  mx=$((x - $(px_dp 36 "$d")))
  my=$((y - $(px_dp 24 "$d")))
  adb shell input swipe "$x" "$y" "$mx" "$my" 500 >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: window resized id=files' 10 >/dev/null; then
    ui_log "FAIL: $label: resize grip drag did not resize the window"
    return 1
  fi
  sleep 1
  rect="$(rect_line files)"
  parse_rect "$rect"
  if [ "$RW" -ge "$rw" ] || [ "$RH" -ge "$rh" ]; then
    ui_log "FAIL: $label: resize did not shrink window ($rw x $rh -> $RW x $RH)"
    return 1
  fi
  ui_log "ok: $label resize: ${rw}x${rh} -> ${RW}x${RH}"

  # 5. Minimize via title bar and restore via the taskbar window icon.
  rx=$RX; ry=$RY; rw=$RW; rh=$RH
  mx=$((rx + rw - $(px_dp 74 "$d")))
  my=$((ry + $(px_dp 15 "$d")))
  adb shell input tap "$mx" "$my" >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: window state id=files minimized' 10 >/dev/null; then
    ui_log "FAIL: $label: minimize did not fire"
    return 1
  fi
  sleep 1
  read -r cx cy <<<"$(taskbar_xy files)"
  if [ -z "${cx:-}" ] || [ -z "${cy:-}" ]; then
    ui_log "FAIL: $label: files taskbar button coordinates missing"
    return 1
  fi
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: window focused id=files' 10 >/dev/null; then
    ui_log "FAIL: $label: taskbar restore did not focus Files"
    return 1
  fi
  sleep 1
  ui_log "ok: $label minimize + taskbar restore"

  # 6. Open Setup & Checks, Get Programs and Terminal as floating windows.
  read -r cx cy <<<"$(sc_xy setup)"
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: window open id=setup' 10 >/dev/null; then
    ui_log "FAIL: $label: Setup window did not open from desktop shortcut ($cx,$cy)"
    return 1
  fi
  sleep 1
  if ! smoke_png "Setup & Checks floating window" "$SHELL_SETUP_PNG"; then return 1; fi
  read -r cx cy <<<"$(sc_xy programs)"
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: window open id=programs' 10 >/dev/null; then
    ui_log "FAIL: $label: Get Programs window did not open from desktop shortcut ($cx,$cy)"
    return 1
  fi
  sleep 1
  if ! smoke_png "Get Programs floating window" "$SHELL_PROGRAMS_PNG"; then return 1; fi

  # 6b. Tap "Open site" in Get Programs: must open the floating in-app
  # WebView Browser inside com.pocketnt.lab, with zero external OS intent.
  if ! wait_for_pocketnt_log 'shell: programs open id=chrome cx=[0-9]+ cy=[0-9]+' 15 >/dev/null; then
    ui_log "FAIL: $label: Get Programs did not log Open site button coordinates"
    dump_ui_diag "$label programs open button"
    return 1
  fi
  read -r cx cy <<<"$(program_open_xy chrome)"
  if [ -z "${cx:-}" ] || [ -z "${cy:-}" ]; then
    ui_log "FAIL: $label: Get Programs Open site coordinates missing"
    return 1
  fi
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: browser open in_app=1 external_intent=0 url=https://' 15 >/dev/null; then
    ui_log "FAIL: $label: In-app Browser window did not open from Get Programs Open site"
    dump_ui_diag "$label browser open"
    return 1
  fi
  if ! wait_for_pocketnt_log 'shell: window open id=browser' 10 >/dev/null; then
    ui_log "FAIL: $label: Browser floating window was not registered"
    return 1
  fi
  if ! wait_for_pocketnt_log 'browser: load url=https://' 10 >/dev/null; then
    ui_log "FAIL: $label: In-app WebView did not start loading the official page"
    return 1
  fi
  wait_for_pocketnt_log 'browser: page finished url=' 8 >/dev/null
  sleep 1
  if ! verify_app_healthy "$label in-app browser" "$pid"; then
    dump_ui_diag "$label browser focus"
    return 1
  fi
  if ! adb shell dumpsys activity activities 2>/dev/null |
       grep -E 'ResumedActivity|topResumedActivity' |
       grep -q 'com.pocketnt.lab'; then
    ui_log "FAIL: $label: external activity took focus after Open site (OS redirect)"
    dump_ui_diag "$label browser external redirect"
    return 1
  fi
  if adb logcat -d 2>/dev/null | grep -E 'START u0 \{act=android.intent.action.VIEW' |
       grep -qE 'http'; then
    ui_log "FAIL: $label: external ACTION_VIEW intent was sent for an official page"
    return 1
  fi
  if ! adb logcat -d -s PocketNT:I 2>/dev/null |
       grep -q 'shell: browser open in_app=1 external_intent=0'; then
    ui_log "FAIL: $label: missing in-app browser zero-external-intent marker"
    return 1
  fi
  if ! smoke_png "In-app Browser floating window" "$SHELL_BROWSER_PNG"; then return 1; fi
  ui_log "ok: $label in-app Browser opened inside com.pocketnt.lab with zero external intent"

  # Maximize, restore, then close the Browser window through its title bar.
  # Each transition uses a bounded retry loop that re-reads the current rect
  # and waits for a new state log line. This absorbs slow WebView relayouts
  # and stale geometry snapshots on busy emulators.
  sleep 1
  browser_rect_before="$(rect_line browser)"
  if ! tap_window_control_for_state browser maximized max "$d"; then
    ui_log "FAIL: $label: Browser maximize did not fire at $TAP_LAST_X,$TAP_LAST_Y"
    ui_log "info: $label: last Browser rect='$TAP_LAST_RECT'"
    dump_ui_diag "$label browser maximize"
    return 1
  fi
  if ! wait_for_window_rect_change browser "$browser_rect_before" 10 >/dev/null; then
    ui_log "FAIL: $label: Browser maximized rect did not update"
    ui_log "info: $label: last Browser rect='$(rect_line browser)'"
    dump_ui_diag "$label browser maximize rect"
    return 1
  fi
  # WebView overlay can still be settling after maximize on slower/16 KB
  # emulators; wait for it, then retry the restore tap with a bounded budget,
  # detecting success by a real geometry change (not a logcat marker that can
  # be evicted from a small buffer).
  sleep 3
  browser_max_rect="$(rect_line browser)"
  parse_rect "$browser_max_rect"
  browser_max_w=$RW
  browser_max_h=$RH
  restore_ok=0
  for restore_attempt in 1 2 3 4 5 6; do
    rect="$(rect_line browser)"
    parse_rect "$rect"
    rx=$RX; ry=$RY; rw=$RW; rh=$RH
    if [ "$rw" -le 0 ] || [ "$rh" -le 0 ]; then
      sleep 1
      continue
    fi
    nudge_dp=$(( (restore_attempt - 1) * 6 ))
    mx=$((rx + rw - $(px_dp 46 "$d") - $(px_dp "$nudge_dp" "$d")))
    my=$((ry + $(px_dp 15 "$d")))
    ui_log "info: $label browser restore attempt=$restore_attempt d=$d rect=($rx,$ry,${rw}x${rh}) tap=${mx},${my}"
    if ! adb shell input tap "$mx" "$my" >/dev/null 2>&1; then
        ui_log "warn: $label restore tap failed attempt=$restore_attempt xy=${mx},${my}"
    fi
    for _ in $(seq 1 8); do
      cur="$(rect_line browser)"
      parse_rect "$cur"
      if { [ "$RW" -gt 0 ] && { [ "$RW" -ne "$browser_max_w" ] || [ "$RH" -ne "$browser_max_h" ]; }; } || adb logcat -d -s PocketNT:I 2>/dev/null | grep -qE "window state id=browser (restored|normal)"; then
        restore_ok=1
        break 2
      fi
      sleep 1
    done
    sleep 2
  done
  if [ "$restore_ok" -ne 1 ]; then
    ui_log "FAIL: $label: Browser restore from maximize did not fire"
    ui_log "info: $label: last Browser rect='$(rect_line browser)' tap=${mx:-0},${my:-0}"
    dump_ui_diag "$label browser restore"
    return 1
  fi
  sleep 2
  if ! tap_window_control_for_state browser closed close "$d" 20; then
    ui_log "FAIL: $label: Browser close button did not close the window"
    ui_log "info: $label: last Browser rect='$TAP_LAST_RECT' tap=$TAP_LAST_X,$TAP_LAST_Y"
    dump_ui_diag "$label browser close"
    return 1
  fi
  if ! verify_app_healthy "$label after browser close" "$pid"; then
    dump_ui_diag "$label browser close"
    return 1
  fi
  sleep 1
  read -r cx cy <<<"$(sc_xy terminal)"
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: window open id=terminal' 10 >/dev/null; then
    ui_log "FAIL: $label: Terminal window did not open from desktop shortcut ($cx,$cy)"
    return 1
  fi
  sleep 1
  if ! smoke_png "Terminal floating window" "$SHELL_TERMINAL_PNG"; then return 1; fi

  # 7. Focus Setup via taskbar, tap its Launch Log button; capture multi-window desktop.
  read -r cx cy <<<"$(taskbar_xy setup)"
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: window focused id=setup' 10 >/dev/null; then
    ui_log "FAIL: $label: taskbar focus Setup failed"
    return 1
  fi
  sleep 1
  rect="$(rect_line setup)"
  read -r bx by <<<"$(setup_launchlog_xy "$rect" "$d")"
  adb shell input tap "$bx" "$by" >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: window open id=launchlog' 10 >/dev/null; then
    ui_log "FAIL: $label: Launch Log window did not open from Setup button ($bx,$by)"
    return 1
  fi
  sleep 1
  if ! smoke_png "Launch Log floating window" "$SHELL_LAUNCHLOG_PNG"; then return 1; fi
  if ! smoke_png "Floating windows desktop" "$SHELL_WINDOWS_PNG"; then return 1; fi

  # 8. Task View lists open windows and switches focus.
  read -r cx cy <<<"$(taskview_xy)"
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: screen=home' 10 >/dev/null; then
    ui_log "FAIL: $label: Task View did not open"
    return 1
  fi
  sleep 1
  if ! smoke_png "Task View" "$SHELL_TASKVIEW_PNG"; then return 1; fi

  # 9. Fresh desktop launch with File Search window; check real indexing log.
  adb shell am force-stop com.pocketnt.lab >/dev/null 2>&1 || true
  for _ in $(seq 1 10); do
    [ -z "$(app_pid)" ] && break
    sleep 1
  done
  adb logcat -c >/dev/null 2>&1 || true
  adb shell am start -W -n com.pocketnt.lab/.PocketntActivity --es screen desktop --es window search >/dev/null 2>&1
  if ! wait_for_pocketnt_log 'shell: ready [0-9]+x[0-9]+ orientation=landscape' 20 >/dev/null; then
    ui_log "FAIL: $label: File Search launch missing shell ready line"
    return 1
  fi
  if ! wait_for_pocketnt_log 'shell: window open id=search' 15 >/dev/null; then
    ui_log "FAIL: $label: File Search window did not open"
    return 1
  fi
  if ! wait_for_pocketnt_log 'shell: search index count=[0-9]+ c=[0-9]+ d=[0-9]+' 25 >/dev/null; then
    ui_log "FAIL: $label: File Search index did not finish"
    return 1
  fi
  pid="$(app_pid)"
  sleep 1
  if ! smoke_png "File Search floating window" "$SHELL_SEARCH_PNG"; then return 1; fi
  adb shell input keyevent 4 >/dev/null 2>&1 || true
  sleep 1

  # 10. Rounded Start menu with scrollable Apps A-Z.
  read -r cx cy <<<"$(start_xy)"
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  sleep 1
  if ! smoke_png "Start menu All Apps" "$SHELL_STARTMENU_PNG"; then return 1; fi
  adb shell input keyevent 4 >/dev/null 2>&1 || true
  sleep 1

  # 11. Trackpad Mouse Mode overlay: pointer speed, captured delta, one-finger toggle.
  read -r cx cy <<<"$(menu_xy)"
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: quickmenu trackpad cx=[0-9]+ cy=[0-9]+' 10 >/dev/null; then
    ui_log "FAIL: $label: Quick Actions menu did not log trackpad row"
    return 1
  fi
  read -r cx cy <<<"$(quickmenu_trackpad_xy)"
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: trackpad_mode=on' 10 >/dev/null; then
    ui_log "FAIL: $label: Trackpad Mouse Mode did not enable"
    return 1
  fi
  if ! wait_for_pocketnt_log 'shell: trackpad overlay speed=[0-9]+,[0-9]+ captured=[0-9]+,[0-9]+ onefinger=[0-9]+,[0-9]+' 10 >/dev/null; then
    ui_log "FAIL: $label: Trackpad overlay controls did not render"
    return 1
  fi
  read -r cx cy <<<"$(trackpad_ctl_xy captured)"
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: captured_mouse=1' 10 >/dev/null; then
    ui_log "FAIL: $label: Captured delta toggle did not turn on"
    return 1
  fi
  read -r cx cy <<<"$(trackpad_ctl_xy onefinger)"
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  if ! wait_for_pocketnt_log 'shell: one_finger_draws=0' 10 >/dev/null; then
    ui_log "FAIL: $label: One finger draws toggle did not turn off"
    return 1
  fi
  sleep 1
  if ! smoke_png "Trackpad Mouse Mode overlay" "$SHELL_TRACKPAD_PNG"; then return 1; fi
  # Restore defaults (captured off, one finger draws on, trackpad off).
  read -r cx cy <<<"$(trackpad_ctl_xy captured)"
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  wait_for_pocketnt_log 'shell: captured_mouse=0' 10 >/dev/null
  read -r cx cy <<<"$(trackpad_ctl_xy onefinger)"
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  wait_for_pocketnt_log 'shell: one_finger_draws=1' 10 >/dev/null
  # Quick Actions stays open after toggling Trackpad; tap the row again to turn it off.
  read -r cx cy <<<"$(quickmenu_trackpad_xy)"
  adb shell input tap "$cx" "$cy" >/dev/null 2>&1 || true
  wait_for_pocketnt_log 'shell: trackpad_mode=off' 10 >/dev/null
  sleep 1

  if ! verify_app_healthy "$label after screenshots" "$pid"; then
    dump_ui_diag "$label end"
    return 1
  fi
  ui_log "ok: shell multitasking smoke passed (Files, drag, resize, maximize, minimize, taskbar restore, Setup, Programs, in-app Browser, Terminal, Launch Log, Task View, File Search, Start menu, Trackpad overlay)"
  return 0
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

wait_for_android_services() {
  local timeout="${1:-120}"
  for _ in $(seq 1 "$timeout"); do
    if [ "$(adb shell getprop sys.boot_completed 2>/dev/null | tr -d '\r' | tail -n 1 || true)" = "1" ] &&
       adb shell service check activity 2>/dev/null | grep -q 'Service activity: found' &&
       adb shell service check package 2>/dev/null | grep -q 'Service package: found'; then
      return 0
    fi
    sleep 1
  done
  return 1
}

system_server_pid() {
  adb shell pidof system_server 2>/dev/null | tr -d '\r' | awk '{print $1}' || true
}

system_restart_detected() {
  local before="${1:-}" now crash
  now="$(system_server_pid)"
  if [ -n "$before" ] && [ -n "$now" ] && [ "$before" != "$now" ]; then
    return 0
  fi
  crash="$(adb logcat -d -b crash -t 200 2>/dev/null || true)"
  if grep -qE 'FATAL EXCEPTION IN SYSTEM PROCESS' <<<"$crash"; then
    return 0
  fi
  return 1
}

recover_after_system_restart() {
  local label="$1"
  ui_log "info: $label: waiting for Android services after system process restart"
  if ! wait_for_android_services 180; then
    ui_log "FAIL: $label: Android services not ready after system process restart"
    return 1
  fi
  for _ in $(seq 1 30); do
    adb shell pm path com.pocketnt.lab >/dev/null 2>&1 && break
    sleep 2
  done
  adb shell svc power stayon true >/dev/null 2>&1 || true
  adb shell wm dismiss-keyguard >/dev/null 2>&1 || true
  adb shell settings put global hide_error_dialogs 1 >/dev/null 2>&1 || true
  sleep 2
  adb logcat -c >/dev/null 2>&1 || true
  return 0
}

run_with_restart_retry() {
  local label="$1"
  shift
  local ss_before="" rc=0 attempt
  for attempt in 1 2; do
    ss_before="$(system_server_pid)"
    rc=0
    "$@" || rc=$?
    if [ "$rc" -eq 0 ]; then
      return 0
    fi
    if [ "$attempt" -lt 2 ] && system_restart_detected "$ss_before"; then
      ui_log "info: $label: emulator system process restarted; retrying this step once"
      if recover_after_system_restart "$label"; then
        continue
      fi
    fi
    return 1
  done
  return 1
}

apply_16k_lmkd_workaround() {
  local page="" value=""
  if [ "$MODE" != "shim-yes" ]; then
    return 0
  fi
  page="$(adb shell getconf PAGESIZE 2>/dev/null | tr -d '\r' | tail -n 1 || true)"
  if [ "$page" != "16384" ]; then
    return 0
  fi
  adb root >/dev/null 2>&1 || true
  adb wait-for-device >/dev/null 2>&1 || true
  if ! wait_for_android_services 180; then
    echo "WARN: Android services not ready after adb root" >&2
    return 0
  fi
  adb shell setprop persist.device_config.lmkd_native.pressure_after_kill_min_score 201 >/dev/null 2>&1 || true
  adb shell setprop lmkd.reinit 1 >/dev/null 2>&1 || true
  value="$(adb shell getprop persist.device_config.lmkd_native.pressure_after_kill_min_score 2>/dev/null | tr -d '\r' | tail -n 1 || true)"
  if [ "$value" = "201" ]; then
    echo "16K emulator: lmkd pressure_after_kill_min_score=201 workaround active"
  else
    echo "WARN: 16K emulator lmkd workaround not active (value='$value')" >&2
  fi
  return 0
}

if ! wait_for_android_services 180; then
  echo "FAIL: Android activity/package services not ready after boot" >&2
  capture_artifacts
  exit 1
fi
apply_16k_lmkd_workaround
ss_pid="$(adb shell pidof system_server 2>/dev/null | tr -d '\r' | awk '{print $1}' || true)"
install_rc=0
adb install -r "$APK" || install_rc=$?
if [ "$install_rc" -ne 0 ]; then
  echo "adb install failed (rc=$install_rc); waiting for Android services and retrying"
  wait_for_android_services 180
  adb install -r "$APK"
fi
adb shell svc power stayon true || true
adb shell input keyevent 224 || true
adb shell wm dismiss-keyguard || true
adb shell input keyevent 82 || true
adb shell settings put global hide_error_dialogs 1 || true
adb shell settings put secure immersive_mode_confirmations confirmed || true
adb logcat -c || true
adb logcat -G 32M >/dev/null 2>&1 || true
wait_for_android_services 120
start_rc=0
adb shell am start -W -n com.pocketnt.lab/.PocketntActivity --es mode smoke || start_rc=$?
if [ "$start_rc" -ne 0 ]; then
  echo "am start failed (rc=$start_rc); waiting for Android services and retrying"
  wait_for_android_services 180
  adb shell am start -W -n com.pocketnt.lab/.PocketntActivity --es mode smoke
fi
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
    adb shell am start -n com.pocketnt.lab/.PocketntActivity --es mode smoke > /dev/null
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
    adb shell am start -n com.pocketnt.lab/.PocketntActivity --es mode smoke > /dev/null
  elif [ -n "$pid" ]; then
    echo "app not focused during alive check; bringing it back (attempt $attempt)"
    adb shell am start -n com.pocketnt.lab/.PocketntActivity --es mode smoke > /dev/null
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
    wait_for_android_services 180
    for i in $(seq 1 30); do
      adb shell pm path com.pocketnt.lab > /dev/null 2>&1 && break
      sleep 2
    done
    adb shell svc power stayon true || true
    adb shell wm dismiss-keyguard || true
    adb logcat -c || true
    adb shell am start -W -n com.pocketnt.lab/.PocketntActivity --es mode smoke
    surface_line=""
    for i in $(seq 1 30); do
      surface_line="$(adb logcat -d -s PocketNT:I | grep -E 'surface: (PASS|FAIL)' | tail -n 1 || true)"
      case "$surface_line" in
        *"surface: PASS"*|*"surface: FAIL"*) break ;;
      esac
      sleep 1
    done
    if [ -z "$surface_line" ]; then
      wait_for_android_services 180
      adb logcat -c || true
      adb shell am start -W -n com.pocketnt.lab/.PocketntActivity --es mode smoke
      for i in $(seq 1 30); do
        surface_line="$(adb logcat -d -s PocketNT:I | grep -E 'surface: (PASS|FAIL)' | tail -n 1 || true)"
        case "$surface_line" in
          *"surface: PASS"*|*"surface: FAIL"*) break ;;
        esac
        sleep 1
      done
    fi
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

ui_rc=0
if run_with_restart_retry "UI navigation smoke" run_ui_nav_smoke; then
  ui_nav_result="PASS"
else
  ui_nav_result="FAIL"
  ui_rc=1
fi
if run_with_restart_retry "--es screen ui" run_ui_intent_screen ui 0 "$UI_PNG"; then ui_ui_result="PASS"; else ui_ui_result="FAIL"; ui_rc=1; fi
if run_with_restart_retry "--es screen home" run_ui_intent_screen home 0 "$UI_HOME_PNG"; then ui_home_result="PASS"; else ui_home_result="FAIL"; ui_rc=1; fi
if run_with_restart_retry "--es screen setup" run_ui_intent_screen setup 1 "$UI_SETUP_PNG"; then ui_setup_result="PASS"; else ui_setup_result="FAIL"; ui_rc=1; fi
if run_with_restart_retry "--es screen desktop" run_ui_intent_screen desktop 2 "$UI_DESKTOP_PNG"; then ui_desktop_result="PASS"; else ui_desktop_result="FAIL"; ui_rc=1; fi
if run_with_restart_retry "--es screen splash" run_shell_intent_screen splash splash "$UI_SPLASH_PNG"; then ui_splash_result="PASS"; else ui_splash_result="FAIL"; ui_rc=1; fi
if run_with_restart_retry "--es screen start" run_shell_intent_screen start start "$UI_START_PNG"; then ui_start_result="PASS"; else ui_start_result="FAIL"; ui_rc=1; fi
if run_with_restart_retry "--es screen guide" run_shell_intent_screen guide guide "$UI_GUIDE_PNG"; then ui_guide_result="PASS"; else ui_guide_result="FAIL"; ui_rc=1; fi
if run_with_restart_retry "shell multitasking smoke" run_shell_multitasking_smoke; then shell_multi_result="PASS"; else shell_multi_result="FAIL"; ui_rc=1; fi
if grep -q 'VK_ERROR_NATIVE_WINDOW_IN_USE_KHR' "$UI_LOG"; then
  ui_log "FAIL: ui-smoke.log contains VK_ERROR_NATIVE_WINDOW_IN_USE_KHR"
  exit 1
fi
if [ "$ui_rc" -ne 0 ]; then
  exit 1
fi
