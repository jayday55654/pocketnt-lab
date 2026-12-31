# Project Status

Audit date: 2026-12-31. Remote: https://github.com/jayday55654/pocketnt-lab,
default branch `main`.

## Milestones

| Milestone | Scope | Status | Evidence |
| --- | --- | --- | --- |
| 1 | Vulkan capability prober, CPU/page-size check, offscreen triangle | Done | CI green on `main` |
| 2 | Universal Vulkan ICD loader and fallback tests | Done | CI run `52925007661` on commit `00b7a6a3`: `verify`, `android`, `emulator`, `emulator-16k` all green |
| 3 | CPU and runtime boundary (FEX-Emu) | Blocked | FEX-Emu `FEX-2612.1` (`89de358992ff7d14a789010f320d067866d9697d`) fails Android CMake configure at `CMakeLists.txt:94`. Runtime CPU feature gate added and host-tested (`cpu_gate_check`). No FEX code, console test, or 16 KB arm64 run yet. No stubs. |
| 4 | DXVK Windows PE DLLs, BCn fallback, caps | Not started | No DXVK/D3D11 code or BCn fallback yet |
| 5 | Oboe audio and controller/touch input | Not started | No audio or input code yet |

Milestone 3 is blocked by upstream FEX-Emu (see "Milestone 3 blocker" below).
`src/translator/` holds notes only and `drivers/` and `patches/` do not exist
yet. Milestones 4 and 5 are not started. Nothing in this repo claims
Milestones 3 to 5 are complete, and there are no FEX-Emu stubs or
placeholders. The runtime CPU feature gate in `src/cpu-gate/` is independent
of FEX and does not make Milestone 3 complete.

## What Milestone 2 does

- Detects the GPU family at runtime from system properties
  (`ro.hardware.vulkan`, `ro.hardware`, `ro.board.platform`,
  `ro.soc.manufacturer`). No phone model is hardcoded.
- Tries drivers in this order:
  - Adreno: optional Turnip ZIP, system Vulkan, vendor HALs, SwiftShader.
  - Mali, Xclipse, PowerVR, unknown: system Vulkan, vendor HALs, SwiftShader.
  - Emulator SwiftShader: SwiftShader HAL, system Vulkan.
  - PanVK is never auto-selected. Use `POCKETNT_VK_PROVIDER=panvk` or
    `POCKETNT_VK_ICD` to opt in.
- Extracts a user Turnip ZIP only into the app-private internal data dir
  (`<internal>/turnip/driver/`) and loads it through libadrenotools and
  liblinkernsbypass on `arm64-v8a`.
- Rejects custom ICDs on shared storage (`/sdcard`, `/storage`, `/mnt`,
  `/media`, `/data/media`) and non-16 KB-aligned ELF files. Any load or init
  error records a `fallback_reason` and continues to the next driver.
- Reports driver, vendor, API version, page size, ABI, BCn, external memory fd,
  dma_buf, GPL, `VK_KHR_android_surface`, single-process/cross-process flags,
  and fallback reason in the app UI and logcat.
- Single-process rendering is gated on `VK_KHR_surface`,
  `VK_KHR_android_surface`, and a graphics queue. External memory fd and
  dma_buf are required only for cross-process sharing.

## Pinned upstream versions

| Component | Pin | Status |
| --- | --- | --- |
| libadrenotools | `8fae8ce254dfc1344527e05301e43f37dea2df80` | Used by `arm64-v8a` build (FetchContent in `CMakeLists.txt`). Upstream HEAD on 2026-12-31. |
| liblinkernsbypass | `aa3975893d83ef1bc84c321ec60c65fbf1287887` | Pulled by libadrenotools as a submodule. Upstream HEAD on 2026-12-31. |
| FEX-Emu | `FEX-2612.1` (`89de358992ff7d14a789010f320d067866d9697d`) | Tried for Milestone 3. Blocked: Android configure fails at `CMakeLists.txt:94`. Not integrated. |
| DXVK | `v2.7.1` (`c3dd74be6baec53786d4e064a572185b70347a17`) | Planned for Milestone 4. Not integrated. |

Known upstream constraints to check at the start of Milestone 3 and 4:

- FEX-Emu: the pinned build rejects Android as a CMake system name before it
  compiles any code, and FEX assumes 4 KB host pages. Milestone 3 is blocked;
  see "Milestone 3 blocker" below. No fake stubs are added.
- DXVK: newest upstream release is `v3.2.1` (2026-12-08). The planned `v2.7.1`
  pin matches the Vulkan 1.3 / Wine 8.14+ target. Re-check at Milestone 4.

## Milestone 3 blocker

Status: blocked. No FEX-Emu code or x86_64 console binary test is in this
repo. The runtime CPU feature gate is present (see below), but no FEX run uses
it yet. No fake stubs are added.

- Pin: FEX-Emu `FEX-2612.1`, commit
  `89de358992ff7d14a789010f320d067866d9697d` (upstream HEAD on 2026-12-31).
- Build attempt: NDK r27c (`arm64-v8a`, `android-29`, Clang 18.0.3), CMake 4.5.2,
  Ninja. Configure command:

  ```sh
  cmake -S build/fex-src -B build/fex-build-arm64 -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=$PWD/build/m3-tools/android-ndk-r27c/build/cmake/android.toolchain.cmake \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 \
    -DBUILD_TESTING=OFF -DBUILD_THUNKS=OFF -DBUILD_FEXCONFIG=OFF -DENABLE_LTO=OFF
  ```

- Exact error (configure exited with code 1):

  ```
  CMake Error at CMakeLists.txt:94 (message):
    Unsupported system type Android.  FEX only supports Linux and Windows.  If
    you believe this is in error, file an issue.
  ```

