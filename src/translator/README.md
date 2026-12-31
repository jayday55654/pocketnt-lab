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

## Missing piece: Android/Bionic Wine ARM64EC/WoW64 host

The real missing piece is an **Android/Bionic Wine ARM64EC + new WoW64 host**.
That host must run inside the Android app, own the native Android Vulkan
surface, and load the translator PE DLLs: `box64ec.dll` (x64 via ARM64EC) and
`wowbox64.dll` (i386 via WoW64), plus `libarm64ecfex.dll` (x64 via HODLL64)
and `libwow64fex.dll` (i386 via HODLL) on 4 KB kernels. No such Wine build
exists in this repo yet.

The exact verified gap in Box64 v0.4.6: the PE DLL builds hardcode
`box64_pagesize = 4096` at `wine/box64ec/box64ec_init.c:20` and
`wine/wow64/wowbox64.c:35`. The `wine/` tree has no `sysconf` call and no
Android/Bionic code. So 16 KB host-page handling depends on either:

- Wine's Bionic Unix layer (not built yet), which must map 4 KB Windows guest
  pages on a 16 KB Android host; or
- the NDK-built Linux `box64` executable (`-DANDROID=1`, uses
  `sysconf(_SC_PAGESIZE)`), which is not a PE DLL and cannot be loaded by
  Wine.

The manual workflow `.github/workflows/m3-box64-pe.yml` builds the Box64 PE
DLLs on `ubuntu-22.04-arm` and uploads them as artifacts only. A green DLL
build does not unblock Milestone 3: without the Wine Bionic ARM64EC/WoW64
host, no real x86_64 or i386 `.exe` can run. Milestone 3 stays **Blocked**
until a real x86_64/i386 `.exe` prints stdout under Wine ARM64EC.

## Milestone 3 contract (short form)

The full contract, spike findings, and host inventory are in
[docs/STATUS.md](../../docs/STATUS.md#milestone-3-architecture-contract-wine-arm64ec--new-wow64).

**Core ABI.** Wine (ARM64EC + new WoW64). Wine handles syscalls and unixcalls
natively on ARM64. Android Vulkan stays native through Wine's Vulkan bridge
and the app's `VK_KHR_android_surface` / `VK_KHR_swapchain` path.

**Translators** (Windows PE DLLs loaded by Wine; no `FEXServer`, no Linux
rootfs):

| Role | Backend | Pin | PE DLLs | Guest |
| --- | --- | --- | --- | --- |
| Primary, 16 KB-capable target | Box64 | `v0.4.6` (`585183f5d39a8d19a62ca65f8f7ac8d5acda6703`) | `box64ec.dll` (Box64EC, ARM64EC) + `wowbox64.dll` (WoWBox64) | x64 via ARM64EC, i386 |
| Secondary, 4 KB-kernel backend | FEX-Emu | `FEX-2612.1` (`89de358992ff7d14a789010f320d067866d9697d`) | `libarm64ecfex.dll` (x64 via HODLL64) + `libwow64fex.dll` (i386 via HODLL) | x64 via HODLL64, i386 via HODLL |

- Milestone 4 alignment: DXVK is built as Windows PE DLLs: `arm64ec` and
  `x64` DLLs in `system32`, `x86` DLLs in `syswow64`, matching the Wine ABI.
- Android rules: all Android-side native `.so` libs and APK zip entries stay
  16 KB-aligned (`-Wl,-z,max-page-size=16384`). Gate at run time on
  `sysconf(_SC_PAGESIZE)`.
- 16 KB kernels cannot run FEX natively (4 KB host pages only). Route 16 KB
  kernels to Box64EC/WoWBox64. Box64 v0.4.6 says its 16 KB support is a set
  of workarounds, not full 4 KB page emulation. It does not claim that 100%
  of 4 KB games work on 16 KB yet.
- Spike result (2026-12-31, ignored `build/`):
  - Box64 v0.4.6 was cloned at the exact SHA above. Top-level configure
    succeeded. Building `box64ec` and `wowbox64` failed: this x86_64 host has
    no `arm64ec-w64-mingw32-*`, `aarch64-w64-mingw32-*`, or host clang
    toolchain. No DLL was built or run.
  - The Box64 PE DLL builds set `box64_pagesize = 4096` and call Wine's
    `Nt*VirtualMemory` APIs. The v0.4.6 non-4K page workarounds are in the
    Linux Box64 executable path (`sysconf(_SC_PAGESIZE)`), not active in the
    PE DLLs. 16 KB host-page behavior on Android depends on Wine's Unix
    layer and is untested.
  - FEX PE DLL configure failed for both `arm64ec-w64-mingw32` and
    `aarch64-w64-mingw32`: the LLVM-MinGW toolchains are missing. FEX needs
    an ARM64 host/toolchain; x86_64 hosts need a CI-only debug option. No
    DLL was built or run.
  - The Box64 `wine/` tree has no Android/Bionic code or `sysconf` call.
    Box64's Android build path (`-DANDROID=1`) is for the Linux `box64`
    executable only, not the PE DLLs.
- Future CI smoke-test contract: build one minimal x86_64 console `.exe` and
  one minimal i386 console `.exe` from source in CI (never committed). Run
  each under Wine ARM64EC/new WoW64 with each backend's real PE DLLs. Assert
  the exact stdout line, the exit code, and that the backend DLL loaded. Do
  not stub, and do not claim a pass without a real run.
- Hard rules: no fake stubs, no committed vendor binaries (no APKs, Windows
  DLLs, driver blobs, or rootfs images), no secrets, and 16 KB alignment for
  every Android `.so` and APK zip entry.
- Status: **Blocked**. No Wine, translator, or guest code is in this repo
  yet. This folder holds notes only.

`src/cpu-gate/` is the runtime ARMv8.0-A + FEAT_FP + FEAT_CRC32 check. It is
independent of the translator and does not unblock Milestone 3. Re-check the
CPU requirements against ARM64EC and the chosen translator before Milestone 3
work starts.
