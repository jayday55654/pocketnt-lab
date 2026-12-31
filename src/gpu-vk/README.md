# Vulkan Driver Layer

Pocket desktop loads Vulkan through a small pluggable ICD registry.

## Provider policy

The GPU family comes from runtime system properties (`ro.hardware.vulkan`,
`ro.hardware`, `ro.board.platform`, `ro.soc.manufacturer`), never a phone
model. Each HAL file is mapped to a provider slot:

| Slot | Files | Use |
| --- | --- | --- |
| `adreno` | adreno, freedreno, turnip | Stock Adreno driver files |
| `panvk` | mali, panvk, panfrost | PanVK on Mali (opt-in only) |
| `xclipse` | xclipse | Xclipse system driver |
| `powervr` | pvr, powervr | PowerVR system driver |
| `swiftshader` | ranchu, swiftshader, goldfish, lavapipe | Emulator software Vulkan |
| `vendor` | other `vulkan.*.so` | Unknown vendor HAL |
| `system` | `libvulkan.so` | System loader |
| `custom` | `POCKETNT_VK_ICD` path | Side-loaded or test ICD |
| `turnip` | installed Turnip ZIP | Mesa Turnip through adrenotools |

Auto policy:

- **Adreno**: optional Turnip driver first (when a user ZIP is installed),
  then system Vulkan (stock Adreno), then vendor HALs and SwiftShader.
- **Mali / Xclipse / PowerVR / unknown**: system Vulkan first, then vendor
  HALs and SwiftShader. PanVK is never selected automatically. Use
  `POCKETNT_VK_PROVIDER=panvk` (or `POCKETNT_VK_ICD`) to opt in on a
  compatible kernel/build.
- **Emulator SwiftShader**: SwiftShader HAL first, then system Vulkan.

A probe tries each candidate in order until one gives a Vulkan instance and
a physical device with a graphics queue. If a candidate fails validation,
loading, or instance/device setup, the probe records the reason in
`fallback_reason` and continues. It never crashes the app.

Environment overrides:

- `POCKETNT_VK_PROVIDER=auto|turnip|adreno|panvk|xclipse|powervr|system`
- `POCKETNT_VK_ICD=/path/to/vulkan.driver.so` (strict 16 KB ELF check)
- `POCKETNT_TURNIP_ZIP=/path/to/turnip.zip` (probe tests)
- `POCKETNT_DATA_DIR=<app-private dir>` (probe tests)

## Turnip ZIP driver (Adreno)

The app imports a user-supplied Mesa Turnip ZIP (`libvulkan_freedreno.so` +
`meta.json`, AdrenoTools format) from its external files dir
(`turnip.zip`) or an explicit source. It is extracted only into the
app-private internal data dir (`<internal>/turnip/driver/`) and loaded
through upstream `libadrenotools` + `liblinkernsbypass`, pinned in CMake:

- libadrenotools `8fae8ce254dfc1344527e05301e43f37dea2df80`
- liblinkernsbypass `aa3975893d83ef1bc84c321ec60c65fbf1287887`

The hook libraries (`libmain_hook.so`, `libhook_impl.so`) are packaged in
the APK (`android:extractNativeLibs="true"`) so the loader can place them
in the driver namespace. Turnip loading is built for `arm64-v8a` only; on
`x86_64` the probe reports that Turnip is not available and falls back.

## Load security and 16 KB safety

- Never `dlopen` from `/sdcard`, `/storage`, `/mnt`, `/media`, or
  `/data/media`. Path checks also reject `..` traversal and resolve
  symlinks before loading.
- Validate every custom `.so` before `dlopen`: ELF64, host machine, shared
  object, and every `PT_LOAD` segment aligned to 16 KB. Vendor HALs are
  checked against at least the host page size.
- A corrupt file, wrong-ELF file, 4 KB-aligned ICD, failed interface
  negotiation, or failed adapter load gives a `fallback_reason` and falls
  through to the next candidate (normally system Vulkan / SwiftShader).
- All Android targets link with `-Wl,-z,max-page-size=16384` and
  `-Wl,-z,common-page-size=16384`; CI checks every `.so`.

## Capability report

`pocketnt_vk_probe_caps()` reports:

- `provider`, ICD `path`, driver name, device name, vendor name + `vendor_id`,
  `device_id`, `driver_id`, `gpu_family`, `turnip_installed`
- Vulkan API version
- BCn texture support (`textureCompressionBC`)
- external memory fd (`VK_KHR_external_memory_fd`)
- dma_buf (`VK_EXT_external_memory_dma_buf` plus external memory fd)
- GPL (`VK_EXT_graphics_pipeline_library` and its feature bit)
- graphics queue, host page size, 16 KB shim need
- `android_surface` (`VK_KHR_surface` + `VK_KHR_android_surface`),
  `single_process` (on-screen rendering needs `android_surface` and a
  graphics queue), and `cross_process` (requires external memory fd +
  dma_buf; not needed for single-process rendering)
- `software` (CPU device such as SwiftShader)
- `fallback_reason` (for example `custom=bad 16K ELF alignment`)

When no usable Vulkan device exists, the app shows a clean
`NO USABLE VULKAN GPU / SOFTWARE FALLBACK MODE` screen. When SwiftShader
is the active device it shows `SOFTWARE VULKAN ACTIVE`.

## CPU feature gate

`src/cpu-gate/` is independent of the Vulkan layer. The app and
`pocketnt_probe` call `pocketnt_cpu_gate_query()` and report
`PocketNT cpu: abi=... gate=pass|blocked|n/a hwcap=... fp=... crc32=... missing="..."`.
The app also shows `CPU: <ABI> <bits>-BIT  GATE: PASS|BLOCKED|N/A` on screen and
logs a `cpu:` line. On `arm64-v8a` the gate reads `AT_HWCAP` and checks
FEAT_FP and FEAT_CRC32 for the ARMv8.0-A translator baseline; non-arm64 builds
report `n/a` and never pass. Milestone 3 stays blocked (no FEX code or
x86_64 console test yet).

## Tests

- Host `ctest`: provider ordering per GPU family, path blocking, ELF
  alignment rejection (4 KB vs 16 KB), corrupt Turnip ZIP rejection, and CPU
  gate decisions (`cpu_gate_check`).
- Emulator CI: native probe, offscreen 256x256 triangle, SwiftShader
  fallback, plus negative ICD cases (corrupt file, 16 KB ELF with failed
  interface negotiation, 4 KB ELF, `/sdcard` path, corrupt Turnip ZIP).
  Each negative case must log `fallback_reason=...` and still pass the
  triangle through system SwiftShader without crashing.
- `pocketnt_probe` prints `PocketNT arch`, `PocketNT cpu`, `PocketNT turnip`,
  `PocketNT vk`, and `PocketNT triangle` lines.
