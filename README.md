# PocketNT Lab

PocketNT Lab is an Android NDK app and CI lab for a PC-game runtime on Android.
It reports the host page size, probes the active Vulkan driver at runtime, draws
a real Vulkan triangle on screen through a `VK_KHR_android_surface` swapchain,
runs an offscreen Vulkan triangle in the device probe, emits a machine-readable
JSON device report, and tests driver selection and fallback paths.

Milestone 1 and Milestone 2 are implemented. The `v0.3.1-alpha` Java shell adds
real Android functionality (one-tap 3-part Wine + Box64 runtime downloader in
Setup & Checks with pinned public HTTPS URLs, SHA-256 verification before move,
and automatic atomic `m3_bootstrap` staging; floating multitasking windows
including fast File Search, real `C:`/SAF `D:` Files with Android "Open with"
for non-executables, manual SAF bundle import fallback, 27-program grouped Get
Programs catalog with HTTPS downloader and SHA-256 verify, pinned shortcuts,
own-window tasks, live
gamepad/trackpad/audio/network probes with active/VPN DNS reporting, trackpad
pointer speed/captured-mouse delta/one-finger-draws controls, self-healing
shader/runtime cache, RTL mirroring, and a gated M3 launch runner with Launch
Log). PocketNT is tracked only as advisory feature-parity reference at `v0.6.3`
(`687ea46f9ea19364b6173c3369731743614fa21f`); no upstream code is copied. The PC-game runtime layers
(Milestones 3 to 5) are not integrated yet; Milestone 4 has standalone,
host-tested helper modules (BC1-BC7 software decode, GPU/compat metadata) and
Milestone 5 has a host-tested input/gesture normalization layer. Milestone 3
pivots to Wine (ARM64EC + new WoW64) with Windows PE translator DLLs. It is blocked: no Wine ARM64EC
build and no PE translator DLL are in this repo yet. The old standalone
Bionic `Bin/FEX` spike (commit `287b5b89`) is Superseded: Bin/FEX needs
`FEXServer` plus a Linux x86_64 rootfs, cannot host Windows `.exe` files or
DXVK PE DLLs, and upstream FEX issue #3496 supports only 4 KB host pages
(153 hardcoded 4096 sites in 43 files). A runtime CPU feature gate is in
place; it is independent of the translator and does not make Milestone 3
complete. See
[docs/STATUS.md](docs/STATUS.md#milestone-3-architecture-contract-wine-arm64ec--new-wow64).

## Milestone status

| Milestone | Scope | Status |
| --- | --- | --- |
| 1 | Vulkan capability prober, CPU/page-size check, offscreen Vulkan triangle, host and emulator CI | Done. CI green on `main` (live status: GitHub Actions). |
| 2 | Universal Vulkan ICD loader: runtime GPU-family detection, Adreno Turnip ZIP through adrenotools, system Vulkan default for Mali/Xclipse/PowerVR/unknown, PanVK opt-in, 16 KB ELF check, shared-storage block, fallback reasons, negative tests, on-screen `VK_KHR_android_surface` triangle, JSON device report | Done. `verify`, `android`, `emulator`, `emulator-16k` are green on `main` (live status: GitHub Actions); on-screen triangle passed on both emulator images. |
| 3 | CPU and runtime boundary: Wine (ARM64EC + new WoW64), Windows PE translator DLLs, arm64-v8a and 16 KB check, CPU feature gate, x86_64 Windows `.exe` test | Blocked. Standalone Bionic `Bin/FEX` spike (commit `287b5b89`) is Superseded. No Wine ARM64EC build or PE translator DLL yet. Runtime CPU gate, gated app-private `.wcp`/Box64-DLL/reg staging module, non-executing M3 launch contract (`m3_launch_check`), launch session wiring (`launch_session_check`, compiled/wired, pending real phone), and the `wine-preloader` 16 KB rebuild in `m3-bionic-bundle.yml` (plus bootstrap replacement/bypass) are added. No on-device run. No stubs. |
| 4 | DXVK Windows PE DLLs (`d3d11.dll`, `dxgi.dll`), BCn fallback, GPL and shader cache gating, RAM/VRAM cap, D3D11 triangle | Partial (helpers only). Standalone host-tested helpers: software BC1-BC7 block/image decode, GPU/compat metadata (adapter, vendor, driver, VRAM tier, fallback and 256-color/D3D8/D3D9 flags) wired to BCn and memory budget, RAM/VRAM budget cap heuristic, persistent shader cache path/hash helper. Launch session wiring prepares DXVK/VKD3D DLL overrides, GPU/driver-keyed shader-cache env, software BCn flag, and budget caps when DLLs exist; no DXVK/D3D11 renderer integration yet. |
| 5 | Oboe audio, controller/touch input | Partial (helpers + launch wiring only). No Oboe/SDL3 audio linked (`integration=0`). Compact host-tested input layer normalizes Android/SDL3 gamepad buttons/axes plus trackpad mouse mode (tap click, long-press right-click, 1-finger scroll, 2-finger zoom). Audio probe/stub reports AAudio/OpenSL ES/SDL3 presence with 48000 Hz / 192-frame (4 ms) config, underrun tracking, and clean init/teardown. Loopback TCP/UDP probe adds two queued UDP sends, ephemeral port reporting, localhost DNS, and IPv4/IPv6 dual-stack state. Launch session wiring feeds audio, network, and input into the gated M3 launch flow; pending real ARM64 phone verification. |

GitHub Actions shows the live CI status for the latest `main` commit.
`config/upstreams.json` is the live source of truth for upstream pins; the
pin table below is a snapshot.

Details: [docs/STATUS.md](docs/STATUS.md)

## App UI screens (model/UI ready)

**Desktop visual shell (v0.3.1-alpha, native Android Java Views/Canvas):**
`PocketShellView.java`, `ShellDialog.java`, `PocketntActivity.java`,
`ShellFiles.java`, `BrowserOverlay.java`, `BrowserDownloader.java`,
`ProgramDownloader.java`, and `RuntimeDownloader.java` render the normal non-smoke
app launch as a fullscreen landscape shell. A deep navy load splash with an
original pocketnt-lab emblem fades into a desktop with a procedural
purple/indigo + magenta/orange wallpaper (no image blobs, no Microsoft or
Windows art, no copied PocketNT GPL-3.0 code). Shortcut grid
(Files, Terminal / Shell, Setup & Checks, Get Programs, File Search, Settings,
Trash plus user-pinned apps) uses a sleeker, smaller icon scale with crisp
labels, shortcut-arrow badges, and a long-press context menu. The 48dp taskbar
has original 4-tile rounded Start, Task View, Menu (Quick Actions: Trackpad
Mouse Mode with pointer speed, captured delta and one-finger-draws controls,
100-350% Display Scaling, Setup & Updates, Performance HUD, Exit), tray icons,
window buttons, and a live stacked clock and date. The rounded dark Start menu
has a working live search filter, Pinned grid, Recently added list, a scrollable
2-column Apps A-Z list (built-in tools, all 27 catalog programs and C: apps),
instant refresh after installs/pins, and footer avatar/Power. On RTL locales
the taskbar, Start menu and menus mirror automatically. Floating windows include
File Search: it indexes real app-private C: and persisted SAF D:, offers live
filter, sortable Name/Path/Size/Date Modified columns, an objects counter, and
tap-to-open (launch gated .exe/.msi or Android "Open with" chooser for other
files). Get Programs is a rounded grouped catalog (Basics, Everyday Tools, Gaming,
Dev & Coding, Media & Creative, Productivity; 27 official programs, official
HTTPS pages, no bundled binaries, 7-Zip SHA-256 pinned). Setup & Checks adds a
single "Download & Set Up Runtime" strip above its 3-column checks grid for the
one-tap M3 runtime downloader.

`v0.3.1-alpha` live wiring (verified on a local x86_64 Android 35 emulator;
real-phone behavior still unverified):
- **v0.3.1-alpha bug fixes:** (1) `m3_bootstrap` now validates ARM64EC hybrid
  PE DLLs properly: COFF machine `0x8664` plus a valid PE32+ Load Config
  `CHPEMetadataPointer` (CHPE metadata version 1..3) is accepted, matching
  the real published `box64ec.dll` layout (machine `0x8664`, `.hexpthk` +
  `.a64xrm`, Load Config at RVA `0x4d4d50`, CHPE metadata RVA `0x4d2830`),
  while plain x64 DLLs without CHPE metadata are still rejected. The runtime
  files did not need a republish. (2) Get Programs "Open site" now opens a
  real floating in-app WebView **Browser** window inside the Desktop shell
  (`BrowserOverlay.java`) with Back/Fwd/Reload, URL bar, drag/resize/min/max/
  close; a `DownloadListener` saves `.exe`/`.msi`/`.zip` files into
  app-private `downloads/` via `BrowserDownloader.java` with live progress %,
  Cancel, and one "Install / Launch" button that enters the gated M3 launch
  flow, with zero external OS browser or download-manager redirects.
- **Floating multitasking windows:** Files, Setup & Checks, Get Programs,
  Browser, Terminal / Console, and Launch Log open as real draggable, resizable,
  minimizable, maximizable, closable Canvas windows inside the Desktop;
  taskbar window buttons restore/minimize them, Task View shows open windows,
  and Alt+Tab cycles the in-app window stack. Window layout re-places safely
  when the surface size changes.
- **Files (`C:` & `D:`):** real app-private `drive_c/` listing with seeded
  README/notes/Games and real SAF tree browsing on `D:` using persisted
  `takePersistableUriPermission` (no broad storage permissions). Tapping an
  `.exe`/`.msi` starts the gated M3 launch flow or opens Setup with the honest
  "Install M3 bundle" prompt.
- **SAF hooks:** live `ACTION_OPEN_DOCUMENT_TREE` picker for `D:`, live SAF
  `.wcp`/`.exe` importer copying into app-private storage with progress/status
  and real `libpocketnt_m3_bootstrap.so` extraction (x86_64 reports the honest
  skipped result), real `ShortcutManager.requestPinShortcut` pinned shortcuts,
  and real `FLAG_ACTIVITY_NEW_DOCUMENT | FLAG_ACTIVITY_MULTIPLE_TASK`
  "Window of its own" document tasks.
- **One-tap M3 runtime downloader (v0.3.0-alpha):** Setup & Checks has a single
  "Download & Set Up Runtime" button. `RuntimeDownloader.java` loads
  `assets/config/runtime-manifest.json` (3 required parts, 4 pinned files:
  upstream `proton-11.0-3-arm64ec.wcp` plus public release tag `m3-runtime-v1`
  assets `box64ec.dll`, `wowbox64.dll`, `wine-preloader-16k`). Each file
  downloads over public HTTPS to app-private `m3-bundle/<name>.part` with live
  per-file progress %, Cancel and Retry; exact byte size and SHA-256 are
  checked BEFORE moving the file to its final name. The downloader then writes
  the strict `m3-box64-wow64.reg` (`box64ec.dll`/`wowbox64.dll`) and
  automatically runs `libpocketnt_m3_bootstrap.so` (atomic `runtime/` +
  `prefix/` swap with rollback; replaces the preloader with `wine-preloader-16k`
  on 16 KB hosts; x86_64 emulator honestly reports the CPU gate skipped).
  Manual SAF `.wcp` import remains as the offline fallback. No runtime binary
  is bundled in the APK; optional FEX-2612.1 (4 KB only), DXVK v3.2.1,
  VKD3D-Proton v3.2 and SDL3 release-3.4.22 are tracked honestly as
  `tracked_not_downloaded`.
- **Get Programs:** background HTTPS downloader with redirect handling, live
  progress %, cancel, and SHA-256 + byte-size verification before saving into
  app-private `downloads/`; "Open site" opens the in-app Browser window
  (never Android's external browser). The pinned 7-Zip 25.01 x64 installer
  (`7z2501-x64.exe`, 1,643,509 B, SHA-256
  `78afa2a1c773caf3cf7edf62f857d2a8a5da55fb0fff5da416074c0d28b2b55f`) was
  downloaded and verified end to end on the emulator and shows "Ready to run"
  with a Launch button; no installer is bundled in the APK.
- **M3 launch runner and Launch Log:** Desktop/Files/Get Programs Launch actions
  call the native gated session launch contract (app-private paths, strict
  Wow64 registry, named-pipe flags). Missing bundle/runtime fails cleanly,
  opens Setup with a one-tap Import Bundle (.wcp), and never fakes Windows
  stdout. When a real ARM64 bundle runs, process stdout/stderr and exit code
  stream into the Launch Log / Terminal windows.
- **Input and diagnostics:** Android `MotionEvent`/`KeyEvent` gamepad events
  feed the native normalization layer with a live Controller Tester in Setup;
  Trackpad Mouse Mode draws a real movable pointer with tap=click, long-press
  right-click, 1-finger scroll, and 2-finger zoom; Setup shows live audio
  (AAudio/OpenSL ES/SDL3 detection) and TCP/UDP loopback probe results.
- **Compatibility:** `sensorLandscape`, immersive sticky fullscreen with
  cutout/inset padding, no top HOME/SETUP/DESKTOP tab bar in Desktop mode,
  system anti-aliased fonts, and the Performance HUD OFF by default.
  `--es mode smoke` keeps the native Vulkan triangle path untouched, and
  `--es screen home|setup|desktop|splash|start|ui` still works.

The earlier C++ single-UID screens in `src/app-ui/` (`libpocketnt_ui.so`) remain
the data/check backend and fallback: 
**Home / Game Library**, **Setup & Updates**, and a minimal **Windows
11-style desktop shell** (centered taskbar, Start menu, shortcuts, dark/light
theme, app-private `C:\` File Explorer, live Performance HUD, and diagnostic
bundle export). A normal launch opens **Home** by default; CI smoke mode
`--es mode smoke` keeps the Vulkan triangle + JSON report, and
`am start -n com.pocketnt.lab/.PocketntActivity --es screen ui` (`home`,
`setup`, `desktop` also accepted) opens a specific screen for screenshots.
Setup shows live checks (page size, GPU/Vulkan, storage, M3 bundle
present/missing) with re-check and M3 bootstrap trigger when the bundle exists.
The launcher also has a curated official-URL "Get programs" manifest with a
SHA-256-verified user-initiated download state machine (no bundled binaries),
SAF folder picker mapped to `D:`, "Window of its own" task-card request, "Add
to Home screen" pinned shortcut request, 100-350% display scaling clamp, dark
menu bar/transparent window flags, and CJK font-fallback metadata. Settings,
safe-mode state, backups, and diagnostics stay in app-private storage; shared
storage is never read or executed.

No `.exe` has run on an ARM64 phone yet: Milestone 3 stays Blocked. The Setup
screen's M3 launch action now runs the launch session wiring (`src/m5/
launch_session.*`, compiled/wired, pending real ARM64 phone test): it requires
the app-private bundle/runtime/prefix and shows a clear Setup prompt when they
are missing. It prepares DXVK/VKD3D DLL overrides when the DLLs exist, a
GPU/driver-keyed shader-cache directory, RAM/VRAM budget caps, a clean audio
stub init/teardown, loopback/DNS network state, and gamepad/trackpad input.
An app-private `.exe` target can be passed with the `exe` string intent extra;
real spawn happens only on ARM64 with a passing CPU gate and writes child
output to `<data>/m3/run/last-launch.log` (stdout is never faked). Rollback and
translator/driver/resolution/FPS/upscaling choices remain profile/UI data
until M3/M4/M5; the M3 bootstrap trigger stages an app-private bundle if
present. Tag-triggered `.github/workflows/release.yml` builds and attaches the
arm64-v8a pre-release APK with SHA-256 checksums; the manifest declares
`INTERNET` and `ACCESS_NETWORK_STATE` for live network status and future
online multiplayer. See [docs/ROADMAP.md](docs/ROADMAP.md)
for the live vs. waiting-on-M3/M4/M5 breakdown, Safe Mode, SHA-256 packs,
backups, thermal guard, controller layouts, and the safe-PR watcher rule.

## Pinned upstream versions

| Component | Pin | Use in this repo | Status |
| --- | --- | --- | --- |
| libadrenotools | `8fae8ce254dfc1344527e05301e43f37dea2df80` | Turnip loader for `arm64-v8a` (CMake FetchContent) | Used by Milestone 2. Matches upstream HEAD on 2027-01-01. |
| liblinkernsbypass | `aa3975893d83ef1bc84c321ec60c65fbf1287887` | Linker namespace hooks (submodule of libadrenotools) | Used by Milestone 2. Matches upstream HEAD on 2027-01-01. |
| Box64 v0.4.6 PE DLLs + `wine-preloader-16k` | public release `m3-runtime-v1` (`.github/workflows/m3-runtime-release.yml`, Box64 commit `585183f5d39a8d19a62ca65f8f7ac8d5acda6703`, preloader source GameNative/proton-wine `ad1a826e`) | One-tap M3 runtime downloader (`config/runtime-manifest.json`) | Pinned by exact size + SHA-256 in the manifest and published on the non-expiring public runtime release tag. Not bundled in the APK. No DLL/WCP is committed. |
| FEX-Emu | `FEX-2612.1` (`89de358992ff7d14a789010f320d067866d9697d`) | Standalone Bionic `Bin/FEX` spike | Superseded for Milestone 3 (spike commit `287b5b89`). Not integrated. |
| Wine (ARM64EC + new WoW64) | GameNative `proton-wine` `proton-11.0-3-20261229` (`ad1a826e2c9932c0a4478450ffecf8ba79245e52`) | Planned Milestone 3 runtime | Audited candidate, not integrated. Milestone 3 is Blocked. |
| DXVK | `v3.2.1` (target v3.2+; SHA not yet pinned) | Planned D3D11/DXGI PE DLLs | Planned for Milestone 4. Not integrated. Re-check the pin against the Milestone 3 ABI. |

`config/upstreams.json` is the live source of truth for all pins. DXVK tracks
`v3.2.1` (target v3.2+; SHA not yet pinned). Re-check the pin at Milestone 4.

## Build and test

Prerequisites: Linux, CMake 3.22 or newer, Ninja, Python 3, Android NDK r27c,
Android SDK `platforms;android-35` and `build-tools;35.0.0`, and a JDK with
`keytool`. CI caches NDK r27c at `~/android-ndk-r27c`.

Host build and unit tests:

```sh
cmake -S . -B build/ci -G Ninja
cmake --build build/ci -j
ctest --test-dir build/ci --output-on-failure
```

`arm64-v8a` libraries (includes the Turnip hooks):

```sh
ANDROID_NDK_HOME=/path/to/android-ndk-r27c ./scripts/build-pocketnt-lab.sh build/android
```

Debug APK (`arm64-v8a` by default):

```sh
ANDROID_HOME=/path/to/sdk ANDROID_NDK_HOME=/path/to/android-ndk-r27c \
  ./scripts/build-apk.sh build/apk
```

`x86_64` emulator APK:

```sh
ANDROID_HOME=/path/to/sdk ANDROID_NDK_HOME=/path/to/android-ndk-r27c \
  ABI=x86_64 ./scripts/build-apk.sh build/apk-emu
```

Checks:

```sh
./tests/ci-check.sh modes
./tests/ci-check.sh so-align build/android
./tests/ci-check.sh probe-align build/apk/pocketnt_probe
./tests/ci-check.sh app-lib build/apk/native/libpocketnt_app.so
./tests/ci-check.sh apk-icon build/apk/pocketnt-lab-debug.apk
./tests/ci-check.sh apk-align build/apk/pocketnt-lab-debug.apk
./tests/smoke-check.sh
```

Emulator run (needs `adb` and a running emulator):

```sh
./tests/run-emulator.sh          # 4 KB page emulator
./tests/run-emulator.sh shim-yes # 16 KB page emulator
```

Copy the probe and its library to a connected phone and save the JSON device
report:

```sh
./scripts/pull-device-report.sh              # build/device-report.json
./scripts/pull-device-report.sh build/s26plus.json
```

`tests/device_report_schema.py` validates the report on the host, and the host
`device_report_check` test covers the schema.

More detail: [docs/BUILD-AND-TEST.md](docs/BUILD-AND-TEST.md)

## GPU support matrix

| GPU family | Detection (runtime properties) | Auto order | Opt-in path | Status |
| --- | --- | --- | --- | --- |
| Adreno (Qualcomm) | `adreno`, `freedreno`, `turnip`, `qcom`, `qualcomm` | Turnip ZIP, system Vulkan, vendor HALs, SwiftShader | `POCKETNT_VK_PROVIDER=turnip`, `POCKETNT_VK_ICD` | Policy tested on host. Runtime on Adreno not tested. |
| Mali (Arm) | `mali`, `panvk`, `panfrost` | System Vulkan, vendor HALs, SwiftShader | PanVK with `POCKETNT_VK_PROVIDER=panvk` | Policy tested on host. Runtime on Mali not tested. |
| Xclipse (Samsung) | `xclipse` | System Vulkan, vendor HALs, SwiftShader | `POCKETNT_VK_PROVIDER=xclipse` | Policy tested on host. Runtime on Xclipse not tested. |
| PowerVR (Imagination) | `pvr`, `powervr` | System Vulkan, vendor HALs, SwiftShader | `POCKETNT_VK_PROVIDER=powervr` | Policy tested on host. Runtime on PowerVR not tested. |
| Unknown vendor | No family match | System Vulkan, vendor HALs, SwiftShader | `POCKETNT_VK_ICD` | Policy tested on host. |
| Emulator SwiftShader | `ranchu`, `swiftshader`, `goldfish` | SwiftShader HAL, system Vulkan | `POCKETNT_VK_ICD` | CI tested on Android 35 x86_64, 4 KB and 16 KB pages. |

PanVK is never selected automatically. BCn texture support is reported (`bcn`).
A software BCn decoder helper (BC1-BC7, including BC6H/BC7) and GPU/compat
metadata helper are host-tested in `src/m4/`, but they are not wired into
DXVK or the app's render path yet (Milestone 4).

More detail and the Galaxy S26+ (Adreno 840) checklist:
[docs/GPU-SUPPORT.md](docs/GPU-SUPPORT.md)

## CI vs. real-device test gaps

CI verifies: host tests (`vk_host_check`, `cpu_gate_check`, `icd_loader_check`,
`device_report_check` for the JSON device report schema,
`m3_bootstrap_check`, `m3_launch_check`, `gpu_compat_check`,
`input_layer_check`, `m5_readiness_check`, `launch_session_check`,
`get_programs_check`, `bcn_decode_check`, `mem_budget_check`,
`shader_cache_check`, `runtime_manifest_check`, `ui_model_check`),
`check-upstreams-test.py`,
`arm64-v8a` build, 16 KB LOAD alignment of every `.so`
and the `arm64-v8a` `pocketnt_probe` binary, APK zip entry 16 KB alignment
(`apk-align`), app library size (limit 102,400 B) and no
libc++ dependency, APK icon resources, and the `x86_64` app on Android 35
emulator images with 4 KB and 16 KB pages. The emulator tests check the status
line, the `PocketNT cpu:` gate line (reports `n/a` on `x86_64`), the on-screen
`VK_KHR_android_surface` swapchain triangle line, `screen.png` pixels of the
Vulkan triangle, 10 s alive check, SwiftShader offscreen triangle, five
negative ICD/Turnip fallback cases, the probe's `PocketNT report:` JSON
line, and the UI smoke: `--es screen ui|home|setup|desktop` launches with
non-blank PNG checks (`screen-ui.png`, `screen-home.png`, `screen-setup.png`,
`screen-desktop.png`) plus landscape PNG checks, `--es screen splash|start`
captures `screen-splash.png` and `screen-start.png` from the Java shell with
non-blank landscape checks, the `v0.3.1-alpha` shell multitasking smoke
(floating Files/Setup/Programs/Browser/Terminal/Launch Log/File Search windows
with maximize/restore, drag, resize, minimize/taskbar restore, Task View,
Start menu All Apps, Trackpad Mouse Mode overlay controls, and
`screen-files.png`, `screen-programs.png`, `screen-browser.png`,
`screen-terminal.png`, `screen-launchlog.png`, `screen-windows.png`,
`screen-taskview.png`, `screen-search.png`, `screen-startmenu.png`,
`screen-trackpad.png`; the in-app Browser check taps Get Programs "Open site"
and verifies `shell: browser open in_app=1 external_intent=0`, zero external
`ACTION_VIEW` intent and `com.pocketnt.lab` still focused), and
tap/Back/Menu UI enter and Back exit with the app alive and the screen drawn.

Still needs a real phone: Adreno stock Vulkan, a real Turnip ZIP through
adrenotools and liblinkernsbypass, Mali/Xclipse/PowerVR drivers, PanVK opt-in,
hardware capability flags (external memory fd, dma_buf, GPL, BCn), the
on-screen Vulkan triangle on a real GPU, the JSON device report from a phone
(`scripts/pull-device-report.sh`), device UI readability, and long-run
stability. Milestone 3 runtime execution is still Blocked (no real `.exe`
stdout on an ARM64 phone). The v0.2.0-alpha shell features above were verified
on a local x86_64 Android 35 emulator; SAF/shortcut/task results, audio
latency, phone networking, live controller/touch pass-through, and real
`.exe` stdout remain unverified on hardware. The M3 app-private bootstrap
module, the non-executing launch contract and launch session wiring, the
`wine-preloader` 16 KB rebuild workflow (manual run `53092395251` audited
35/35) and replacement/bypass, and the app UI screens are host/CI-tested with
emulator screenshot checks on both 4 KB and 16 KB images (still need a real
device check). The UI opened from the Vulkan view is
presented through Vulkan (no `ANativeWindow_lock` on a Vulkan window) and Back
restores the triangle; CI fails if `VK_ERROR_NATIVE_WINDOW_IN_USE_KHR` appears
in `ui-smoke.log`. The manifest declares `INTERNET` and `ACCESS_NETWORK_STATE`
for live network status and future multiplayer; the loopback TCP/UDP probe
reports localhost DNS/dual-stack state and ephemeral ports but does not run
online game code. Still needs a real phone: real audio-device latency
verification (AAudio/Oboe burst latency and underruns), phone DNS/IPv6
behavior, live gamepad/trackpad pass-through, and real `.exe` stdout from the
launch session.
`config/upstreams.json` has an advisory-only entry for `everettjf/PocketNT`
(GPL-3.0, feature-parity reference only - do not copy code).

## Docs

- [docs/STATUS.md](docs/STATUS.md): milestone status, pins, Milestone 3 architecture contract, CI vs. real-device gaps
- [docs/ROADMAP.md](docs/ROADMAP.md): milestones, app UI screens, stability/UX model, watcher priority and safe-PR rule
- [docs/BUILD-AND-TEST.md](docs/BUILD-AND-TEST.md): build, checks, CI jobs, emulator scripts
- [docs/GPU-SUPPORT.md](docs/GPU-SUPPORT.md): driver policy matrix and Galaxy S26+ checklist
- [src/gpu-vk/README.md](src/gpu-vk/README.md): Vulkan driver layer details