- Cause: the NDK toolchain sets `CMAKE_SYSTEM_NAME` to `Android`. FEX accepts
  only `WIN32` or `Linux` (`CMakeLists.txt:94`).
- 16 KB page risk: FEX hard-codes a 4 KB host page size.
  `FEXCore/include/FEXCore/Utils/TypeDefines.h:9` has
  `constexpr size_t FEX_PAGE_SIZE = 4096;` ("FEX assumes an operating page size
  of 4096"). This was not tested because configure stops first.
- ARMv8.0 is not the blocker. FEX needs ARMv8.0-A with FEAT_FP and FEAT_CRC32,
  and its build adds `-march=armv8-a+crc` for arm64.
- Glibc assumptions: FEX defaults to glibc allocator hooks
  (`External/jemalloc_glibc`) and a `binfmt_misc` install. Android uses bionic.

Checked on the same NDK r27c toolchain:

- Our own `arm64-v8a` build passes the 16 KB check:
  `./tests/ci-check.sh so-align build/m3-android` reports
  `16 KB LOAD alignment check ok: 6 libraries`, all with `0x4000` LOAD
  alignment.
- `aarch64-linux-android29-clang -march=armv8-a+crc` compiles an ELF64 AArch64
  object.

The configure log was in the ignored `build/m3-logs/` directory and is not
committed. The error text above is copied from that log.

### Runtime CPU feature gate (independent of FEX)

`src/cpu-gate/cpu_gate.{h,cpp}` is a real runtime check for the translator CPU
requirements in FEX-Emu `Readme.md`: ARMv8.0-A with FEAT_FP and FEAT_CRC32.
It does not build or run FEX and does not unblock Milestone 3.

- On `arm64-v8a`, `pocketnt_cpu_gate_query()` reads `AT_HWCAP` with
  `getauxval` and checks `HWCAP_FP` (bit 0) and `HWCAP_CRC32` (bit 7). The
  AArch64 baseline is ARMv8.0-A.
- Result is `pass` (both bits set), `blocked` (bit missing, listed in
  `missing`), or `n/a` (non-arm64 ABI; never reported as pass).
- The app shows it in the CPU line (`CPU: ARM64 64-BIT  GATE: PASS|BLOCKED` or
  `GATE: N/A` on non-arm64), logs
  `cpu: abi=... gate=... hwcap=... fp=... crc32=... missing="..."` to logcat,
  and adds `cpu_gate=...` to the caps line. `pocketnt_probe` prints a
  `PocketNT cpu:` line.
- Host test `cpu_gate_check` covers pass, missing FEAT_FP, missing FEAT_CRC32,
  both missing, and non-arm64 (`n/a`) with synthetic HWCAP values.
- On the `x86_64` emulator CI the gate reports `n/a` and CI asserts the
  `PocketNT cpu:` line. No arm64 16 KB run has tested the gate yet, so
  Milestone 3 stays blocked.

## Environment variables

| Variable | Use |
| --- | --- |
| `POCKETNT_VK_PROVIDER` | `auto`, `turnip`, `panvk`, `xclipse`, `powervr`, `system` |
| `POCKETNT_VK_ICD` | Explicit custom ICD path (strict 16 KB ELF check) |
| `POCKETNT_TURNIP_ZIP` | Explicit Turnip ZIP path (probe tests) |
| `POCKETNT_DATA_DIR` | App-private data dir (probe tests) |
| `POCKETNT_GPU_FAMILY` | Host test override: `adreno`, `mali`, `xclipse`, `powervr`, `swiftshader` |
| `POCKETNT_HOOK_DIR` | Override hook library dir for the Turnip loader |

## CI vs. real-device test gaps

CI runs on GitHub-hosted `ubuntu-latest` with Android 35 `x86_64` emulator
images. It uses SwiftShader (CPU Vulkan), not a phone GPU.

CI-verified:

- Host `ctest`: `vk_host_check` (ELF alignment, blocked paths, corrupt file),
  `icd_loader_check` (provider order per GPU family, Turnip ZIP rejection,
  host fallback), and `cpu_gate_check` (CPU gate pass, blocked, and non-arm64
  cases).
- `arm64-v8a` build with NDK r27c; every `.so` has 16 KB LOAD alignment; the
  Turnip hooks `libmain_hook.so` and `libhook_impl.so` are packaged in the APK.
- App library size (74,728 B on `arm64-v8a`, limit 102,400 B) and no libc++
  dependency; APK icon resources.
- Emulator runs on 4 KB and 16 KB page images: status line, `PocketNT cpu:`
  gate line, `screen.png` pixel check, 10 s alive check, SwiftShader triangle
  (`colored=13778`), and five negative fallback cases (corrupt ICD, failed ICD
  negotiation, 4 KB ICD, `/sdcard` ICD, corrupt Turnip ZIP).

Needs a real phone:

- Adreno stock Vulkan driver and a real Turnip ZIP loaded through
  libadrenotools/liblinkernsbypass (KGSL mapping and hooks).
- Mali, Xclipse, and PowerVR system Vulkan drivers, and PanVK opt-in.
- Real hardware capability values: driver/vendor strings, vendor ID, device ID,
  API version, `android_surface=1` on a hardware driver (SwiftShader reports 0),
  external memory fd, dma_buf, GPL, hardware BCn.
- On-screen app look and touch behavior on a real panel.
- Thermal, suspend/resume, and long-run stability.
- Milestones 3 to 5 features (FEX-Emu, DXVK, BCn fallback, Oboe audio, input).
  Milestone 3 is blocked on upstream FEX-Emu Android support.
