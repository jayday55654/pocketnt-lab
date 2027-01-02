# Build and Test

Roadmap: [ROADMAP.md](ROADMAP.md) covers the universal all-phone M3 -> M4 -> M5
blueprint.

## Prerequisites

- Linux host
- CMake 3.22 or newer and Ninja
- Python 3 (screen check and host tests)
- Android NDK r27c
- Android SDK: `platforms;android-35` and `build-tools;35.0.0`
- JDK with `keytool` (APK signing uses a generated debug keystore)
- `adb`, `zip`, `unzip`, and `readelf` (or `llvm-readelf` from the NDK)
- For emulator runs: Android emulator with an API 35 `x86_64` image

Set these environment variables for Android builds:

| Variable | Default | Use |
| --- | --- | --- |
| `ANDROID_HOME` | none | SDK root |
| `ANDROID_NDK_HOME` or `NDK_DIR` | none | NDK root |
| `ABI` | `arm64-v8a` | `arm64-v8a` or `x86_64` |
| `PLATFORM` | `android-29` | Android platform level for native builds |
| `BUILD_TOOLS_VERSION` | `35.0.0` | SDK build-tools version |
| `API_LEVEL` | `35` | SDK platform used for `android.jar` |

## Host build and unit tests

```sh
cmake -S . -B build/ci -G Ninja
cmake --build build/ci -j
ctest --test-dir build/ci --output-on-failure
```

Tests:

- `vk_host_check`: ELF LOAD alignment checks (16 KB pass, 4 KB reject), blocked
  paths (`/sdcard`, `/storage`), missing and non-ELF files.
- `icd_loader_check`: provider order per GPU family, PanVK opt-in only, corrupt
  Turnip ZIP rejection, host probe/triangle fallback.
- `cpu_gate_check`: CPU feature gate with synthetic `AT_HWCAP` values: pass
  (FEAT_FP + FEAT_CRC32), missing FEAT_FP, missing FEAT_CRC32, both missing,
  and non-arm64 (`n/a`, never pass). It also checks that the runtime query on
  a non-arm64 host reports `n/a`.
- `device_report_check`: builds six JSON device reports with the shared report
  builder (arm64 Adreno with a passing surface, x86_64 SwiftShader probe with
  no surface window, blocked CPU gate, 4 KB pages, escaped strings with a
  failed surface and `VkResult`, app report with a skipped offscreen triangle)
  and validates each with `tests/device_report_schema.py`. It also checks that
  the schema rejects a broken report, an inconsistent one (`single_process`
  mismatch), a wrong `requirements` verdict, a false `android_surface` fail on
  an untested probe report, and a surface `vk_result` that does not match its
  report. The report includes a `surface` object (`status`, `report`,
  `vk_result`) and a `requirements` verdict object (`pass`, `fail`, or
  `untested`) for `page_size_4k`, `cpu_gate`, `vulkan_api`,
  `android_surface`, `bcn`, and `memory_features`.
- `m3_bootstrap_check` (89 checks): app-private/shared-storage path policy,
  bootstrap gate, 16 KB ELF check, synthetic Zstd+tar `.wcp` extraction
  (PAX long path, modes, symlinks), unsafe entry rejection (absolute, `..`,
  escaping symlink, write through symlink, hardlink, device node, bad magic,
  truncated Zstd, bad checksum, blocked paths), PE/reg validation, 16 KB
  `wine-preloader` replacement/bypass on synthetic bundles, staged/atomic
  failure behavior, and `pocketnt_m3_bootstrap_auto()` skip rules.
- `bcn_decode_check` (124 checks): software BC1-BC7 block and image decode
  (including alpha modes, punch-through, edge clipping, BC6H/BC7 modes,
  BC6H signed/unsigned output, and invalid-input handling).
- `gpu_compat_check` (54 checks): portable GPU/compat metadata (adapter,
  vendor, driver, DxDiag-style 32-bit VRAM tier, older-Vulkan fallback flags,
  256-color/D3D8/D3D9 flags with zero-copy presentation and D3D9 frame-pacing
  targets) wired to BC1-BC7 decode selection and the memory-budget helper.
- `input_layer_check` (46 checks): Android/SDL3 gamepad button/axis
  normalization (ready for Windows.Gaming.Input-style pass-through) and
  trackpad mouse mode (tap click, long-press right-click, 1-finger scroll,
  2-finger zoom).
- `m5_readiness_check` (57 checks): audio platform probe (AAudio, OpenSL ES,
  SDL3 selection with `integration=0`), isolated audio stub init/teardown
  (48000 Hz / 192-frame / 4 ms defaults, rate/buffer clamping, underrun and
  rendered-frame tracking, idempotent clean teardown), and loopback TCP/UDP
  readiness probe (TCP echo, UDP send/receive, two queued UDP sends before the
  first receive, ephemeral port binding, localhost DNS, IPv4/IPv6 dual-stack
  state reporting), plus pure result/status/stack text evaluation.
- `launch_session_check` (61 checks): launch session wiring behind the
  app-private M3 bundle/runtime/prefix gate: Setup prompt on missing bundle,
  runtime, prefix, or registry; app-private path and `.exe` policy; prepared
  GPU/compat metadata, software BC1-BC7 flag, DxDiag-style VRAM tier, budget
  caps, GPU/driver-keyed shader cache dir; DXVK/VKD3D DLL override attachment
  and Safe Mode disable; audio stub init/teardown; loopback/DNS network state;
  gamepad/trackpad input mapping; spawn gates (never spawns on the host); no
  fake Windows stdout.
- `get_programs_check` (245 checks): curated official-URL Get programs manifest
  (including the pinned 7-Zip 25.01 x64 entry and unpinned open-site entries)
  and user-initiated download state machine with SHA-256 verification.
- `runtime_manifest_check` (95 checks): `config/runtime-manifest.json` /
  `assets/config/runtime-manifest.json` byte-identical, 3 required parts and 4
  pinned files (`proton-11.0-3-arm64ec.wcp`, `box64ec.dll`, `wowbox64.dll`,
  `wine-preloader-16k`) with exact public HTTPS URLs, sizes and SHA-256 pins,
  no expiring GitHub Actions artifact/API URLs or query strings, optional
  FEX-2612.1 / DXVK v3.2.1 / VKD3D-Proton v3.2 / SDL3 release-3.4.22 tracked
  honestly as `tracked_not_downloaded`, and static wiring checks for
  `RuntimeDownloader.java`, the Setup download/cancel/retry UI, manual SAF
  `.wcp` fallback, v0.3.1-alpha version bump, the runtime release workflow
  (reuses pinned CI artifacts, verifies sizes/hashes and public HTTP 200), and
  the v0.3.1-alpha UX/bug-fix wiring: Set Up Everything / Install All Resources,
  plain-English setup steps and Advanced / Details, Quick guide onboarding,
  Files Downloads folder and Install Any .exe / .msi, Chrome shortcut flow,
  floating in-app WebView Browser window + DownloadListener into app-private
  downloads/, unified Install/Open labels, 2 GB free storage pre-check, plain
  toggle subtitles, ARM64EC CHPE validation source/test wiring and emulator
  browser smoke markers. Emulator smoke also captures `screen-guide.png` next
  to `screen-desktop.png` and `screen-browser.png`.
- `m3_launch_check` (50 checks): non-executing Desktop/Home -> M3 runtime launch
  contract (app-private paths, no `HODLL64`, exact Wow64 registry keys,
  named-pipe permission flags).
