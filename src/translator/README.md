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
DLLs on `ubuntu-22.04-arm` and uploads them as artifacts only.
`.github/workflows/m3-wine-smoke.yml` runs real x86_64 and i386 console `.exe`
files under Hangover Wine 12.0-rc3 on a Linux ARM64 runner with those Box64 PE
DLLs. A green Linux ARM64 smoke run does not unblock Milestone 3: it tests a
glibc Linux host, not an Android/Bionic Wine host or an Android Vulkan surface.
Milestone 3 stays **Blocked** until a real x86_64/i386 `.exe` prints stdout
under Wine ARM64EC on an Android device.

## Linux ARM64 Wine + Box64 smoke test (manual CI)

`.github/workflows/m3-wine-smoke.yml` (`workflow_dispatch`, `contents: read`,
`ubuntu-22.04-arm`) tests the Box64 v0.4.6 PE DLLs on a Linux ARM64 host:

- Hangover `hangover-12.0-rc3` (`AndreRH/hangover`
  `27d73d7c99b2976c422078c8f78a5fbd08f5f47f`; Wine submodule
  `4ddf1ba125d126a583e064172e1c114a3f0e6de0`), Ubuntu 22.04 ARM64 deb
  tarball, sha256
  `26621ef9cca8b72f5087147490c6296f4d5b7db481cafaa0cddae755eff71417`.
- Box64 v0.4.6 (`585183f5d39a8d19a62ca65f8f7ac8d5acda6703`) `box64ec.dll` and
  `wowbox64.dll`, built with the pinned LLVM-MinGW toolchain and copied into
  `/usr/lib/wine/aarch64-windows/`.
- Two tiny console `.exe` files built from `tests/m3-smoke/` during the job
  (never committed): `hello_x64.c` prints `POCKETNT_M3_OK_X64`;
  `hello_i386.c` prints `POCKETNT_M3_OK_I386`.
- The x64 run uses `HODLL64=box64ec.dll`; the i386 run uses
  `HODLL=wowbox64.dll`. The job checks exact stdout, exit code 0, and the
  Wine `+loaddll` log line for the loaded DLL.

Run `53027783920` (2026-12-31) passed: `hello_x64.exe` exit 0 with stdout
`POCKETNT_M3_OK_X64`, `hello_i386.exe` exit 0 with stdout
`POCKETNT_M3_OK_I386`, and Wine `+loaddll` loaded `box64ec.dll` and
`wowbox64.dll`. The run used Box64 DLLs with sha256
`440ba4a79f9973ed25ad3a662e9c3490bb6b102e8041fcfe5092d60f875bddf6`
(`box64ec.dll`) and
`ab49a2724990e7a8a69fa4aa150312be583bb5b4be8a62f61eae9e9d409cbe28`
(`wowbox64.dll`).

This is a glibc Linux host proof only. It does not prove Android/Bionic,
Android Vulkan, or 16 KB page behavior, and it does not unblock Milestone 3.

## Android/Bionic Wine ARM64EC/WoW64 upstream candidates

Checked on 2026-12-31. No candidate is integrated and no vendor binary is
committed. Versions below are pinned to exact commits.

