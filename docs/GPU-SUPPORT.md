# GPU Support Matrix

## Auto driver policy

The GPU family is detected at runtime from `ro.hardware.vulkan`, `ro.hardware`,
`ro.board.platform`, and `ro.soc.manufacturer`. Each HAL in the scan dirs is
mapped to a provider slot by file name. No phone model is hardcoded.

| GPU family | Detection keywords | Auto order | Opt-in / notes | Verified |
| --- | --- | --- | --- | --- |
| Adreno (Qualcomm) | `adreno`, `freedreno`, `turnip`, `qcom`, `qualcomm` | Turnip ZIP (if installed), system Vulkan, vendor HALs, SwiftShader | Optional Turnip ZIP through libadrenotools for `arm64-v8a`; `POCKETNT_VK_PROVIDER=turnip` forces Turnip first; `POCKETNT_VK_ICD` sets a custom ICD | Host policy test only. Needs a real phone. |
| Mali (Arm) | `mali`, `panvk`, `panfrost` | system Vulkan, vendor HALs, SwiftShader | PanVK is never auto-selected. `POCKETNT_VK_PROVIDER=panvk` opts in on compatible kernels/builds | Host policy test only. Needs a real phone. |
| Xclipse (Samsung) | `xclipse` | system Vulkan, vendor HALs, SwiftShader | `POCKETNT_VK_PROVIDER=xclipse` selects Xclipse HALs first | Host policy test only. Needs a real phone. |
| PowerVR (Imagination) | `pvr`, `powervr` | system Vulkan, vendor HALs, SwiftShader | `POCKETNT_VK_PROVIDER=powervr` selects PowerVR HALs first | Host policy test only. Needs a real phone. |
| Unknown vendor | no keyword match | system Vulkan, vendor HALs, SwiftShader | Custom ICD with `POCKETNT_VK_ICD` | Host policy test only. |
| Emulator SwiftShader | `ranchu`, `swiftshader`, `goldfish` | SwiftShader HAL, system Vulkan | Used by CI emulators | CI verified on Android 35 `x86_64`, 4 KB and 16 KB pages. |

System Vulkan means `libvulkan.so` from the platform loader. If every candidate
fails, the app shows `NO USABLE VULKAN GPU / SOFTWARE FALLBACK MODE` and prints
the recorded `fallback_reason`. The probe never crashes the app on a bad driver.

`/data/local/tmp/pocketnt/icd` and `POCKETNT_VK_ICD` are dev/probe-only
overrides. The release app uses app-private storage paths only.

## Capability gates in the current build (Milestone 2)

| Capability | Current behavior |
| --- | --- |
| `VK_KHR_surface` + `VK_KHR_android_surface` | Extension support is reported as `android_surface`. When Vulkan is ready, the app renders a triangle on screen with a `VK_KHR_swapchain` swapchain and logs `surface: PASS ...`. If the swapchain fails, it falls back to the CPU status screen. The shared report JSON has a `surface` object (`status`: `pass`, `fail`, or `untested`; `report`; `vk_result`) for the real on-screen result. `vk_result` is the exact `VkResult` name on a Vulkan-call failure, `VK_SUCCESS` on pass, or `none`. The standalone CLI probe has no `ANativeWindow`, so it reports `surface.status=untested` and `requirements.android_surface=untested`. The app logs the same JSON with its real surface result as chunked logcat lines (`PocketNT report:` and `PocketNT report+:`) because logcat truncates long lines. `single_process` requires `android_surface` plus a graphics queue with present support. |
| `VK_KHR_external_memory_fd` | Reported as `extmem_fd`. Required only for cross-process sharing. |
| `VK_EXT_external_memory_dma_buf` | Reported as `dmabuf`. `cross_process` requires fd + dma_buf. Not required for single-process rendering. |
| `VK_EXT_graphics_pipeline_library` | Reported as `gpl`, including the feature bit. Not enabled in any pipeline yet (Milestone 4). |
| BCn texture support | Reported as `bcn` from `textureCompressionBC`. A standalone host-tested software BCn decoder exists for BC1-BC7 (`src/m4/bcn_decode.*`, BC6H/BC7 included); GPU/compat metadata (`src/m4/gpu_compat.*`) exposes the adapter/vendor/driver, 32-bit DxDiag-style VRAM tier, older-Vulkan fallback flags, and 256-color/D3D8/D3D9 flags (zero-copy presentation, D3D9 frame pacing) wired to BCn selection and the memory-budget helper. Not wired into DXVK or the app render path yet (Milestone 4). |
| Persistent shader cache | Standalone host-tested path/hash helper (`src/m4/shader_cache.*`): app-private `<data>/shader-cache/v<format>/<gpu-key16>/<pipeline-sha256>.bin`, version-keyed by driver/GPU. Not wired into rendering yet (Milestone 4). |
| RAM/VRAM cap heuristic | Standalone host-tested heuristic (`src/m4/mem_budget.*`): guest cap 2 GB on 6 GB RAM to 7 GB on 16 GB, VRAM cap 1.5-4 GB, shader cache cap 192-512 MB, reduced by low available RAM. Not wired into rendering yet (Milestone 4). |
| 16 KB ELF check | Every custom ICD and Turnip driver must be ELF64 with all `PT_LOAD` aligned to 16 KB. Vendor HALs must meet the host page size. |
| Runtime CPU feature gate | `src/cpu-gate/`: on `arm64-v8a`, reads `AT_HWCAP` and checks FEAT_FP (`HWCAP_FP`) and FEAT_CRC32 (`HWCAP_CRC32`) for the ARMv8.0-A translator baseline. Reports `pass`, `blocked`, or `n/a` (non-arm64). App shows `CPU: ... GATE: PASS|BLOCKED|N/A` and logs `PocketNT cpu:`. Host-tested with synthetic HWCAP values; independent of the translator. |
| Shared storage block | `/sdcard`, `/storage`, `/mnt`, `/media`, `/data/media`, `..` traversal, and symlinks to blocked paths are rejected before `dlopen`. |