- `mem_budget_check` (25 checks): RAM/VRAM budget caps from 4 to 24 GB, low
  available RAM scaling, floors, and monotonic bounds.
- `shader_cache_check` (46 checks): SHA-256 vectors, version/GPU/driver-keyed
  fingerprints, app-private cache path and entry hashes, shared-storage
  rejection, and cache directory creation.
- `ui_model_check` (239 checks): UI model vs `config/upstreams.json`, profiles
  (Box64 default, FEX on 4 KB only, driver/resolution/FPS/upscaling), config
  persistence, safe-mode crash recovery and last-known-good, backups, explorer,
  diagnostics JSON (validated with Python `json`), SHA-256 pack verification,
  auto-tune tiers, thermal/battery guard, live checks (page size, GPU/Vulkan,
  storage, M3 bundle present/missing) with re-check and bootstrap gating,
  SAF tree URI validation -> `D:`, 100-350% display scale clamp/crisp icons,
  dark menu bar/transparent surface flags, CJK fallback metadata, 5x7 host
  render, taps/navigation and landscape layout. Also
  `tests/check-upstreams-test.py` (50 checks) runs in `smoke-check.sh`.

## Native builds and APKs

`arm64-v8a` libraries (with Turnip hooks built by libadrenotools):

```sh
ANDROID_NDK_HOME=/path/to/android-ndk-r27c ./scripts/build-pocketnt-lab.sh build/android
```

Debug APK (`arm64-v8a`):

```sh
ANDROID_HOME=/path/to/sdk ANDROID_NDK_HOME=/path/to/android-ndk-r27c \
  ./scripts/build-apk.sh build/apk
```

`x86_64` emulator APK:

```sh
ANDROID_HOME=/path/to/sdk ANDROID_NDK_HOME=/path/to/android-ndk-r27c \
  ABI=x86_64 ./scripts/build-apk.sh build/apk-emu
```

`scripts/build-apk.sh` builds the native targets, compiles
`app/java/com/pocketnt/lab/PocketntActivity.java` with `javac` + `d8` into
`classes.dex`, stages `lib/<abi>/*.so`, copies `get-programs.json` and
`runtime-manifest.json` into `assets/config/`, runs `aapt2`, `zipalign -P 16`,
and `apksigner` with a debug keystore generated inside the build directory.
Build outputs are ignored by git. `.github/workflows/release.yml` runs on `v*`
tags, builds and verifies the arm64-v8a APK, writes `SHA256SUMS.txt`, and
creates a prerelease with the APK + checksums attached.
`.github/workflows/m3-runtime-release.yml` takes the already-built pinned CI
artifacts (`m3-box64-pe.yml` run `53170254871`, `m3-bionic-bundle.yml` run
`53170255290`), verifies all three files against the exact sizes and SHA-256
pins in `config/runtime-manifest.json`, publishes them with `SHA256SUMS.txt` to
the public non-expiring release tag `m3-runtime-v1`, and verifies public HTTP
200 + checksums without auth. The app downloads only those public release URLs
(no Actions artifact URLs are used by the app; no binary is committed or
bundled in the app).

`tests/ci-check.sh` checks:

```sh
./tests/ci-check.sh modes                              # every .sh is 100755
./tests/ci-check.sh so-align build/android             # 16 KB LOAD alignment
./tests/ci-check.sh app-lib build/apk/native/libpocketnt_app.so  # <= 102400 B, no libc++
./tests/ci-check.sh apk-icon build/apk/pocketnt-lab-debug.apk     # launcher icons present
./tests/ci-check.sh apk-align build/apk/pocketnt-lab-debug.apk    # stored .so entries at 16 KB offsets
./tests/smoke-check.sh                                 # env probe, script syntax, tools
```

## Emulator run script

```sh
./tests/run-emulator.sh          # 4 KB page emulator
./tests/run-emulator.sh shim-yes # 16 KB page emulator
```

Before the run, place these files in `build/apk-emu` (from
`ABI=x86_64 ./scripts/build-apk.sh build/apk-emu`):

- `pocketnt-lab-debug.apk`
- `pocketnt_probe`
- `libpocketnt_gpu_vk.so`
- `libpocketnt_bad_icd.so`
- `libpocketnt_bad_icd_4k.so`

The script installs and starts the app, checks the logcat status line and the
`PocketNT cpu:` gate line (on the `x86_64` emulator the gate reports `n/a`)
and the `PocketNT audio:` / `PocketNT net:` readiness lines (backend plus
48000 Hz / 192-frame / 4 ms config and underruns; loopback TCP/UDP, queued
sends, ephemeral ports, localhost DNS, IPv4/IPv6 dual-stack state),
waits for the on-screen Vulkan swapchain line (`surface: PASS provider=...
device="..." size=... format=... present=... images=... frame=...`),
reassembles the app's chunked `PocketNT report:` logcat lines and validates the
JSON (`surface.status=pass`, `vk_result=VK_SUCCESS`), checks the
raw screen capture pixels for the rendered Vulkan triangle
(`tests/ci-check.sh screen`: dark clear-color corners, clear color outside the
triangle, and red, green, and blue triangle pixels), waits 10 s and checks that
the app is still alive and focused, then pushes and runs `pocketnt_probe`,
checks its `PocketNT cpu:` line, and validates its `PocketNT report:` JSON
line with `tests/device_report_schema.py`. If the app process is gone with no
app crash record in the crash buffer (emulator framework restart or memory
pressure), the script relaunches the app once and repeats the surface, screen,
and 10 s alive checks. An app crash, or a second failure, fails the job. When
the probe passes, it runs five
negative cases:

| Case | Input | Expected `fallback_reason` |
| --- | --- | --- |
| `corrupt-icd` | Text file as ICD | `custom=not a valid ELF64 file` |
| `bad-icd-init` | 16 KB ELF, failed negotiation | `custom=ICD interface negotiation failed` |
| `four-k-icd` | 4 KB-aligned ELF | `custom=bad 16K ELF alignment` |
| `sdcard-icd` | `/sdcard/...` path | `custom=blocked shared-storage path` |
| `corrupt-turnip-zip` | Corrupt Turnip ZIP | `PocketNT turnip: NONE` |

Each case must return 0, print `PocketNT vk: status=0`, and pass the triangle
through the system fallback driver.

After the probe and negative cases, the script runs the UI smoke checks. It
launches each UI screen cleanly with `--es screen ui`, `home`, `setup`, and
`desktop`, waits for the `ui: opened by intent screen=N` and `ui: ready`
logcat lines, waits 2 s, checks that the same app process is alive and focused
with no crash buffer entry or `FATAL EXCEPTION`, and saves `screen-ui.png`,
`screen-home.png`, `screen-setup.png`, and `screen-desktop.png`.
`tests/ci-check.sh ui-screen <png>` decodes each PNG and rejects missing or
empty files and solid, flat, or black frames (distinct colors, dominant color
share, mean luminance, luminance std, and max luminance).
`tests/ci-check.sh ui-landscape <png>` requires the screenshot to be wider
than tall (the shell requests `sensorLandscape`; the script waits for
`shell: ready WxH orientation=landscape` before capture). The script also sets
`immersive_mode_confirmations=confirmed` so the system fullscreen overlay does
not cover the first frame, then launches `--es screen splash` and `--es screen
start` from the Java shell (`shell: opened screen=splash|start`), waits 2 s,
checks the process is alive, and saves `screen-splash.png` and
`screen-start.png` with both `ui-screen` and `ui-landscape` checks. The
navigation smoke
launches the default Vulkan view, then checks that a tap on the triangle, the
Back key, and the Menu key open the UI (`ui: opened by ... screen=0`), that
Back closes it (`ui: closed - back to Vulkan view`), and that the app stays
alive and focused with a non-blank screen (`ui-screen` check) after each exit.
While the Vulkan swapchain owns the window (smoke mode), UI frames are
presented through Vulkan (`pocketnt_vk_surface_present_canvas`, fullscreen
textured triangle) instead of `ANativeWindow_lock`; Back logs `surface: PASS
...`, restores the Vulkan triangle pixels (checked with `ci-check.sh screen`),
and the run fails if `VK_ERROR_NATIVE_WINDOW_IN_USE_KHR` appears anywhere in
`ui-smoke.log`. The `--es screen` UI launches use the CPU window path because
no Vulkan surface exists for them.