| Candidate | Repo, pin, license | ARM64EC + WoW64 | Android Vulkan | 16 KB host pages |
| --- | --- | --- | --- | --- |
| GameNative `proton-wine` | https://github.com/GameNative/proton-wine, branch `proton_11.0-3`, tag `proton-11.0-3-20261229` = `ad1a826e2c9932c0a4478450ffecf8ba79245e52` (release 2026-12-29, `.wcp` arm64ec + x86_64), LGPL-2.1-or-later (Wine license) | Yes: `android/patches/arm64ec/` stack, ARM64EC PE build; CPU DLL is selected by registry (`HKLM\Software\Microsoft\Wow64\amd64` / `...\x86`), default `libarm64ecfex.dll` + `libwow64fex.dll`; no `HODLL` env in this tree | Yes: `dlls/wineandroid.drv/`, win32u Vulkan patches, Bionic `android_sysvshm`; GameNative ships Turnip drivers | Wine Unix layer sets `host_page_size = sysconf(_SC_PAGESIZE)` (`dlls/ntdll/unix/virtual.c:3920`); not checked on a 16 KB device |
| Winlator Cmod Bionic | https://github.com/coffincolors/winlator, branch `cmod_bionic` = `49bfb90fce932107cf6a7c1af62f910e7a1a2bfd` (2025-12-09), latest release `winlator_cmod_update_december_2025`, MIT (app repo; Wine is LGPL-2.1 and prebuilt, not pinned in repo) | Yes: `proton-9.0-arm64ec_container_pattern.tzst`; `BionicProgramLauncherComponent` sets `HODLL` to `wowbox64.dll` or `libwow64fex.dll` | Yes: native `/system/lib64/libvulkan.so` (`app/src/main/cpp/winlator/vulkan.cpp`), `dxvk-2.3.1-arm64ec-gplasync.tzst` | No 16 KB handling found; branch is stale (no commit since 2025-12-09) |
| Hangover | https://github.com/AndreRH/hangover, tag `hangover-12.0-rc3` = `27d73d7c99b2976c422078c8f78a5fbd08f5f47f` (2026-12-20), Wine submodule `AndreRH/wine` `4ddf1ba125d126a583e064172e1c114a3f0e6de0`, LGPL-2.1 | Yes: x64 via ARM64EC (FEX default; `HODLL64` selects the CPU DLL), i386 via new WoW64 (`HODLL` selects `wowbox64.dll` or `libwow64fex.dll`) | No: glibc Linux X11/Wayland host, not Android/Bionic; no Android surface | Wine Unix layer is host-page-size aware, but Hangover is not an Android build and 16 KB is unproven here |

**Recommended Bionic base candidate: GameNative `proton-wine` at
`ad1a826e2c9932c0a4478450ffecf8ba79245e52`** (`proton-11.0-3-20261229`,
LGPL-2.1-or-later). It is the only active Android/Bionic Wine tree checked
(2026-12-31) with an ARM64EC patch set, a real `wineandroid.drv`, Vulkan
patches, and runtime `sysconf(_SC_PAGESIZE)` host-page handling. Trade-offs:
it carries a large out-of-tree Android patch stack, releases are GameNative
`.wcp` containers rather than a plain Wine tarball, its ARM64EC CPU DLL is
chosen by registry (not `HODLL64`), and the 16 KB path is not verified on a
16 KB Android device. Winlator Cmod Bionic is simpler (MIT app, ARM64EC
container pattern, native Vulkan) but stale since 2025-12-09 with no 16 KB
evidence. Hangover stays the glibc Linux ARM64 CI reference host (smoke test
above), not an Android base. Milestone 3 stays **Blocked** until an Android
host actually runs a real `.exe` on a device. Any patch reuse needs license
review; do not copy GPL-3.0 app code from GameNative or PocketNT.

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
  `.github/workflows/m3-wine-smoke.yml` runs this contract on a Linux ARM64
  runner with Hangover Wine 12.0-rc3; it is not an Android run.
- Hard rules: no fake stubs, no committed vendor binaries (no APKs, Windows
  DLLs, driver blobs, or rootfs images), no secrets, and 16 KB alignment for
  every Android `.so` and APK zip entry.
- Status: **Blocked**. No Wine or translator code is in this repo yet;
  `tests/m3-smoke/` holds only two console `.c` sources for CI. This folder
  holds notes only.

`src/cpu-gate/` is the runtime ARMv8.0-A + FEAT_FP + FEAT_CRC32 check. It is
independent of the translator and does not unblock Milestone 3. Re-check the
CPU requirements against ARM64EC and the chosen translator before Milestone 3
work starts.
