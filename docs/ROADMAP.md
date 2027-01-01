# PocketNT Lab Roadmap: Universal M3 -> M4 -> M5 (2026/2027)

Audit date: 2027-01-01.

This blueprint covers all ARM64 Android phones: Adreno, Mali, Xclipse, and
PowerVR GPUs; 6-8 GB budget devices through flagships; 4 KB and 16 KB kernels.
Nothing is locked to one device or GPU. Milestone 3 stays **Blocked** until
real x86_64 and i386 `.exe` stdout runs on an ARM64 Android phone.

## License and independence rules

- `pocketnt-lab` is an independent open-source project. It is **not** a fork of
  `everettjf/PocketNT`.
- Track public feature specs and architecture ideas only from Bannerlator,
  WinHub, and PocketNT. Do **not** copy GPL-3.0 source code from PocketNT or any
  other project without explicit license review.
- Never commit secrets, APKs, `.exe`, `.dll`, `.wcp`, rootfs images, proprietary
  Windows/Prism files, or build outputs.
- The Windows 11-style shell uses original assets only: no Microsoft ISO,
  trademarks, icons, or wallpapers.
- Upstream pins live in `config/upstreams.json`; the weekly upstream watcher
  only reports. It never commits, merges, or pushes an unverified bump.
- `config/upstreams.json` has an advisory-only entry for `everettjf/PocketNT`
  (GPL-3.0, note: "feature-parity reference only — do not copy code"). The
  weekly watcher flags new PocketNT releases for feature review only; PocketNT
  is never a dependency and no code or binary is imported from it.

## Verified stack pins (2027-01-01)

| Layer | Component | Pin / target | License | Milestone |
| --- | --- | --- | --- | --- |
| CPU translator | Box64 | `v0.4.6` (`585183f5d39a8d19a62ca65f8f7ac8d5acda6703`) | MIT | M3 primary |
| CPU translator | FEX-Emu | `FEX-2612.1` (`89de358992ff7d14a789010f320d067866d9697d`) | MIT | M3 optional 4 KB backend |
| Windows runtime | GameNative `proton-wine` | `proton-11.0-3-20261229` (`ad1a826e2c9932c0a4478450ffecf8ba79245e52`) | LGPL-2.1-or-later | M3 |
| D3D8/9/10/11 | DXVK | `v3.2.1` (target v3.2+; SHA not yet pinned) | Zlib | M4 |
| D3D12 | VKD3D-Proton | `v3.2` (SHA not yet pinned) | LGPL-2.1 | M4 |
| Controllers/audio/IME | SDL3 | `release-3.4.22` (target 3.4.x; SHA not yet pinned) | Zlib | M5 |
| Vulkan ICDs | Mesa Turnip / PanVK | advisory: mesa-26.3.3 (27.0-devel tracking) | MIT | M2/M4 |
| Kernel sync | GameNative `ntsync-android` | advisory: `v0.2.0` (no GitHub Releases) | LGPL-3.0 | M3 kernel-gated |
| Feature reference | `everettjf/PocketNT` | advisory watch: `v0.6.3` (`687ea46f9ea19364b6173c3369731743614fa21f`; feature-parity reference only — do not copy code) | GPL-3.0 | advisory only |

2026 stack targets: DXVK 3.2+ (low-VRAM eviction, Wayland pacing),
VKD3D-Proton 3.2 (new dxil-spirv, `VK_EXT_descriptor_heap` when supported),
Mesa 26.3.3 / 27.0-devel Turnip (Vulkan 1.4, mesh shaders, native BCn on Adreno 840),
PanVK for Mali, Box64 v0.4.6, FEX-2612.1, and SDL3 3.4.x. The latest release
tags were verified through the GitHub API on 2027-01-01.

## Universal core (every ARM64 phone, 4 KB and 16 KB kernels)

### M3 runtime and display bridge