Artifacts in `build/apk-emu`: `screen.png`, `screen.raw`, `screen-check.log`,
`screen-ui.png`, `screen-home.png`, `screen-setup.png`, `screen-desktop.png`,
`screen-splash.png`, `screen-start.png`, `screen-files.png`,
`screen-programs.png`, `screen-terminal.png`, `screen-launchlog.png`,
`screen-windows.png`, `screen-taskview.png`, `ui-smoke.log`,
`pocketnt-logcat.txt`, `vk-probe.log`, `vk-probe-negative.log`,
`run-diagnostics.log`.

The v0.2.0 shell multitasking smoke in `tests/run-emulator.sh` opens the Files
window, checks the real `C:` listing and maximize/restore, drag, resize,
minimize/taskbar restore, opens Setup & Checks, Get Programs, Terminal, and
Launch Log windows, captures the six new screenshots above (plus the existing
UI screens), checks Task View, and verifies the app stays alive and focused.

## CI jobs

`.github/workflows/ci.yml` runs four jobs on push and pull request:

| Job | What it does |
| --- | --- |
| `verify` | `bash -n` on all scripts, `ci-check.sh modes`, `smoke-check.sh` (includes `tests/check-upstreams-test.py`), host CMake build (pinned zstd v1.6.0 FetchContent), `ctest` (15 tests) |
| `android` | NDK r27c build (`arm64-v8a`), 16 KB LOAD alignment check, debug APK build (includes `libpocketnt_m3_bootstrap.so`, `libpocketnt_session.so`, and `libpocketnt_ui.so`), APK zip entry 16 KB alignment check, app lib size/no-libc++ check, APK icon check; uploads `pocketnt-lab-debug-apk` |
| `emulator` | Android 35 `google_apis` `x86_64` emulator with SwiftShader, `tests/run-emulator.sh`; uploads `emulator-screen` |
| `emulator-16k` | Android 35 `google_apis_ps16k` `x86_64` emulator with SwiftShader, `tests/run-emulator.sh shim-yes`; uploads `emulator-16k-screen` |

Both emulator artifacts include `screen.png`, the UI screenshots
(`screen-ui.png`, `screen-home.png`, `screen-setup.png`, `screen-desktop.png`,
`screen-splash.png`, `screen-start.png`, `screen-files.png`,
`screen-programs.png`, `screen-terminal.png`, `screen-launchlog.png`,
`screen-windows.png`, `screen-taskview.png`), `ui-smoke.log`, and the probe
logs. CI caches NDK r27c under
`~/android-ndk-r27c` (key `android-ndk-r27c-linux-v1`). Raw build trees are not
uploaded.

`.github/workflows/m3-box64-pe.yml` is a manual `workflow_dispatch` workflow
only; normal push and PR CI does not run it. It runs on `ubuntu-22.04-arm`,
installs the pinned `llvm-mingw-20260616-ucrt-ubuntu-22.04-aarch64` toolchain,
builds Box64 `585183f5d39a8d19a62ca65f8f7ac8d5acda6703` targets `box64ec` and
`wowbox64` with Release flags, prints file and SHA-256 metadata, and uploads
the DLLs as the `box64-v0.4.6-pe-dlls` artifact only. None of these binaries
are committed.

`.github/workflows/m3-wine-smoke.yml` is also manual (`workflow_dispatch`,
`contents: read`) and runs on `ubuntu-22.04-arm`. It installs Hangover
`hangover-12.0-rc3` (`AndreRH/hangover`
`27d73d7c99b2976c422078c8f78a5fbd08f5f47f`, Ubuntu 22.04 ARM64 deb tarball,
sha256 `26621ef9cca8b72f5087147490c6296f4d5b7db481cafaa0cddae755eff71417`),
builds Box64 v0.4.6 `box64ec.dll` + `wowbox64.dll` with the pinned LLVM-MinGW
toolchain, and copies them to `/usr/lib/wine/aarch64-windows/`. It compiles
`tests/m3-smoke/hello_x64.c` and `tests/m3-smoke/hello_i386.c` to PE `.exe`
files in the runner temp directory (never committed), then runs them headless
under Wine with `HODLL64=box64ec.dll` and `HODLL=wowbox64.dll`. It asserts
exact stdout (`POCKETNT_M3_OK_X64`, `POCKETNT_M3_OK_I386`), exit code 0, and
Wine `+loaddll` evidence for the DLL, then uploads logs only (`m3-wine-smoke`).
Run `53027783920` passed with exit code 0 and exact stdout for both `.exe`
files. This is a glibc Linux host test, not an Android/Bionic or device test.

`.github/workflows/m3-bionic-bundle.yml` is a manual `workflow_dispatch`
workflow (`contents: read`, `ubuntu-22.04-arm`) that builds a lightweight
Android smoke-test bundle without rebuilding Wine. It downloads the published
GameNative/proton-wine release asset `proton-11.0-3-arm64ec.wcp` from
`proton-11.0-3-20261229`, verifies its SHA-256
`2c4ac9a76fea23798b531db64ba3bfab97496afbc8e83af296a56847b5c2b9bc`, checks
that it is Zstandard-compressed tar (magic `28b52ffd`, not ZIP), and extracts
it to the runner temp directory. It builds Box64 v0.4.6
(`585183f5d39a8d19a62ca65f8f7ac8d5acda6703`) `box64ec.dll` and `wowbox64.dll`
with the pinned `llvm-mingw-20260616-ucrt-ubuntu-22.04-aarch64` toolchain and
the same Release flags as `m3-box64-pe.yml`, cross-compiles
`tests/m3-smoke/hello_x64.c` and `hello_i386.c` in the temp directory, and
generates `m3-box64-wow64.reg` with both registry values and no `HODLL64`:

```reg
[HKEY_LOCAL_MACHINE\Software\Microsoft\Wow64\amd64]
@="box64ec.dll"

[HKEY_LOCAL_MACHINE\Software\Microsoft\Wow64\x86]
@="wowbox64.dll"
```

