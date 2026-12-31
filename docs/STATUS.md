# Project Status

Audit date: 2026-12-31. Remote: https://github.com/jayday55654/pocketnt-lab,
default branch `main`.

## Milestones

| Milestone | Scope | Status | Evidence |
| --- | --- | --- | --- |
| 1 | Vulkan capability prober, CPU/page-size check, offscreen triangle | Done | CI green on `main` |
| 2 | Universal Vulkan ICD loader and fallback tests | Done | CI run `52925007661` on commit `00b7a6a3`: `verify`, `android`, `emulator`, `emulator-16k` all green |
| 3 | CPU and runtime boundary (FEX-Emu) | Not started | No translator code or console test yet |
| 4 | DXVK Windows PE DLLs, BCn fallback, caps | Not started | No DXVK/D3D11 code or BCn fallback yet |
| 5 | Oboe audio and controller/touch input | Not started | No audio or input code yet |

Milestones 3 to 5 are plans only. `src/translator/` holds notes, `drivers/` and
`patches/` do not exist yet, and nothing in this repo claims those milestones
are complete.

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
| FEX-Emu | `FEX-2612.1` (`89de358992ff7d14a789010f320d067866d9697d`) | Planned for Milestone 3. Not integrated. |
| DXVK | `v2.7.1` (`c3dd74be6baec53786d4e064a572185b70347a17`) | Planned for Milestone 4. Not integrated. |

Known upstream constraints to check at the start of Milestone 3 and 4:

- FEX-Emu: the upstream build rejects Android as a CMake system name, and FEX
  assumes 4 KB host pages. If the pinned FEX-Emu fails on 16 KB pages or
  ARMv8.0, Milestone 3 will report the exact blocker and will not add fake
  stubs.
- DXVK: newest upstream release is `v3.2.1` (2026-12-08). The planned `v2.7.1`
  pin matches the Vulkan 1.3 / Wine 8.14+ target. Re-check at Milestone 4.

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

- Host `ctest`: `vk_host_check` (ELF alignment, blocked paths, corrupt file)
  and `icd_loader_check` (provider order per GPU family, Turnip ZIP rejection,
  host fallback).
- `arm64-v8a` build with NDK r27c; every `.so` has 16 KB LOAD alignment; the
  Turnip hooks `libmain_hook.so` and `libhook_impl.so` are packaged in the APK.
- App library size (74,728 B on `arm64-v8a`, limit 102,400 B) and no libc++
  dependency; APK icon resources.
- Emulator runs on 4 KB and 16 KB page images: status line, `screen.png` pixel
  check, 10 s alive check, SwiftShader triangle (`colored=13778`), and five
  negative fallback cases (corrupt ICD, failed ICD negotiation, 4 KB ICD,
  `/sdcard` ICD, corrupt Turnip ZIP).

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