1. **App-private runtime extraction and `.exe` launcher UI.** Extract the
   Wine runtime and prefix into app-private storage only. Never extract or run
   code from `/sdcard` or `/storage`. Resolve the `.wcp` RUNPATH
   `/data/data/com.termux/files/usr/lib` cleanly: stage required Termux
   libraries or provide a documented app-private library path, add
   `libandroid-sysvshm` support, and report exact linker/dlopen stderr instead
   of ignoring errors. The Setup/Home launch action is wired to
   `src/m5/launch_session.*` (compiled/wired, pending real ARM64 phone test):
   it requires the app-private bundle/runtime/prefix, shows a Setup prompt
   when missing, and spawns only an app-private `.exe` on ARM64 with a passing
   CPU gate. v0.3.0-alpha adds a one-tap 3-part runtime downloader in Setup &
   Checks (`config/runtime-manifest.json`): upstream `proton-11.0-3-arm64ec.wcp`
   plus public `m3-runtime-v1` release assets `box64ec.dll`, `wowbox64.dll`
   and `wine-preloader-16k`, each pinned by exact byte size and SHA-256,
   verified on a `.part` file before moving, then staged automatically through
   `src/m3-bootstrap/` (atomic `runtime/` + `prefix/` swap with rollback and
   16 KB preloader replacement). Manual SAF `.wcp` import stays as an offline
   fallback. The runtime assets are published publicly, not bundled; M3 stays
   Blocked until a real ARM64 phone prints `.exe` stdout. v0.3.1-alpha fixes
   ARM64EC PE validation in `m3_bootstrap` (real `box64ec.dll` uses machine
   `0x8664` + CHPE Load Config metadata, which the old validator rejected with
   `rc=-8`) and adds a floating in-app WebView Browser window in Get Programs
   (Back/Fwd/Reload, URL bar, app-private `.exe`/`.msi`/`.zip` downloads with
   progress/cancel and Install / Launch, zero external browser redirects).
   v0.3.2-alpha adds the S22 shortest-path runner `scripts/m3-termux-run.sh`
   and plan `docs/M3-SHORTEST-PATH.md` (Termux + Termux:X11 lane: pinned
   runtime download, prefix staging, `libandroid-sysvshm.so` build from pinned
   source, LLVM-MinGW `hello_x64`/`hello_i386` real stdout proof, Notepad on
   Termux:X11), plus app launch fixes: `m3_bootstrap` stages prefix
   `dosdevices` + core PE/Box64 files and `session_launch` sets
   `HOME`/`TMPDIR` and imports `m3-box64-wow64.reg` before the `.exe`.
2. **Pluggable CPU translators.** Box64 v0.4.6 (`box64ec.dll` +
   `wowbox64.dll`, MIT) is the primary 16 KB-capable target. FEX-2612.1
   (`libarm64ecfex.dll` + `libwow64fex.dll`, MIT) is an optional fast backend on
   4 KB kernels only. Keep both behind one selector and per-app override.
3. **Display backend lessons from Bannerlator and WinHub.** Evaluate the
   WinHub/Bannerlator display architecture and add original implementations of:
   a Wayland session with zero-copy presentation, a SurfaceDirect path, Vulkan
   presentation, and an EGL mode, all alongside the X11 fallback. Do not copy
   GPL-3.0 code; keep the display choice switchable per game.
4. **Kernel-gated NTSync.** Use `/dev/ntsync` with `ntsync-android` only when
   the kernel provides the interface (6.12/6.14+ kernels) and fall back to
   standard Wine sync on older phones. The M3 adb runner reports whether
   `/dev/ntsync` exists.
5. **Android 16 U-AVF note.** The Android 16 U-AVF / Windows 11 ARM64 VM path
   is optional experimental research only. It is not the default: VM GPU
   overhead, device support limits, and anti-cheat VM detection make it a
   poor base for the product.

### M4 GPU game graphics (every phone)