A separate `preloader-16k` job downloads ONLY `loader/preloader.c`,
`loader/main.h`, and `include/wine/asm.h` from pinned `ad1a826e` (SHA-256
verified), compiles with NDK r27c using
`-Wl,-Ttext=0x7d400000 -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384`,
verifies every `PT_LOAD` is `0x4000`, and uploads artifact
`wine-preloader-16k`. The `bundle` job installs that binary into the extracted
audit tree as `lib/wine/aarch64-unix/wine-preloader`, then audits 16 KB ELF
LOAD alignment of every ELF in the patched `.wcp` with `llvm-readelf` (every
`PT_LOAD` `p_align` must be at least 16384 and a multiple of 16384). Failures
are printed and recorded in full; no ELF is filtered out. The published `.wcp`
has 35 ELFs: 34 pass with `0x4000` and the stock preloader is `0x1000`; with
the rebuilt preloader installed the patched-tree gate reported
`# summary: total=35 pass=35 fail=0` in manual run `53092395251`. The workflow
stages one clean bundle directory (`proton-11.0-3-arm64ec.wcp`, the two DLLs,
the two `.exe` files, `m3-box64-wow64.reg`, `wine-preloader-16k` plus its
`.readelf.txt`/`.sha256`, `sha256.txt`, `wcp-layout.txt`, `wcp-elf-align.txt`,
`README-RUN.txt`), uploads it as artifact `m3-bionic-smoke-bundle` with
`retention-days: 14`, and then applies the alignment gate.

Run the manual workflow from the repository root:

```sh
gh workflow run m3-bionic-bundle.yml --ref main
```

Or use GitHub Actions → **M3 Bionic Smoke Bundle** → **Run workflow**. After
it finishes, download and unzip the `m3-bionic-smoke-bundle` artifact, then run
the device smoke script from the repository root:

```sh
ANDROID_SERIAL=<serial> ./scripts/run-m3-device-smoke.sh <path-to-m3-bionic-smoke-bundle>
```

`scripts/run-m3-device-smoke.sh` (mode 100755) needs `bash`, `adb`, `python3`,
`sha256sum`, `tar`, `xz`, and `zstd` on the host. It verifies `sha256.txt`,
checks `bundle/wine-preloader-16k` has 16 KB `PT_LOAD` alignment and installs
it into the extracted `wine/lib/wine/aarch64-unix/wine-preloader` before push,
prints device ground truth first (`uname -a`, `getconf PAGE_SIZE`,
`getprop ro.product.model`, Android SDK and release, `/dev/ntsync` presence),
checks the `.wcp`
RUNPATH `/data/data/com.termux/files/usr/lib` and missing Termux libraries
up front (`libandroid-sysvshm.so`, `libX11.so`, `libXext.so`, `libasound.so`,
`libpulse.so`, FFmpeg/GStreamer, `libc++_shared.so`), and preserves the exact
linker/dlopen stderr instead of ignoring it. It extracts the `.wcp` and
`prefixPack.txz` on the host, copies common ARM64X/i386 PE files into the
prefix, fixes `dosdevices` (`c:`, `z:`), pushes only to
`/data/local/tmp/pocketnt-m3` (never `/sdcard`), imports
`m3-box64-wow64.reg`, and runs `hello_x64.exe` and `hello_i386.exe` headless
with `WINEDEBUG=+loaddll`, normalizing CRLF. It strictly asserts exit code 0
plus an exact line `POCKETNT_M3_OK_X64` or `POCKETNT_M3_OK_I386`. The x64 run
uses only the `Wow64\amd64` registry value; `HODLL64` is never set. For i386,
the primary run uses the `Wow64\x86` registry value and retries with the
i386-only `HODLL=wowbox64.dll` fallback only if needed. Full logs are saved
under `build/m3-device-logs/<UTC timestamp>/`. Milestone 3 remains **Blocked**
until a real on-device run produces both markers; no on-device run has been
performed yet.

The app-side staging module `src/m3-bootstrap/` (`libpocketnt_m3_bootstrap.so`)
is gated and host-tested: it extracts the `.wcp` (Zstd + tar) into app-private
storage, validates and copies the Box64 PE DLLs, and validates/copies
`m3-box64-wow64.reg`. `scripts/run-m3-device-smoke.sh` remains the adb runner.
The `wine-preloader` 16 KB rebuild fix and the bootstrap replacement/bypass
fallback are documented in [src/translator/README.md](../src/translator/README.md).
The launch session module `src/m5/launch_session.{h,cpp}`
(`libpocketnt_session.so`, host-tested by `launch_session_check`) wires the
validated M3 launch plan to GPU/compat metadata, DXVK/VKD3D hook env (only
when the DLLs exist in the app-private prefix), GPU-keyed shader cache path,
RAM/VRAM caps, audio stub init/teardown, loopback/DNS network state, and
gamepad/trackpad input. Missing bundle/runtime/prefix shows a Setup prompt.
A real `.exe` spawn needs an app-private target passed with the `exe` string
intent extra (`--es exe <app-private path>`), ARM64, and a passing CPU gate;
child output goes to `<data>/m3/run/last-launch.log` and is never faked. This
is compiled/wired only and pending a real ARM64 phone test; Milestone 3 stays
Blocked.

The app manifest declares `INTERNET` and `ACCESS_NETWORK_STATE` for the live
network status in the desktop HUD and future online multiplayer; the loopback
TCP/UDP probe reports localhost DNS/dual-stack state and ephemeral ports, but
no online game networking, external DNS, or TLS runtime code exists yet.

## Upstream watcher

`config/upstreams.json` pins every core component (repo, tag, verified 40-char
SHA or null, license, milestone, channel) plus advisory entries for Mesa
26.3.3/27.0-devel (Turnip/PanVK) and `ntsync-android` (manual tracking) and
`everettjf/PocketNT` (`v0.6.3`, commit `687ea46f9ea19364b6173c3369731743614fa21f`, GPL-3.0, `advisory: true`,
`watch_releases: true`, note `feature-parity reference only — do not copy code`).
`scripts/check-upstreams.py` uses only the Python 3 standard library, reads
the manifest, and checks each non-advisory repo against GitHub Releases
(`GITHUB_TOKEN` is used when set); advisory entries with `watch_releases` are
checked for new releases (`ADVISORY_UPDATE`/`ADVISORY_UP_TO_DATE`) and manual
advisory entries stay `ADVISORY`. It prints a Markdown table, or JSON with
`--json`; it writes `has_updates`, `has_check_failures`, and `update_count` to
`GITHUB_OUTPUT`. API/network errors are logged as exact HTTP errors and shown
as `CHECK_FAILED`, never as up to date. Exit status is non-zero only for
malformed config. Release notes are classified into priority flags (CPU
translation/dynarec, 16 KB page size, Vulkan/DXVK/VKD3D-Proton, NTSync, frame
pacing, shader cache, networking/online multiplayer, controller/USB/Bluetooth)
with up to 5 highlight lines (<=160 chars) in `priority_flags`/
`priority_highlights`.

```sh
python3 scripts/check-upstreams.py
python3 scripts/check-upstreams.py --json
```

`.github/workflows/upstream-watch.yml` runs every Monday 12:00 UTC and on
`workflow_dispatch` with `contents: read` and `issues: write`. When updates
exist, it creates or updates one open issue titled `Upstream Component Updates
Available` with the `upstream-update` label, old vs new tags, release links,
priority release-note highlights, and a checklist (bump pin -> run 4/4 CI +
16 KB alignment + M3 smoke -> human merge only if green). When all entries are
up to date, it does nothing. It never commits, merges, or pushes; auto-merge
is forbidden. PocketNT stays advisory-only (zero copied GPL-3.0 code).

## Real-device probe (manual)

```sh
adb push build/apk/pocketnt_probe /data/local/tmp/pocketnt_probe
adb push build/apk/native/libpocketnt_gpu_vk.so /data/local/tmp/libpocketnt_gpu_vk.so
adb shell chmod 755 /data/local/tmp/pocketnt_probe
adb shell "LD_LIBRARY_PATH=/data/local/tmp /data/local/tmp/pocketnt_probe"
```