## What is tested where

- Android CI (`android`): `arm64-v8a` build, 16 KB LOAD alignment of every
  `.so` and the `arm64-v8a` `pocketnt_probe` binary, APK zip entry 16 KB
  alignment (`apk-align`), app library size and C++ runtime, and APK launcher
  icon resources.
- Host tests (CI `verify`): provider order for each GPU family, PanVK opt-in
  only, `/sdcard` and `/storage` rejection, 4 KB vs. 16 KB ELF alignment,
  corrupt file and corrupt Turnip ZIP rejection, CPU gate decisions (pass,
  missing FEAT_FP, missing FEAT_CRC32, both missing, non-arm64 `n/a`), the
  JSON device report schema, M3 bootstrap staging/safety, non-executing M3
  launch contract, software BCn decode BC1-BC7, GPU/compat metadata,
  gamepad/trackpad input normalization, Get programs manifest/state machine,
  RAM/VRAM budget tiers, and shader cache path/hash helpers.
- Emulator CI (`emulator`, `emulator-16k`): SwiftShader software Vulkan on
  Android 35 `x86_64` with 4 KB and 16 KB pages. Covers the status line, the
  on-screen `VK_KHR_android_surface` swapchain triangle (logcat line and screen
  pixels), 10 s alive check, offscreen 256x256 triangle, JSON report line, and
  five negative fallback cases.
- Real phones: everything in the "Needs a real phone" list in
  [STATUS.md](STATUS.md). No real phone run is recorded yet.

## Galaxy S26+ (Adreno 840) checklist

This device has not been tested. Use this list for the first real-device run.

1. Build the `arm64-v8a` debug APK with NDK r27c:

   ```sh
   ANDROID_HOME=/path/to/sdk ANDROID_NDK_HOME=/path/to/android-ndk-r27c \
     ./scripts/build-apk.sh build/apk
   ```

2. Install and start the app:

   ```sh
   adb install -r build/apk/pocketnt-lab-debug.apk
   adb logcat -c
   adb shell am start -W -n com.pocketnt.lab/.PocketntActivity
   # CI smoke mode (Vulkan triangle + JSON report):
   adb shell am start -W -n com.pocketnt.lab/.PocketntActivity --es mode smoke
   adb logcat -d -s PocketNT:I
   ```

3. Check the logcat lines:
   - `host_page=16384 requires_16k_shim=1 vk_probe=0` on a 16 KB page build, or
     `host_page=4096 requires_16k_shim=0 vk_probe=0` on a 4 KB page build.
   - `cpu: abi=ARM64 gate=pass hwcap=0x... fp=1 crc32=1 missing=""`. The gate
     must be `pass`. If it is `blocked`, record `missing` and stop the
     translator check; the current baseline needs FEAT_FP and FEAT_CRC32.
     Re-check this against ARM64EC and the chosen translator.
   - `caps: ... provider=system ... vendor=qualcomm vendor_id=0x5143 ...
     gpu_family=adreno ... page=... shim=... fallback_reason="none"` when the
     stock Adreno driver works.
   - `android_surface=1 single_process=1`.
   - `surface: PASS provider=... device="Adreno (TM) 840" size=... format=...
     present=... images=... frame=...` from the on-screen Vulkan swapchain. If
     it says `surface: FAIL ...`, the app fell back to the status screen;
     record the reason.
   - Record `driver`, `device`, `device_id`, `driver_id`, `api`, `bcn`,
     `extmem_fd`, `dmabuf`, `gpl`, `cross_process`, `software`.