- **Custom Vulkan ICD import + crash auto-fallback (#848):** import an
  app-private ICD, probe negotiation, and automatically fall back to system
  Vulkan if the custom driver crashes during load or rendering.
- **DXVK 3.2+ PE DLLs (Zlib):** `arm64ec`/`x64` DLLs in `system32`, `x86` in
  `syswow64`; D3D8/9/10/11 to Vulkan. Include low-VRAM eviction for 6-8 GB
  phones and Wayland pacing.
- **VKD3D-Proton 3.2 PE DLLs (LGPL-2.1):** D3D12 to Vulkan with the new
  dxil-spirv and `VK_EXT_descriptor_heap` when the driver supports it.
- **Persistent shader cache and async/GPL** where supported (#789/#790).
- **Software BCn fallback** when the GPU lacks native BCn; keep caps truthful.
- **Shader-crash survival (#404)** and **native ARM64 drivers (#791)**.
- **Experimental Windows Vulkan bridge (#849)** behind a setting.
- **RAM/VRAM cap heuristic** to protect 6-8 GB phones from OOM and stutter.
- **Upscaling:** shader-based FSR 1/2/3; note AMD FSR 4 ML targets AMD GPUs;
  watch experimental NPU upscalers behind opt-in settings.

### M5 audio, input, display, and thermals (every phone)

- **Oboe audio:** AAudio with automatic OpenSL ES fallback. A host-tested
  platform probe (`src/m5/audio_probe.{h,cpp}`) detects `libaaudio.so`,
  `libOpenSLES.so`, and `libSDL3.so` with `integration=0`. An isolated
  init/teardown stub validates sample rate (48000 Hz default) and buffer size
  (192 frames, 4 ms), tracks underruns, and never opens a device. Oboe/SDL3
  linking and real playback stay open. Real-device latency verification
  (AAudio/Oboe callback latency and underrun count on an ARM64 phone) is
  required before claiming audio readiness.
- **SDL3 3.4.x (Zlib):** controllers, hotplug, Steam Controller, IME, and
  audio support.
- **Unified XInput + DirectInput gamepads** with Bannerlator/PocketNT v0.5.6
  parity. Add customizable touch controls; gyro and vibration are optional.
- **Multi-language keyboard / Alt+Shift (#721)** and **window edge snapping
  (#799)**.
- **Native refresh rate (for example 120 Hz, #851)**, cutout/no-black-bar
  framing, and a per-game frame capper (30/45/60/120 FPS).
- **Rotation plus thermal and memory long-run soak tests** on every supported
  GPU family.

## Universal Windows 11-style desktop shell and UX

Design an original, clean Windows 11-style experience on top of Wine's virtual
desktop. Use original assets only; no Microsoft ISO, trademarks, icons, or
wallpapers, and no copied PocketNT GPL-3.0 code.

- **Shell and windowing:** centered taskbar with system tray, clock, battery,
  and network status; Start menu with pinned apps and games; desktop icons and
  right-click context menu; Alt+Tab switcher; minimize, maximize, resize; edge
  window snapping (#799); dark/light theme toggle.
- **File explorer and files:** app-private `C:\` drive plus a user-selected
  Downloads/SAF folder; never execute directly from `/sdcard`.
- **Settings / Control Panel:** display resolution, 120 Hz refresh, per-game
  FPS cap, driver and translator selector, per-game profiles, audio, and
  language/keyboard.
- **Task Manager and performance overlay:** live CPU, RAM, GPU API, FPS, and
  thermal readings.
- **Clipboard:** shared Android <-> Windows clipboard.
- **Input and multi-display:** full keyboard with Alt+Shift multi-language
  switching (#721), touchpad/pointer with drag and scroll gestures, XInput and
  DirectInput gamepads, and an optional external display/DeX-style mode where
  the phone acts as touchpad/keyboard.
- **App ergonomics:** `.exe`/`.msi` installer launcher, desktop shortcut
  creation, Wine prefix backup/reset, and per-app overrides (Box64 vs FEX,
  Turnip/PanVK/system Vulkan, crash fallback).

## In-app "Updates & Components" settings (UI model ready; install waits on M3/M4)

The Setup & Updates screen and its state model ship in `src/app-ui/` (`libpocketnt_ui.so`).
Component download/install, SHA-256-verified packs, and rollback slots still wait on
M3/M4. Never auto-execute unsigned code.

- **Auto-check toggle:** on launch, daily Wi-Fi only, or manual.
- **Channel picker:** Stable (default) or Preview/Nightly.
- **Per-component badges and one-tap updates:** Wine runtime, Box64, FEX,
  DXVK 3.2+, VKD3D-Proton 3.2+, Turnip/PanVK ICD drivers, and the app APK.
- **Mandatory SHA-256 verification** before installing any component.
- **One-tap Rollback** to the previous working version to prevent
  GameHub 7.0.2-style regressions.
- **Clean 2026 targets:** DXVK 3.2 (low-VRAM eviction, Wayland pacing),
  VKD3D-Proton 3.2 (new dxil-spirv, `VK_EXT_descriptor_heap`), Mesa 26.3.3 / 27.0-devel
  Turnip (Vulkan 1.4, mesh shaders, native BCn on Adreno 840) + PanVK (Mali),
  Box64 v0.4.6, FEX-2612.1, SDL3 3.4.x.

## Online Multiplayer & Networking checklist (M3/M5)

- [x] **Android manifest permissions:** `INTERNET` and `ACCESS_NETWORK_STATE`
      are declared in `app/AndroidManifest.xml` for live network status and
      future online multiplayer.
- [ ] **Runtime networking prerequisites:** a host-tested loopback TCP/UDP
      readiness probe (`src/m5/net_probe.{h,cpp}`, run by `pocketnt_probe` and
      the launch session) checks send/receive, two queued UDP sends, ephemeral
      port binding, localhost DNS, and IPv4/IPv6 dual-stack state. External
      DNS and TLS checks below remain open until the runtime ships in-app.
- [ ] **Wine/Bionic networking checks:** DNS resolution under Android without a
      hardcoded `/etc/resolv.conf` assumption; IPv4/IPv6 `getaddrinfo`
      behavior; system and bundled CA certificate store for HTTPS/TLS (store
      logins, patchers, cloud saves, matchmaking APIs).
- [ ] **UDP/socket stability:** PocketNT v0.5.6 parity (#876/#961) so unread
      UDP datagrams and long-lived lobbies do not freeze or break later sends.
      The loopback probe covers two queued sends only; Wine lobby parity stays
      open.
- [ ] **Local smoke plan:** after the M3 device smoke passes, run a minimal
      loopback TCP/UDP plus DNS and HTTPS check under Wine.
- [ ] **Honest boundary:** covers standard online games, co-op, LAN, and games
      whose developers officially opt into Proton/Linux anti-cheat. It does
      **not** bypass kernel-level anti-cheat; use Moonlight/Sunshine PC
      streaming for those titles.

## Per-GPU auto-detection with crash fallback (#848)

| GPU family | Default custom ICD | Fallback | Notes |
| --- | --- | --- | --- |
| Adreno | Turnip (Mesa 26.3.3 / 27.0-devel) | System Vulkan | Vulkan 1.4, mesh shaders, native BCn when supported; example Adreno 840 |
| Mali | PanVK (Mesa 26.3.3+) | System Vulkan | Includes zero-copy path |
| Xclipse / PowerVR | System Vulkan | Optional custom ICD import | Keep custom import behind crash fallback |

Every path must probe the driver, detect load/negotiation errors, and fall back
to system Vulkan without hiding the exact error.

## Kernel-gated auto-enable (safe fallback when absent)

| Feature | Enable when | Fallback |
| --- | --- | --- |
| NTSync | `/dev/ntsync` or `ntsync-android` on 6.12/6.14+ kernels | Standard Wine sync |
| FEX-2612.1 | 4 KB kernel and user opts in | Box64 v0.4.6 (covers 16 KB kernels) |
| Android 16 U-AVF VM | Research testing only, explicit opt-in | Native runtime path |

## Ordered engineering plan and license notes

1. **M3 (Runtime & Display Bridge), Blocked.** Finish on-device smoke proof:
   `run-m3-device-smoke.sh` must print `POCKETNT_M3_OK_X64` and
   `POCKETNT_M3_OK_I386` with exit 0 on an ARM64 phone. Then add app-private
   extraction, runtime staging, `.exe` launcher UI, Termux RUNPATH handling,
   X11 + `libandroid-sysvshm`, Box64 primary (MIT) / FEX optional 4 KB (MIT),
   WinHub/Bannerlator-style display evaluation, NTSync gating, and networking
   preflight (DNS, IPv4/IPv6, CA store, loopback TCP/UDP, HTTPS). License
   notes: `proton-wine` LGPL-2.1-or-later, Box64 MIT, FEX MIT, `ntsync-android`
   LGPL-3.0, Box64/FEX PE DLLs built from pinned source (never committed).
2. **M4 (GPU Game Graphics).** Custom ICD import and crash fallback (#848),
   Turnip for Adreno and PanVK for Mali with system Vulkan fallback, DXVK 3.2+
   (Zlib) and VKD3D-Proton 3.2 (LGPL-2.1) PE DLLs, shader cache (#789/#790),
   software BCn fallback, shader-crash survival (#404), native ARM64 drivers
   (#791), experimental Windows Vulkan bridge (#849), RAM/VRAM caps, and
   shader FSR upscaling. License notes: DXVK Zlib, VKD3D-Proton LGPL-2.1,
   Mesa Turnip/PanVK MIT, no vendor DLLs committed.
3. **M5 (Audio, Input, Display & Thermals).** Oboe (Apache-2.0; AAudio ->
   OpenSL ES), SDL3 3.4.x (Zlib), XInput + DirectInput parity, touch overlay,
   keyboard/Alt+Shift (#721), snapping (#799), 120 Hz (#851), cutout framing,
   frame capper, rotation, and thermal/memory soak tests. Add the Windows
   11-style shell and Updates & Components settings with SHA-256 verification
   and rollback. License notes: Oboe Apache-2.0, SDL3 Zlib; shell assets are
   original (no Microsoft trademarks or copied GPL-3.0 code).

## App UI screens (model/UI ready, no runtime execution)

Three original single-UID screens live in `src/app-ui/` (`libpocketnt_ui.so`)
in the same APK. In `v0.2.0-alpha` the normal non-smoke launch shows the
original native Android Java visual shell (`PocketShellView.java`,
`ShellDialog.java`, `PocketntActivity.java`, `ShellFiles.java`,
`ProgramDownloader.java`): landscape load splash with fade, Windows 11-style
desktop with procedural wallpaper, left shortcut grid, 48dp taskbar with
Start/Task View/Menu (Quick Actions)/window buttons, live search Start menu,
floating multitasking windows (Files, Setup & Checks, Get Programs,
Terminal/Console, Launch Log), real `C:` (`drive_c`) and persisted SAF `D:`
file browsing, live SAF `.wcp`/`.exe` import with bootstrap extraction, real
pinned shortcuts and own-window tasks, background HTTPS Get Programs download
with progress/cancel/SHA-256 verification, gated M3 launch with Launch Log and
one-tap Import Bundle prompt, live gamepad Controller Tester, trackpad
pointer, and live audio/network probe results in Setup. CI smoke mode
`--es mode smoke` keeps the native Vulkan swapchain triangle and JSON device
report unchanged, and `am start -n com.pocketnt.lab/.PocketntActivity --es
screen ui` (`home`, `setup`, `desktop` also accepted) opens a screen directly.
State, `C:\` (`<data>/drive_c`), downloads, imports, backups, and diagnostics
stay in app-private storage; shared storage (`/sdcard`) is never read or
executed directly. M3 stays **Blocked**: no real ARM64 phone `.exe` stdout yet.

### Live today (UI/model, host-tested)
- **Home / Game Library:** empty state with the SAF picker notice (never
  execute from `/sdcard`), auto-tuned starter profile card, game list when
  metadata exists, and a per-game quick settings sheet (`Box64 v0.4.6` default
  and `FEX-2612.1` only on 4 KB with a passing CPU gate, driver
  `Auto/Turnip/PanVK/System`, resolution, `30/45/60/120` FPS cap, `Off/FSR`
  upscaling, controller layout). Settings persist in `<data>/ui-state.cfg`.
- **Setup & Updates:** pinned versions embedded from `config/upstreams.json`
  (`proton-11.0-3-20261229`, `Box64 v0.4.6`, `FEX-2612.1`, `DXVK v3.2.1`,
  `VKD3D-Proton v3.2`, `SDL3 release-3.4.22`, plus advisory rows), auto-check
  (`Launch/Wi-Fi Daily/Manual`) and channel (`Stable/Preview`) toggles,
  mandatory SHA-256 status, and an honest `Rollback: Not installed yet` slot.
  Live checks show page size, GPU/Vulkan status, app-private storage free/total,
  and M3 bundle/runtime/prefix presence, with a re-check action and an M3
  bootstrap trigger when the bundle exists (staging only, no execution).
- **Everyday UX plumbing:** curated official-URL Get programs manifest with a
  user-initiated SHA-256-verified download state machine (no bundled binaries),
  SAF folder picker mapped to `D:` (no broad storage permission), "Window of
  its own" task-card request, "Add to Home screen" pinned shortcut request,
  100-350% display scaling clamp with crisp icons above 250%, dark menu bar /
  transparent surface window flags, and CJK font-fallback metadata. Host tests
  cover the model and JNI request plumbing; the actual picker/shortcut/task
  behavior needs a real phone check.
- **Windows 11-style desktop shell (original layout):** centered bottom
  taskbar (Start, pinned items, clock, battery/network/thermal), Start menu,
  desktop shortcuts, dark/light theme toggle, File Explorer for app-private
  `C:\` (`<data>/drive_c`), and a live Performance / Task Manager HUD reading
  real `page_size`, `cpu_gate`, GPU/driver, RAM, `android_surface`, battery,
  network, and thermal values from the device report and Android.

### Waiting on M3/M4/M5 (not faked)
- No `.exe`/`.msi` launches. Add/Saf import flows request the system picker
  and map a grant to `D:` but do not execute files until M3. Translator,
  driver, resolution, FPS, and upscaling choices are stored profile data only;
  they do not drive Wine, Box64, FEX, DXVK, or Vulkan yet. The M3 launch-plan
  button prints the host-tested non-executing contract only; it never fakes
  Windows `.exe` stdout.
- Rollback has no downloaded slot; component packs report no verified packs
  installed until verified delivery exists.
- The UI renders in host tests (`ui_model_check`, 239 checks) and in emulator
  screenshots; it still needs a visual check on a real phone, especially
  16 KB page devices and the SAF/pinned-shortcut system dialogs.

## Stability, Scalability & Standout UX (UI model ready; runtime waits on M3/M4)

| Feature | UI model/screens today | Waiting on |
| --- | --- | --- |
| Safe Mode crash recovery + last-known-good profile per game + diagnostic bundle export | Crash counter; safe profile (System Vulkan, software BCn, 720p, 30 FPS, Box64, safe flags); last-known-good restore; one-tap app-private JSON bundle (raw device report + last crash log, no personal data) | Real game-process crash capture and automatic pre-launch fallback (M3) |
| Modular SHA-256-verified component packs + auto-tuned starter profiles | Pack manifest parser, 64-hex SHA-256 check, file hash verify; starter tiers from device RAM, GPU family, page size, CPU gate, BCn (6-8 GB budget to 12-16 GB flagship) | Pack download/install and runtime use (M3/M4) |
| One-tap save & Wine prefix backup/restore slot per game | Real app-private copy/restore of `<data>/games/<id>/saves` and `drive_c`; reports when a slot has no data | Wine prefix creation (M3); SAF export/import |
| Smart Thermal & Battery Guard | Android thermal status + battery poll; advisory 720p/45 FPS or 720p/30 FPS step-down in the effective profile and HUD | Automatic step-down on a running game (M3/M4) |
| Per-game controller/touch layouts + compat hint slot | `Touch/Xbox/PlayStation/Backbone/8BitDo` saved per game; advisory hint slot; host-tested Android/SDL3 gamepad normalization and trackpad mouse mode helper | Live SDL3/Android input wiring (M5); hints are not compatibility promises |
| Advisory `everettjf/PocketNT` watch | GPL-3.0 advisory entry with `watch_releases`; weekly watcher files new releases with feature highlights | Human review only; zero copied code |

## Auto-Update Priority & Safe PR Rule

- `scripts/check-upstreams.py` and `.github/workflows/upstream-watch.yml`
  highlight release notes mentioning CPU translation speedups/dynarec boosts,
  16 KB page-size fixes, Vulkan/DXVK/VKD3D-Proton performance or crash fixes,
  NTSync, frame pacing, shader-cache improvements, networking/online
  multiplayer (UDP/TCP latency, socket stability, DNS/IPv6/TLS/CA certs,
  Wi-Fi/5G reconnects), and controller/USB/Bluetooth connection fixes.
- **NEVER auto-merge to `main`.** The watcher only creates or updates one
  tracking issue; it never commits, merges, or pushes a bump.
- Any future version bump must first pass 4/4 main CI (`verify`, `android`,
  `emulator`, `emulator-16k`), 16 KB ELF/APK alignment (`so-align`,
  `probe-align`, `apk-align`), and the M3 smoke checks (`POCKETNT_M3_OK_X64`,
  `POCKETNT_M3_OK_I386`) on an ARM64 phone before merge.
- PocketNT stays strictly advisory-only: feature specs, zero copied GPL-3.0
  code, no dependency, and no automatic code or binary import.

## Honest boundaries

- Proprietary Windows-only services are out of scope on Wine/Android: Microsoft
  Store/UWP, Defender, BitLocker, Windows Update, printing, and Windows
  firewall.
- Ring-0 signed Windows `.sys` drivers and kernel-level anti-cheat cannot run
  on Android's Linux kernel. For those titles, use Moonlight/Sunshine PC
  streaming.
- Android 16 U-AVF/Windows 11 ARM64 VM is optional experimental research only,
  not the default product path.
- Milestone 3 remains **Blocked** until real on-device proof exists.