`build/apk/native/libpocketnt_gpu_vk.so` is the `arm64-v8a` library. The probe
prints `PocketNT arch`, `PocketNT cpu`, `PocketNT turnip`, `PocketNT audio`,
`PocketNT net`, `PocketNT vk`, `PocketNT triangle`, and
`PocketNT report: {...}` lines. The `PocketNT cpu:`
line reports the runtime CPU feature gate: `abi=ARM64 gate=pass|blocked
hwcap=0x... fp=0|1 crc32=0|1 missing="..."` on an arm64 device, or `gate=n/a`
on `x86_64`. The gate checks ARMv8.0-A with FEAT_FP and FEAT_CRC32 from
`AT_HWCAP`.

## Pulling the JSON device report from a phone

With a phone connected over adb and the `arm64-v8a` build present in
`build/apk`, run:

```sh
./scripts/pull-device-report.sh                 # writes build/device-report.json
./scripts/pull-device-report.sh build/s26plus.json
```

The script pushes `build/apk/pocketnt_probe` and
`build/apk/native/libpocketnt_gpu_vk.so` to `/data/local/tmp`, runs the probe,
extracts the `PocketNT report:` JSON line, validates it with
`tests/device_report_schema.py`, and writes the JSON file plus a raw probe log
(`<out>.log`). `ANDROID_SERIAL` selects one device when several are attached.
The schema fields are listed in [STATUS.md](STATUS.md#device-report-json).

## Mars / Termux S22 runner (manual)

`scripts/mars-master.sh` runs the Mars readiness checks: git hygiene (`HEAD`
matches `origin/main`, clean tree), page size and Vulkan ICD probe, PE router
guard plus optional test EXEs, the gate summary, and the checklist update.
`scripts/run-mars-master.sh` is a thin wrapper for the same script. Termux on a
Galaxy S22 uses the Turnip ICD from `mesa-vulkan-icd-freedreno`; all listed
packages are in the Termux main repo. When a device gate passes, the script
atomically updates items 1, 5, or 11 in
`docs/pocketnt-game-readiness-checklist.json` and stages only that file
(`MARS_AUTO_STAGE=0` disables the stage step). It never commits. A rerun allows
the auto-staged checklist change; other dirty files still fail the hygiene
check.

`scripts/mars-finish.sh` runs the S22 finish sequence in one report
(`logs/mars-finish-<timestamp>.log`) with six sections: (1) repo parity,
hygiene audit (a leftover `fix-hidden-failures.sh` fails the run, HEAD and
dirty-tree changes are reported) and the v0.3.2-alpha APK SHA-256 check;
(2) script modes, syntax, JSON and repo smoke checks (host checks; a missing
host tool such as `cmake` prints `FAILED` and does not stop the device gates);
(3) page size and Vulkan ICD probe; (4) the PE router guard (exit 1 with no
exe), real ARM64/x64/i386 test EXE checks (`MARS_TEST_ARM64_EXE`,
`MARS_TEST_X64_EXE`, `MARS_TEST_I386_EXE`), and the `scripts/m3-termux-run.sh`
run; (5) gate evaluation; and (6) an atomic checklist update. Items 1, 5, and
11 set `checked: true` only when their gates pass in that run: item 1 needs
`PAGESIZE=16384` and a readable non-empty ICD JSON; item 5 needs an ICD JSON,
`VK_ICD_FILENAMES`/`VK_DRIVER_FILES` files that exist and are non-empty, and
the M3 proof; item 11 needs router guard exit 1, a real ARM64 EXE that exits 0
with `MARS_TEST_ARM64_EXPECT` in its stdout, and the M3 proof. The M3 proof
needs runner exit 0 and `POCKETNT_M3_OK_X64` / `POCKETNT_M3_OK_I386` in the
runner's own `hello_x64.log` / `hello_i386.log` files (found through its
`Logs:` line); markers copied to stdout do not count. Item 12 is not changed
by this script; the APK checksum is reported only (`APK_SHA_OK`). Overrides:
`MARS_TEST_ARM64_EXE`, `MARS_TEST_X64_EXE`, `MARS_TEST_I386_EXE`,
`MARS_TEST_ARM64_EXPECT`, `POCKETNT_ARM64_BIN`, `MARS_BOX64_BIN`,
`MARS_WINE_BIN`, `MARS_VK_ICD_DIR`, `MARS_RUN_M3=0`, `POCKETNT_APK_PATH`,
`POCKETNT_LOG_DIR`, and `POCKETNT_CHECKLIST_FILE`. The script never stages,
commits, pushes or tags changes.

`scripts/mars-agent-complete.sh` wraps the finish run: repo and script hygiene
(`tests/ci-check.sh modes`, `bash -n scripts/mars-finish.sh`), the v0.3.2-alpha
APK checksum, `scripts/mars-finish.sh` with the same log dir, checklist, and
APK path, an optional external coding-agent pass for unchecked items
(`MARS_AGENT_CMD`, for example `codex exec`; skipped by default), an M3 marker
grep under `~/pocketnt-m3/logs`, and an optional commit of the checklist
(`MARS_AUTO_COMMIT_CHECKLIST=1`; commits only the checklist change and skips
it when the checklist is outside the repo). The script never fakes device
logs: items 1, 5, and 11 stay unchecked until the S22 gates pass.

```sh
POCKETNT_APK_PATH="$HOME/pocketnt-lab-v0.3.2-alpha-arm64-v8a-prerelease.apk" \
  MARS_AUTO_COMMIT_CHECKLIST=1 bash ./scripts/mars-agent-complete.sh
MARS_AGENT_CMD='codex exec' bash ./scripts/mars-agent-complete.sh
```

`scripts/mars-pocketnt-all.sh` is the full Mars runner. It checks git sync,
APK SHA-256, all script modes and syntax, host smoke checks, and JSON files.
It then probes page size and Vulkan ICD dirs, runs the router guard and
optional real EXE checks (`MARS_TEST_ARM64_EXE`, `MARS_TEST_ARM64_EXPECT`,
`MARS_TEST_X64_EXE`, `MARS_TEST_I386_EXE`), runs the M3 Termux runner (skip
with `MARS_RUN_M3=0`, add `--no-gui` with `MARS_M3_NO_GUI=1`), and verifies
the `hello_x64.log` / `hello_i386.log` markers in the newest log dir under
`~/pocketnt-m3/logs`. It updates checklist items 1, 5, and 11 atomically only
when their gates pass. `MARS_AUTO_STAGE=1` stages the checklist; 
`MARS_AUTO_COMMIT=1` commits the checklist only when it changed. It never
fakes device logs.

```sh
MARS_AUTO_STAGE=1 bash ./scripts/mars-pocketnt-all.sh
MARS_RUN_M3=0 MARS_M3_NO_GUI=1 bash ./scripts/mars-pocketnt-all.sh
```

`scripts/mars-pocketnt-everything.sh` is the combined runner. It does the
same git, APK, hygiene, smoke, JSON, page-size, ICD, router, M3, and gate
checks, then runs an optional coding-agent pass only for unchecked checklist
items 2-4 and 6-10 (`MARS_AGENT_CMD`; the prompt forbids faking S22 logs and
forbids touching items 1, 5, and 11). It updates checklist items 1, 5, and 11
and adds the APK note to item 12 only when the checks pass. When a hardware
gate passes, it also writes a dated `mars-status` snapshot block into
`docs/STATUS.md`. `MARS_AUTO_STAGE=1` stages only the changed checklist/status
files; `MARS_AUTO_COMMIT=1` commits only those files. It never pushes, tags,
or releases.