4. Check the screen: a normal launch opens the Home screen. Launch with
   `--es mode smoke` (or `--es screen ui`) to check the Vulkan triangle (red top
   vertex, green bottom-right, blue-cyan bottom-left on a dark background). If
   the screen shows text instead (`NO USABLE VULKAN GPU` or the status lines),
   the swapchain path failed; record the `surface: FAIL` line.

5. Pull the JSON device report from the phone:

   ```sh
   ./scripts/pull-device-report.sh build/s26plus-report.json
   ```

   The script pushes the probe and library, runs them over adb, validates the
   JSON schema, and saves `build/s26plus-report.json` plus
   `build/s26plus-report.log`. Check `cpu.gate=pass`, `vulkan.status=0`,
   `vulkan.android_surface=true`, `vulkan.bcn`, `vulkan.external_memory_fd`,
   `vulkan.dma_buf`, `vulkan.gpl`, `triangle.status=pass`, and the driver and
   device strings. The probe has no window, so its `surface.status` and
   `requirements.android_surface` are `untested`. The app logs the same JSON
   in chunked logcat lines (`PocketNT report:` and `PocketNT report+:`) with
   the real on-screen `surface` result (`pass` or `fail`, with the exact
   `vk_result` name on a Vulkan failure).

6. Check the native probe output directly (optional):

   ```sh
   adb push build/apk/pocketnt_probe /data/local/tmp/pocketnt_probe
   adb push build/apk/native/libpocketnt_gpu_vk.so /data/local/tmp/libpocketnt_gpu_vk.so
   adb shell chmod 755 /data/local/tmp/pocketnt_probe
   adb shell "LD_LIBRARY_PATH=/data/local/tmp /data/local/tmp/pocketnt_probe"
   ```

   Expect `PocketNT arch: abi=ARM64 bits=64 ... elf16k=yes`,
   `PocketNT cpu: abi=ARM64 gate=pass hwcap=0x... fp=1 crc32=1 missing=""`,
   `PocketNT vk: status=0 provider=system ...`,
   `PocketNT triangle: PASS system 256x256 colored=...`, and
   `PocketNT report: {...}` from the hardware GPU.

7. Optional Turnip test (Adreno only):
   - Put a Turnip ZIP (`libvulkan_freedreno.so` with 16 KB alignment and
     `meta.json`) at `<app external files dir>/turnip.zip`, or pass
     `POCKETNT_TURNIP_ZIP` for a probe run.
   - Relaunch and check `caps: ... provider=turnip ... turnip=1`, the
     `PocketNT turnip: READY` probe line, and the on-screen `surface: PASS
     provider=turnip ...` line.
   - Replace it with a corrupt ZIP and confirm a clean fallback with
     `fallback_reason` recorded and the triangle still passing.

8. Rotate or resize the window and confirm the screen redraws. The app
   recreates the swapchain on resize, `VK_ERROR_OUT_OF_DATE_KHR`, or
   `VK_SUBOPTIMAL_KHR`, and logs `recreated=VK_NAME(n)` with the exact
   `VkResult`. Leave the app in the foreground for at least 10 s and confirm
   there is no crash or ANR.

9. Record the results in `build/s26plus-report.json`: driver and device
   strings, vendor and device IDs, API version, page size,
   `bcn`/`external_memory_fd`/`dma_buf`/`gpl` flags, fallback reason, and the
   triangle lines. If a run fails, save `adb logcat -d` and run
   `scripts/parse-game-crash.sh <log>`.

Standalone host-tested M4 helpers (software BCn decode BC1-BC7, GPU/compat
metadata, RAM/VRAM budget heuristic, persistent shader cache path/hash) and
the M5 input normalization/trackpad helper exist in `src/` but are not wired
into DXVK or the app render/input path yet. GPL pipeline use, DXVK, and audio
are still not implemented. The manifest keeps no networking
permissions until networking code is added.
