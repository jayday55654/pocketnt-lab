# Vulkan Driver Layer

Pocket desktop loads Vulkan through a small pluggable ICD registry.

## Provider slots

The registry scans these directories for `vulkan.*.so` and `libvulkan_*.so`:

- `/vendor/lib64/hw`, `/system/lib64/hw`, `/vendor/lib64`
- `/odm/lib64/hw`, `/product/lib64/hw`
- `/data/local/tmp/pocketnt/icd` for side-loaded drivers

Each HAL file is mapped to a provider slot:

| Slot | Files | Use |
| --- | --- | --- |
| `adreno` | adreno, freedreno, turnip | Turnip or stock Adreno driver |
| `panvk` | mali, panvk, panfrost | PanVK on Mali |
| `xclipse` | xclipse | Xclipse system driver |
| `powervr` | pvr, powervr | PowerVR system driver |
| `swiftshader` | ranchu, swiftshader, goldfish, lavapipe | Emulator software Vulkan |
| `vendor` | other `vulkan.*.so` | Unknown vendor HAL |
| `system` | `libvulkan.so` | System loader fallback |
| `custom` | `POCKETNT_VK_ICD` path | Side-loaded or test ICD |

Auto order is `adreno`, `panvk`, `xclipse`, `powervr`, `swiftshader`,
`vendor`, then `system`. A probe tries each slot until one gives a Vulkan
instance and a physical device with a graphics queue. The actual driver
name from `VkPhysicalDeviceDriverProperties` tells Turnip from the stock
Adreno driver, because both use the `vulkan.adreno.so` file name.

Environment overrides:

- `POCKETNT_VK_PROVIDER=auto|turnip|panvk|xclipse|powervr|system`
- `POCKETNT_VK_ICD=/path/to/vulkan.driver.so`

## Capability report

`pocketnt_vk_probe_caps()` reports:

- provider, ICD path, driver name, device name
- Vulkan API version
- BCn texture support (`textureCompressionBC`)
- external memory fd (`VK_KHR_external_memory_fd`)
- dmabuf (`VK_EXT_external_memory_dma_buf` plus external memory fd)
- GPL (`VK_EXT_graphics_pipeline_library` and its feature bit)
- graphics queue, host page size, 16 KB shim need

DXVK and VKD3D-Proton need Vulkan 1.3, BCn, dmabuf, and GPL for full
speed and compatibility. Zink uses OpenGL on Vulkan and shares the same
loader. Those components are not bundled yet.

## 16 KB page safety

All Android targets link with `-Wl,-z,max-page-size=16384`. CI checks the
LOAD alignment. The device probe reads its own ELF and checks that every
LOAD segment is aligned to 16 KB. Vendor and side-loaded ICDs must also be
built with 16 KB alignment; the probe logs the host page size and shim need.

## On-device test

`pocketnt_probe` runs the arch check, capability probe, and an offscreen
256x256 Vulkan triangle. It prints lines that start with `PocketNT` and
saves a `vk-probe.log` artifact in CI.