```sh
MARS_RUN_M3=0 MARS_M3_NO_GUI=1 MARS_AUTO_STAGE=1 bash ./scripts/mars-pocketnt-everything.sh
MARS_AGENT_CMD='codex exec' bash ./scripts/mars-pocketnt-everything.sh
```

`scripts/mars-pocketnt-agent-master.sh` is the complete master controller
(`logs/mars-agent-master-<timestamp>.log`). Its eight sections: (1) git sync,
hygiene, file presence and the APK SHA-256; (2) script modes, syntax, smoke
and JSON checks; (3) page size and Vulkan ICD probe (a freedreno ICD is picked
automatically when `VK_ICD_FILENAMES` and `VK_DRIVER_FILES` are unset); (4)
router guard, optional stdout-only capture of `MARS_TEST_ARM64_EXPECT`, and
ARM64/x64/i386 EXE checks (stdout only is matched, stderr does not count);
(5) the M3 runner and marker check (runner exit 0 plus `POCKETNT_M3_OK_X64` /
`POCKETNT_M3_OK_I386` in the run's `hello_x64.log` / `hello_i386.log`, found
through its `Logs:` line or the newest dir under `~/pocketnt-m3/logs`, also
set with `POCKETNT_M3_DIR`); (6) the optional coding-agent pass for unchecked
items 2-4 and 6-10 (`MARS_AGENT_CMD`); (7) gates and atomic updates: items 1,
5, and 11 are set only when their gates pass, item 12 is not changed, the APK
checksum is reported only, a 12-item audit prints
`CHECKLIST_AUDIT checked=X/12 open=...`, and a dated `mars-status` snapshot
is written to `docs/STATUS.md` when a hardware gate passes; (8) selective
diff and safe git gates. `MARS_AUTO_STAGE=1` stages and `MARS_AUTO_COMMIT=1`
commits only the changed checklist/status files. `MARS_AUTO_PUSH=1` pushes
`origin main` only on branch `main` and only when no checklist/status change
is left uncommitted. `MARS_RELEASE_TAG=<tag>` creates an annotated tag only
when all 12 items are checked (or `MARS_ALLOW_PARTIAL_TAG=1`), no
checklist/status change is uncommitted, and `HEAD` equals `origin/main`; the
tag is pushed only when the push gate succeeded. It never fakes device logs.

```sh
pkg install -y git python vulkan-loader-generic vulkan-tools mesa-vulkan-icd-freedreno
git clone https://github.com/jayday55654/pocketnt-lab.git "$HOME/pocketnt-lab-main"
cd "$HOME/pocketnt-lab-main"
python3 - <<'PY'
import os, struct
for name, machine in (("test-arm64.exe", 0xAA64), ("test-x64.exe", 0x8664)):
    data = bytearray(128)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 0x3C, 0x40)
    data[0x40:0x44] = b"PE\0\0"
    struct.pack_into("<H", data, 0x44, machine)
    path = os.path.expanduser("~/" + name)
    open(path, "wb").write(data)
    os.chmod(path, 0o755)
PY
export VK_ICD_FILENAMES="$PREFIX/share/vulkan/icd.d/freedreno_icd.aarch64.json"
export MARS_VK_ICD_DIR="$PREFIX/share/vulkan/icd.d"
export MARS_TEST_ARM64_EXE="$HOME/test-arm64.exe"
export MARS_TEST_X64_EXE="$HOME/test-x64.exe"
test -f "$VK_ICD_FILENAMES"
vulkaninfo --summary
./scripts/mars-master.sh
```

Expected gates on the S22 (4 KB page kernel): `item5_icd_env=1` when the
freedreno JSON exists; `item1_16kb_icd=0` on 4 KB pages (it needs `PAGESIZE`
16384 and a readable ICD JSON); `item11_real_arm64=0` until a real ARM64
runner runs a real test EXE with exit 0 and prints `MARS_TEST_ARM64_EXPECT`.
A passing gate sets `checked: true` for that item only and appends the report
path to its `sublines`. If no gate passes, the checklist is unchanged and the
log prints `CHECKLIST_SKIPPED`.
For the small test stubs, `ARM64_EXE EXIT=2` means `POCKETNT_ARM64_BIN` is
missing and `X64_EXE EXIT=3` means box64/wine is missing; neither is a pass
claim. `MARS_TEST_ARM64_EXPECT` is unset by default and the stub run stays 0.
A real ARM64 proof sets `POCKETNT_ARM64_BIN`, `MARS_TEST_ARM64_EXE`, and
`MARS_TEST_ARM64_EXPECT` to the expected stdout text from the runner. The router
sends ARM64/ARM64EC/ARM64X PEs to the ARM64 engine and plain x64/x86 PEs to
Wine+Box64.

## S22 M3 shortest path: Termux-native runner (`scripts/m3-termux-run.sh`)

The full step-by-step plan is in [M3-SHORTEST-PATH.md](M3-SHORTEST-PATH.md).
On the Galaxy S22 inside Termux (with the Termux:X11 app installed):

```sh
pkg install -y git python curl tar zstd xz-utils clang lld llvm-mingw-w64 x11-repo
pkg install -y libx11 libxext termux-x11-nightly libc++
cd pocketnt-lab && git checkout v0.3.2-alpha
./scripts/m3-termux-run.sh            # add --no-gui to skip Notepad
```

The runner is self-contained (no PC, no adb, no root): pinned SHA-256 runtime
downloads, `.wcp` + `prefixPack.txz` extraction, prefix staging, pinned-source
`libandroid-sysvshm.so` build, LLVM-MinGW `hello_x64.exe` / `hello_i386.exe`
compilation, `wine reg import`, strict marker assertions
(`POCKETNT_M3_OK_X64`, `POCKETNT_M3_OK_I386`), then `termux-x11 :0` and
`wine notepad.exe`. Logs stay in `~/pocketnt-m3/logs/<timestamp>/`. This
runner has not been executed on a phone yet; Milestone 3 stays Blocked until
real S22 logs show both markers.

## Milestone 3 spike evidence (historical)

## Superseded: standalone Bionic Bin/FEX spike (2026-12-31)

Status: **Superseded** by the Wine ARM64EC + new WoW64 contract in [STATUS.md](STATUS.md). Closed.
No FEX code, shim, or patch is committed. All spike files stay in ignored
`build/` (including `build/m3-logs/`, `build/fex-src`, shims, patches).

A build-only spike ran in ignored `build/`; it added no FEX code to the repo
and was never run on a device.

- Pin: FEX-Emu `FEX-2612.1` (`89de358992ff7d14a789010f320d067866d9697d`).
- NDK r27c (`arm64-v8a`, `android-29`, Clang 18.0.3) configure exited 1:
  `CMakeLists.txt:94`: `Unsupported system type Android` (FEX accepts only
  `WIN32` or `Linux`).
- With local ignored shims, `Bin/FEX` linked as an `arm64-v8a` PIE executable
  (4,926,240 bytes) but was never run. Local blockers: bionic header gaps,
  `std::atomic_ref` missing in NDK r27c libc++, glibc allocator hooks, and
  `-Wl,-z,max-page-size=16384` needed for 16 KB LOAD alignment.
- 4 KB host pages: `FEXCore/include/FEXCore/Utils/TypeDefines.h:9` has
  `FEX_PAGE_SIZE = 4096` ("FEX assumes an operating page size of 4096").
  `GuestMmap`/`GuestMprotect`, JIT guard page, call-ret stacks, fault page,
  alt stack, SBRK guard, and VDSO use 4 KB units. `FEXServer` + x86_64 rootfs
  are required at run time. Old details are in git history and ignored
  `build/m3-logs/`.

