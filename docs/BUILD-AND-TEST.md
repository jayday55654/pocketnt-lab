# Build and Test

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

`scripts/build-apk.sh` builds the native targets, stages `lib/<abi>/*.so`, runs
`aapt2`, `zipalign -P 16`, and `apksigner` with a debug keystore generated inside
the build directory. Build outputs are ignored by git.

`tests/ci-check.sh` checks:

```sh
./tests/ci-check.sh modes                              # every .sh is 100755
./tests/ci-check.sh so-align build/android             # 16 KB LOAD alignment
./tests/ci-check.sh app-lib build/apk/native/libpocketnt_app.so  # <= 102400 B, no libc++
./tests/ci-check.sh apk-icon build/apk/pocketnt-lab-debug.apk     # launcher icons present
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
`PocketNT cpu:` gate line (on the `x86_64` emulator the gate reports `n/a`),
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

Artifacts in `build/apk-emu`: `screen.png`, `screen.raw`, `screen-check.log`,
`pocketnt-logcat.txt`, `vk-probe.log`, `vk-probe-negative.log`,
`run-diagnostics.log`.

## CI jobs

`.github/workflows/ci.yml` runs four jobs on push and pull request:

| Job | What it does |
| --- | --- |
| `verify` | `bash -n` on all scripts, `ci-check.sh modes`, `smoke-check.sh`, host CMake build, `ctest` |
| `android` | NDK r27c build (`arm64-v8a`), 16 KB LOAD alignment check, debug APK build, app lib size/no-libc++ check, APK icon check; uploads `pocketnt-lab-debug-apk` |
| `emulator` | Android 35 `google_apis` `x86_64` emulator with SwiftShader, `tests/run-emulator.sh`; uploads `emulator-screen` |
| `emulator-16k` | Android 35 `google_apis_ps16k` `x86_64` emulator with SwiftShader, `tests/run-emulator.sh shim-yes`; uploads `emulator-16k-screen` |

Both emulator artifacts include `screen.png` and the probe logs. CI caches NDK
r27c under `~/android-ndk-r27c` (key `android-ndk-r27c-linux-v1`). Raw build
trees are not uploaded.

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

## Real-device probe (manual)

```sh
adb push build/apk/pocketnt_probe /data/local/tmp/pocketnt_probe
adb push build/apk/native/libpocketnt_gpu_vk.so /data/local/tmp/libpocketnt_gpu_vk.so
adb shell chmod 755 /data/local/tmp/pocketnt_probe
adb shell "LD_LIBRARY_PATH=/data/local/tmp /data/local/tmp/pocketnt_probe"
```

`build/apk/native/libpocketnt_gpu_vk.so` is the `arm64-v8a` library. The probe
prints `PocketNT arch`, `PocketNT cpu`, `PocketNT turnip`, `PocketNT vk`,
`PocketNT triangle`, and `PocketNT report: {...}` lines. The `PocketNT cpu:`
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
