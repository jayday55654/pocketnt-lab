# Translation Layer Notes

Milestone 3 is the CPU and runtime boundary. Its scope is **Wine (ARM64EC +
new WoW64) with Windows PE translator DLLs** on Android `arm64-v8a`.

## Standalone Bionic `Bin/FEX` spike is Superseded

The standalone Bionic Linux-host `Bin/FEX` spike (commit
`287b5b892bf1d4a8c0f6ce62aaeafbae86ccb5fa`, 2026-12-31) is **Superseded**.
Do not continue it. The facts:

- Bin/FEX requires `FEXServer` and a Linux x86_64 rootfs at run time.
- Bin/FEX runs Linux x86_64 ELF guests. It cannot host Windows `.exe` files
  and cannot load DXVK Windows PE DLLs.
- Upstream FEX issue #3496 says FEX supports only 4 KB host pages (153
  hardcoded 4096 sites in 43 files). Android 16 KB page devices are a
  requirement for this project.
- The spike built `Bin/FEX` only with local shims in the ignored `build/`
  folder, and it was never run. All spike files (`build/fex-src`,
  `build/m3-logs/`, shims, patches) stay ignored and are not committed.

## Milestone 3 contract (short form)

The full contract is in
[docs/STATUS.md](../../docs/STATUS.md#milestone-3-architecture-contract-wine-arm64ec--new-wow64).

- Host: Wine built for Android `arm64-v8a` with an ARM64EC PE side and the
  new WoW64 layer (PE modules such as `wow64.dll`, `wow64win.dll`,
  `wow64cpu.dll`).
- Translator: Windows PE DLL(s) loaded by new WoW64. It is not a Linux ELF
  process. No `FEXServer`, no Linux rootfs. The translator source is not
  chosen or built yet.
- Guest: real x86_64 Windows `.exe` files and Windows PE DLLs (DXVK in
  Milestone 4), loaded as Windows PE modules.
- Vulkan and window: DXVK PE DLLs call Wine's Vulkan bridge. The Android app
  owns the window and the `VK_KHR_android_surface` / `VK_KHR_swapchain`
  path. The on-screen triangle in the app proves that path on CI SwiftShader.
- Hard rules: no fake stubs, no committed vendor binaries (no APKs, Windows
  DLLs, driver blobs, or rootfs images), no secrets, and 16 KB ELF alignment
  for every Android `.so`.
- Status: **Blocked**. No Wine, translator, or guest code is in this repo
  yet. This folder holds notes only.

`src/cpu-gate/` is the runtime ARMv8.0-A + FEAT_FP + FEAT_CRC32 check. It is
independent of the translator and does not unblock Milestone 3. Re-check the
CPU requirements against ARM64EC and the chosen translator before Milestone 3
work starts.