## Milestone 3 spike: Box64 v0.4.6 and FEX PE DLLs (2026-12-31)

Time-boxed spike in ignored `build/`. No vendor binary, DLL, shim, or patch
was committed. No translator DLL was built, because the required toolchains
are absent. Nothing here claims execution succeeded.

### Host inventory

- Host: Linux `x86_64`, Ubuntu 24.04.5 LTS, kernel `7.0.0-38-generic`.
- LLVM/clang: none (`clang`, `clang++`, `llvm-config` absent; no
  clang/llvm/mingw deb packages).
- MinGW: no `arm64ec-w64-mingw32-*`, `aarch64-w64-mingw32-*`,
  `x86_64-w64-mingw32-*`, `i686-w64-mingw32-*`, or LLVM-MinGW.
- NDK r27c at `build/m3-tools/android-ndk-r27c` (`Pkg.Revision =
  27.2.12479018`), clang 18.0.3, host target `x86_64-unknown-linux-gnu`.
- Tools: CMake 4.5.2, Ninja 1.13.2 in `build/m3-tools/venv/bin` (not default
  `PATH`); no `meson`; GCC 13.3.0, Python 3.12.3, Git 2.43.0; 27 GB free.

### Box64 v0.4.6 pin and PE DLL build

- Tag `v0.4.6` (`https://github.com/ptitSeb/box64`) resolves to commit
  `585183f5d39a8d19a62ca65f8f7ac8d5acda6703` (lightweight tag, message
  "Bumped to v0.4.6", 2026-12-30; `git ls-remote ... refs/tags/v0.4.6` matches).
  Clone: ignored `build/box64-src`.
- Upstream Wine-on-Linux build (`docs/COMPILE.md:37-43`):
  `cmake -S . -B build-wine -G Ninja -DARM64=ON -DARM_DYNAREC=ON -DNOBOX64=ON -DARM64EC=ON -DWOW64=ON -DCMAKE_BUILD_TYPE=Release`
  then `cmake --build build-wine --target box64ec wowbox64`.
  `-DWOW64=ON` builds `.../wowbox64-build/wowbox64.dll` (i386);
  `-DARM64EC=ON` builds `.../box64ec-build/box64ec.dll` (x64)
  (`docs/COMPILE.md:43`).
- CMake: `CMakeLists.txt:53-55` options `WOW64`, `ARM64EC`, `WOA`;
  `:1760-1766` `WOA` requires `ARM64EC`/`WOW64`, `WOW64` requires
  `ARM_DYNAREC`; `:1769-1786` ExternalProject `wowbox64` with
  `wine/toolchain_mingw.cmake`; `:1788-1803` ExternalProject `box64ec` with
  `wine/toolchain_mingw_arm64ec.cmake`.
- Toolchains: WoWBox64 (`wine/toolchain_mingw.cmake:6-7`) needs
  `aarch64-w64-mingw32-clang` (C) and `aarch64-w64-mingw32-as` (ASM). Box64EC
  (`wine/toolchain_mingw_arm64ec.cmake:9-14`) needs
  `arm64ec-w64-mingw32-clang`, `-clang++`, `-windres`, `-ar`, `-ranlib`; ASM is
  `arm64ec-w64-mingw32-clang`.
- Upstream CI: WOW64/ARM64EC on `ubuntu-22.04-arm`
  (`.github/workflows/release.yml:91-105`) with LLVM-MinGW
  `llvm-mingw-20260616-ucrt-ubuntu-22.04-aarch64` (`release.yml:201-208`);
  `docs/COMPILE.md:57-65` uses the same AArch64-hosted tarball; `:70-91` gives
  `-DWOA=ON` (PE machine: Box64EC `IMAGE_FILE_MACHINE_ARM64EC`, WOWBox64
  `IMAGE_FILE_MACHINE_ARM64`).
- Flags: WoWBox64 (`wine/wow64/CMakeLists.txt`): `project(wowbox64 C ASM)`
  (`:2`); dynarec ASM `-mcpu=cortex-a76` (`:57`); ntdll + wow64 import libs
  via `aarch64-w64-mingw32-dlltool` (`:143-167`); defines
  `DYNAREC ARM64 WOW64` (`:170`); `-Wno-inconsistent-dllimport` (`:172`); link
  `-nostdlib -nodefaultlibs -lclang_rt.builtins-aarch64 -Wl,/ignore:4217`
  (`:173-176`); `-Wl,--image-base,0x004c0000` (`:177-179`); output
  `wowbox64.dll` (`:180-184`); post-build `override_wine_builtin.py`
  (`:186-191`). Box64EC (`wine/box64ec/CMakeLists.txt`): defines
  `ARM64 BOX64EC` (+ `DYNAREC`) (`:115`); `-Wno-inconsistent-dllimport`,
  `-Xclang -target-feature -Xclang -sve2` / `-sve` (`:121-124`); ntdll import
  lib via `arm64ec-w64-mingw32-dlltool` (`:128-141`); link
  `-nostdlib -nodefaultlibs -lclang_rt.builtins-aarch64 -Wl,/ignore:4217`
  (`:142-143`); output `box64ec.dll` (`:145-149`); post-build
  `override_wine_builtin.py` (`:151-159`).
- Host attempt (logs in ignored `build/m3-logs/`): configure exited 0 (CMake
  4.5.2/Ninja, CMP0225 warnings only). Build target `box64ec wowbox64` exited
  1: Box64EC cannot find `arm64ec-w64-mingw32-clang` (C/ASM); WoWBox64 cannot
  find `aarch64-w64-mingw32-clang` (C) and `aarch64-w64-mingw32-as` (ASM).
  Missing: LLVM-MinGW for both triples, host clang/LLVM, ARM64 host or
  AArch64-hosted LLVM-MinGW. No DLL built or run.

### Box64 v0.4.6 page-size handling (source evidence)

- Linux executable: `box64_pagesize = sysconf(_SC_PAGESIZE)` at
  `src/core.c:849-852` (fallback 4096; same at `libbox64/src/libbox64.c:115-117`).
  `src/include/debug.h:16-21` defines `X86_PAGE_SIZE 4096ULL` and
  `ALIGN`/`ALIGN_DOWN` from `box64_pagesize`.
- v0.4.6 non-4K work (`docs/CHANGELOG.md:7,18,23`): "Big improvements to
  non-4K pagesize handing, allowing Steam & many other games to run as-is on
  16k pagesize for example"; "ELF: Improved non-4k pagesize handling"; "CORE:
  Improved the non-4k pagesize memory tracking".
  - `src/custommem.c:85-88`: guest 4 KB permission trees for hosts with larger
    pages (`memprot_guest`, `memprot_guest_dyn`).
  - `src/custommem.c:2275,2283` return when `box64_pagesize <= X86_PAGE_SIZE`;
    `:2325,2337` use direct `mprotect` when `box64_pagesize == X86_PAGE_SIZE`;
    `:2360,2386` handle multi-guest-page host protection for larger pages.
    Other branches: `src/dynarec/dynarec_native.c:478,696,735-736`;
    `src/custommem.c:3668,3728`; `src/wrapped/wrappedlibc.c:4710,4784`.
  - Release blog (https://box86.org/2026/12/new-box64-v0-4-6-release/):
    "not a proper 4k pagesize emulation ... a series of workaround". Release
    notes say "many other games", not all. Do not claim 100% of 4 KB games
    work on 16 KB.
- PE DLL builds: `wine/box64ec/box64ec_init.c:20` and
  `wine/wow64/wowbox64.c:35` define `uintptr_t box64_pagesize = 4096;`. No
  `sysconf` call exists in `wine/`. `box64_pagesize` stays 4096, so the
  `box64_pagesize > X86_PAGE_SIZE` branches in `src/custommem.c` do not run.
  - `wine/common/wrt.c:205-210,231-243`: `GetSystemInfo` takes `dwPageSize`
    and `dwAllocationGranularity` from Wine's `NtQuerySystemInformation`
    (`basic_info->PageSize`), not host `sysconf`.
  - Memory calls use Wine's PE API: `src/os/os_wine.c:227-243` (`mprotect` ->
    `NtProtectVirtualMemory`), `:245-277` (`mmap` -> `NtAllocateVirtualMemory`),
    `:361-381` (WoWBox64 `InternalMmap` via `GetSystemInfo` +
    `NtAllocateVirtualMemoryEx`), `:279-300` (Box64EC dynarec
    `NtAllocateVirtualMemoryEx`, `PAGE_EXECUTE_READWRITE`,
    `MEM_EXTENDED_PARAMETER_EC_CODE`, `STATUS_DYNAMIC_CODE_BLOCKED`).
    `wine/box64ec/box64ec_memory.c:47-50` uses `NtQueryVirtualMemory`.
  - `wine/box64ec/box64ec_callret.c:25-27`: 64 KB guard (`0x10000`) and 64 KB
    commit step because "on 16K or 64K host pages a 4K guard would share a
    host page with the stack"; `:35-36` uses `NtAllocateVirtualMemory`.
- Consequence: Box64EC/WoWBox64 PE DLLs hard-code 4 KB Windows pages and
  delegate host paging to Wine's PE/unix layer. Box64's 16 KB guest-page
  workarounds are active in the Linux `box64` executable path, not the PE DLL
  path. No Wine Android build exists here to prove 16 KB behavior; untested.

### Box64 Android/Bionic findings

- `wine/` in v0.4.6 has no `ANDROID`, `bionic`, or `sysconf` references (grep:
  zero matches). PE DLL code links against Wine's `ntdll` (and `wow64` for
  WoWBox64) import libraries; it does not call bionic libc.
- Box64's Android build path is for the Linux `box64` executable only:
  `.github/workflows/release.yml:185-189` uses NDK r26b
  `aarch64-linux-android31-clang` and `-DANDROID=1 -DARM_DYNAREC=1
  -DBAD_SIGNAL=1`; `CMakeLists.txt:35,306-307`; `docs/COMPILE.md:26` says add
  `-DBAD_SIGNAL=ON` on a mixed Android kernel. WOW64/ARM64EC jobs use
  `ubuntu-22.04-arm` + LLVM-MinGW (`release.yml:91-105,201-208`), not NDK.
- Open gaps: no Wine ARM64EC/Android build to load these DLLs; Wine's bionic
  Unix layer must handle 4 KB Windows pages and protection changes on a 16 KB
  host; Box64EC dynarec allocates JIT memory as `PAGE_EXECUTE_READWRITE`
  (`src/os/os_wine.c:280-299`) and Android SELinux/W^X is unverified; the PE
  DLLs have no runtime `sysconf(_SC_PAGESIZE)` gate (gate belongs in the
  app/Wine Unix layer).

### FEX PE DLL toolchain check

- Pin `FEX-2612.1` (`89de358992ff7d14a789010f320d067866d9697d`), ignored
  `build/fex-src`. FEX assumes 4 KB host pages:
  `FEXCore/include/FEXCore/Utils/TypeDefines.h:6-9` ("FEX assumes an operating
  page size of 4096"; `FEX_PAGE_SIZE = 4096`). Issue #3496 stands. FEX PE DLLs
  are the 4 KB-kernel backend only; 16 KB kernels route to Box64EC/WoWBox64.
- Windows targets build only with `MINGW` (`Source/CMakeLists.txt:9-11`).
  `Source/Windows/CMakeLists.txt:31-35` selects ARM64EC or WOW64 by
  `ARCHITECTURE_arm64ec` / `ARCHITECTURE_arm64`.
  - `Source/Windows/ARM64EC/CMakeLists.txt:1-26` builds `libarm64ecfex.dll`
    (`Module.cpp`, `Module.S`, `libarm64ecfex.def`, FEXCore); links `ntdll_ex`
    and common libs; flags `-static -nostdlib -nostartfiles -nodefaultlibs
    -lc++ -lc++abi -lunwind`.
  - `Source/Windows/WOW64/CMakeLists.txt:1-26` builds `libwow64fex.dll`
    (`Module.cpp`, `libwow64fex.def`, FEXCore); links `wow64_ex` + `ntdll_ex`;
    same flags.
  - `Source/Windows/CMakeLists.txt:14-19` post-build `patch_library_wine`
    writes `wine_builtin.bin` (32 bytes at offset 64) into both DLLs;
    `Source/Windows/UnixLib/CMakeLists.txt:6-14` builds host-compiled
    `libwow64fex.so` and `libarm64ecfex.so`.
- Toolchain: `Data/CMake/toolchain_mingw.cmake:1-23` sets Windows system and
  `${MINGW_TRIPLE}-clang`, `-clang++`, `-ar`, `-windres`, `-dlltool`.
  `.github/workflows/wine_build/action.yml:17-27`: `target=wow64` uses
  `MINGW_TRIPLE=aarch64-w64-mingw32`; `target=arm64ec` uses
  `MINGW_TRIPLE=arm64ec-w64-mingw32`; both use
  `-DMINGW_TRIPLE=${_cc}-w64-mingw32 -DCMAKE_INSTALL_LIBDIR=/usr/lib/wine/aarch64-windows -G Ninja -DENABLE_LTO=False -DENABLE_JEMALLOC_GLIBC_ALLOC=False -DBUILD_TESTING=False -DTUNE_ARCH=generic -DTUNE_CPU=none -DRANGES_NATIVE=OFF`.
  Outputs: `install/usr/lib/wine/aarch64-windows/lib*.dll` and
  `install/usr/lib/wine/aarch64-unix/lib*.so`
  (`.github/workflows/wine_dll_artifacts.yml:16,37-52`).
- CI runners are self-hosted ARM64 (`wine_dll_artifacts.yml:16`;
  `mingw_build.yml:19`). FEX rejects GCC and MSVC (`CMakeLists.txt:102-105`);
  x86_64 Linux hosts need `ENABLE_X86_HOST_DEBUG=ON`, CI-only (`:119-126`).
- `HODLL`/`HODLL64`: no references in this FEX tree pin (grep: zero matches);
  HODLL64/HODLL loading is on the Wine side, not this repo.
- Host configure (logs in ignored `build/m3-logs/`): both exited 1. ARM64EC
  (`-DMINGW_TRIPLE=arm64ec-w64-mingw32`): missing `arm64ec-w64-mingw32-clang`,
  `arm64ec-w64-mingw32-clang++`, ASM compiler. WOW64
  (`-DMINGW_TRIPLE=aarch64-w64-mingw32`): missing `aarch64-w64-mingw32-clang`,
  `aarch64-w64-mingw32-clang++`, ASM compiler. Missing: LLVM-MinGW for both
  triples on an ARM64 host (host is x86_64, no clang/LLVM-MinGW). Nothing
  built or run.
