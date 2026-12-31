# Project Status

Audit date: 2026-12-31. Remote: https://github.com/jayday55654/pocketnt-lab,
default branch `main`.

## Milestones

| Milestone | Scope | Status | Evidence |
| --- | --- | --- | --- |
| 1 | Vulkan capability prober, CPU/page-size check, offscreen triangle | Done | CI green (run `52997012507`, commit `3aa11247`) |
| 2 | Universal Vulkan ICD loader, fallback tests, on-screen `VK_KHR_android_surface` triangle, JSON device report | Done | Run `52997012507` (commit `3aa11247`): all four jobs green (see CI section). |
| 3 | CPU and runtime boundary: Wine (ARM64EC + new WoW64) with Windows PE translator DLLs (Box64 v0.4.6 primary, FEX PE DLLs secondary) | Blocked | Standalone Bionic `Bin/FEX` spike (`287b5b89`) is Superseded. Box64 v0.4.6 and FEX PE DLL spikes ran in ignored `build/`; neither built (missing LLVM-MinGW). Manual `m3-box64-pe.yml` builds the Box64 PE DLLs on `ubuntu-22.04-arm` (run `53020935202`, artifact only). Manual `m3-wine-smoke.yml` run `53027783920` (success) ran real x86_64/i386 console `.exe` files under Hangover 12.0-rc3 Wine with Box64 v0.4.6 PE DLLs on `ubuntu-22.04-arm`: exit 0 and exact stdout `POCKETNT_M3_OK_X64` / `POCKETNT_M3_OK_I386`; Linux glibc host only. No Android/Bionic Wine host, no on-device `.exe` run. `cpu_gate_check` passed. Contract and spike below. Bionic candidate audited, not integrated: GameNative `proton-wine` `ad1a826e` (release `proton-11.0-3-20261229` exists; host-page-aware, not 4 KB sub-page emulation; `.wcp` ships no CPU translator DLLs; no on-device run). No stubs. |
| 4 | DXVK Windows PE DLLs, BCn fallback, caps | Not started | No DXVK/D3D11 code or BCn fallback yet |
| 5 | Oboe audio and controller/touch input | Not started | No audio or input code yet |

Milestone 3 is **Blocked**. Its scope changed from a standalone Bionic
Linux-host `Bin/FEX` to Wine (ARM64EC + new WoW64) with Windows PE translator
DLLs: Box64 v0.4.6 (`box64ec.dll` + `wowbox64.dll`) as the primary 16 KB target
and FEX (`libarm64ecfex.dll` + `libwow64fex.dll`) as the secondary 4 KB-kernel
backend. A Bionic Wine candidate (GameNative `proton-wine` `ad1a826e`) was audited
on 2026-12-31; details are in `src/translator/README.md` and below. No Wine
code is integrated. The old spike (`287b5b89`) is Superseded. `src/translator/` holds notes
only; `drivers/` and `patches/` do not exist. Milestones 4 and 5 are not
started. No stubs or placeholders exist. The CPU gate in `src/cpu-gate/` is
independent of the translator.

## What Milestone 2 does

Milestone 2 detects the GPU family at runtime, tries ICDs in order, loads a user
Turnip ZIP only into app-private storage, rejects shared-storage ICDs and
non-16 KB ELF files, reports driver/caps and `PocketNT report: {...}` JSON, and
renders the on-screen `VK_KHR_android_surface` + `VK_KHR_swapchain` triangle
(logs `surface: PASS ...`; CPU status screen fallback). PanVK is opt-in only.

## Pinned upstream versions

| Component | Pin | Status |
| --- | --- | --- |
| libadrenotools | `8fae8ce254dfc1344527e05301e43f37dea2df80` | Used by `arm64-v8a` build (FetchContent in `CMakeLists.txt`). Upstream HEAD on 2026-12-31. |
| liblinkernsbypass | `aa3975893d83ef1bc84c321ec60c65fbf1287887` | Pulled by libadrenotools as a submodule. Upstream HEAD on 2026-12-31. |
| Box64 | `v0.4.6` (`585183f5d39a8d19a62ca65f8f7ac8d5acda6703`) | **Primary 16 KB-capable translator target**: Windows PE DLLs `box64ec.dll` (Box64EC) + `wowbox64.dll` (WoWBox64). Local x86_64 spike built nothing (missing LLVM-MinGW). Manual workflow `.github/workflows/m3-box64-pe.yml` builds both DLLs on `ubuntu-22.04-arm` and uploads artifacts only. No Box64 code or DLL is committed. |
| FEX-Emu | `FEX-2612.1` (`89de358992ff7d14a789010f320d067866d9697d`) | **Superseded** for the standalone Bionic `Bin/FEX` spike (`287b5b89`). **Secondary 4 KB-kernel backend**: Windows PE DLLs `libarm64ecfex.dll` (x64 via HODLL64) + `libwow64fex.dll` (i386 via HODLL). Spike built nothing. Not integrated; no FEX code in the repo. |
| Wine (ARM64EC + new WoW64) | Bionic candidate: GameNative `proton-wine` `proton-11.0-3-20261229` (`ad1a826e2c9932c0a4478450ffecf8ba79245e52`), LGPL-2.1-or-later (fork; GitHub reports NOASSERTION). Linux ARM64 CI reference: Hangover `hangover-12.0-rc3` (`27d73d7c99b2976c422078c8f78a5fbd08f5f47f`) | Planned M3 core ABI (syscalls/unixcalls natively on ARM64; native Android Vulkan). Candidate audited, not integrated; no committed binaries. NDK r27d + bylaws LLVM-MinGW 20250920 + Termux sysroot build; `wineandroid.drv` disabled; release `.wcp` verified (`proton-11.0-3-arm64ec.wcp` 119,112,401 B) but ships no CPU translator DLLs. Linux ARM64 CI smoke host: Hangover Wine submodule `4ddf1ba125d126a583e064172e1c114a3f0e6de0`. Details in `src/translator/README.md`. |
| DXVK | `v2.7.1` (`c3dd74be6baec53786d4e064a572185b70347a17`) | Planned for Milestone 4. Not integrated. |

Known upstream constraints (check at the start of Milestone 3 and 4):

- FEX-Emu: issue #3496 says FEX supports only 4 KB host pages (153 hardcoded
  4096 sites in 43 files; `FEXCore/include/FEXCore/Utils/TypeDefines.h:6-9`
  has `FEX_PAGE_SIZE = 4096`). 16 KB kernels cannot run FEX natively; route
  them to Box64EC/WoWBox64. Standalone Bionic `Bin/FEX` is Superseded. No FEX
  code in this repo.
- Box64 v0.4.6: primary 16 KB-capable target, built as PE DLLs. Release notes
  claim "Big improvements to non-4K pagesize handing, allowing Steam & many
  other games to run as-is on 16k pagesize for example"; the release blog calls
  it workarounds, "not a proper 4k pagesize emulation". Not 100% of 4 KB games
  are expected to work on 16 KB yet. PE DLLs set `box64_pagesize = 4096` and
  use Wine's `Nt*VirtualMemory` APIs; 16 KB behavior depends on Wine's Unix
  layer (see spike below).
- Wine: not built in this repo; no Android host integrated. Bionic candidate
  GameNative `proton-wine` `ad1a826e` (`proton-11.0-3-20261229`) was audited
  in ignored `build/`: it has Android/Bionic patches and ARM64X hybrid PE
  DLLs, reads `host_page_size = sysconf(_SC_PAGESIZE)`
  (`dlls/ntdll/unix/virtual.c:3920`), but merges 4 KB guest protections per
  16 KB host page by OR (`virtual.c:1269-1285, 2049-2071`), so it is
  host-page-aware, not sub-page protection emulation. Its Android build sets
  `--enable-wineandroid_drv=no`; release ships `winex11.drv` + `winevulkan` +
  `libandroid-sysvshm.so`, no CPU translator DLLs. 16 KB device behavior is
  unverified. Box64 v0.4.6 PE DLLs are built by `m3-box64-pe.yml`; no Android
  host loads them yet. See audit section below. No local shims or stubs.
- DXVK: newest upstream release is `v3.2.1` (2026-12-08). The planned `v2.7.1`
  pin matches the Vulkan 1.3 / Wine 8.14+ target. Re-check at Milestone 4.

### GameNative `proton-wine` `ad1a826e` audit (2026-12-31)

Source: shallow clone of tag `proton-11.0-3-20261229` at
`ad1a826e2c9932c0a4478450ffecf8ba79245e52` in ignored `build/proton-wine-src`;
release asset in ignored `build/proton-wine-artifacts`; neither is committed.
License is Wine LGPL-2.1-or-later (`LICENSE`, `COPYING.LIB`). Full evidence is
in `src/translator/README.md`.

- **16 KB verdict:** host-page-aware, not 4 KB sub-page emulation. Wine keeps
  `page_size = 0x1000` (`dlls/ntdll/unix/unix_private.h:153`), reports
  `PageSize = page_size` (`virtual.c:4023`), and stores protection per 4 KB
  guest page (`pages_vprot`, `virtual.c:352-355`), but `get_host_page_vprot`
  ORs the four 4 KB vprot bytes per host page (`virtual.c:1269-1285`) and
  `mprotect_range` mprotects whole host pages using that union
  (`virtual.c:2049-2071`). Sub-page `PAGE_NOACCESS`/read-only/write-watch
  differences can therefore be permissive or leak across a 16 KB host page;
  partial `decommit_pages` unmaps only interior host pages
  (`virtual.c:2713-2725`); unaligned partial frees fail with
  `STATUS_CONFLICTING_ADDRESSES` (`virtual.c:2822-2852`); unaligned explicit
  bases fail (`virtual.c:2420`, `:6783`). Android disables kernel write-watch
  (`android/patches/arm64ec/dlls_ntdll_unix_virtual_c.patch:36-50`). Build
  flags `-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES` and
  `-Wl,-z,max-page-size=16384` (`build-scripts/build-step-arm64ec.sh:48,52`)
  give 16 KB ELF LOAD alignment (checked on release `ntdll.so`, `wineserver`,
  `winex11.so`, `winevulkan.so`: Align `0x4000`).
- **Box64 interaction:** Box64 v0.4.6 PE DLLs hardcode
  `box64_pagesize = 4096` (`wine/box64ec/box64ec_init.c:20`,
  `wine/wow64/wowbox64.c:35`); `GetSystemInfo` reads Wine's 4096 PageSize
  (`wine/common/wrt.c:205-210,231-243`); non-4K `custommem` paths stay
  inactive; mmap/mprotect go through Wine `Nt*VirtualMemory`
  (`src/os/os_wine.c:227-243,245-277,279-300`). Box64 inherits Wine's
  sub-page limits. Untested with this Wine.
- **Build path:** workflow `.github/workflows/build-proton.yml` on
  `ubuntu-24.04` x86_64, `workflow_dispatch`; inputs: `GameNative/termux-on-gha`
  `build-20260218` termuxfs, Android NDK **r27d 27.3.13750724**, bylaws
  LLVM-MinGW **20250920** (`ucrt-ubuntu-22.04-x86_64`), ntsync-android `v0.2.0`,
  Rust Android targets. `build-step-arm64ec.sh` uses `TARGET=aarch64-linux-android28`
  (`:14`), `--enable-archs=arm64ec,aarch64,i386 --host=$TARGET
  --with-mingw=clang --enable-wineandroid_drv=no --with-vulkan` (`:146-193`),
  bare `git apply` of about 90 patches (`:421`), unpinned prefixPack from
  `GameNative/bionic-prefix-files` `main` (`:452-456`). No standalone doc for
  a local build; depends on external Termux sysroot/prefix + X11 server +
  `libandroid-sysvshm.so` (`ANDROID_SYSVSHM_SERVER`) + Android Vulkan.
  `wineandroid.drv` contains the `ANativeWindow` code but is disabled; no
  Android surface code exists in `winevulkan` C sources.
- **Release:** `proton-11.0-3-20261229` (published 2026-12-29) points to
  `ad1a826e`; 4 assets including `proton-11.0-3-arm64ec.wcp` (119,112,401 B)
  and `.wcp.xz` (107,476,800 B). Checked `.wcp`: `aarch64-windows` has 773
  ARM64X hybrid PEs (`.a64xrm`/`.hexpthk`), `i386-windows` exists,
  `wineserver`/`ntdll.so` are Bionic ELF (`/system/bin/linker64`, RUNPATH
  `/data/data/com.termux/files/usr/lib`, LOAD align 0x4000). It ships **no**
  `libarm64ecfex.dll`, `libwow64fex.dll`, `box64ec.dll`, `wowbox64.dll`, and
  no `wineandroid.drv`. Reuse is only viable as a `.wcp` input for the
  GameNative runtime plus translator DLLs; not directly runnable on glibc CI
  or the x86_64 emulator, and not suitable to build in PR CI.
- **Translator loading:** x64/ARM64EC `dlls/ntdll/loader.c:4468-4500` reads
  registry `\Registry\Machine\Software\Microsoft\Wow64\amd64` default value
  (default `C:\windows\system32\libarm64ecfex.dll`, `wine.inf.in:417`) and
  loads `C:\windows\system32\<value>`; **no `HODLL64`** in tree. i386
  `dlls/wow64/syscall.c:721-783` loads from `C:\windows\system32` using
  registry `\Registry\Machine\Software\Microsoft\Wow64\x86` default value
  (default `libwow64fex.dll`, `wine.inf.in:419`), with an active build-patch
  env override `HODLL` (`test-bylaws/dlls_wow64_syscall_c.patch:35-44`,
  applied at `build-step-arm64ec.sh:378`). To use Box64: put `box64ec.dll` /
  `wowbox64.dll` in system32 and set those registry values; or set
  `HODLL=wowbox64.dll` for i386. Untested.

## PocketNT v0.5.6 Feature Parity Target

Checklist of ideas and specs only. PocketNT uses licensed Windows/Prism
components and is GPL-3.0. pocketnt-lab targets a clean open-source Wine +
Box64/FEX stack. Do not copy PocketNT code without explicit license review.
Issue numbers refer to the upstream PocketNT tracker.

| Milestone | Target | pocketnt-lab status |
| --- | --- | --- |
| M2 | Custom Vulkan ICD import + crash auto-fallback (#848) | Partial: custom ICD import plus load/negotiation fallback exist; auto-fallback on a driver crash is not implemented. |
| M2 | Shader-crash survival (#404) | Not started. |
| M2 | Native screen refresh rate, e.g. 120 Hz (#851) | Not started. |
| M2 | Cutout/no-black-bar framing | Not started. |
| M3 | Huawei/OEM `setjmp` stability (#471/#673) | Not started; translator/Wine host absent. |
| M3 | Cheaper inter-thread signals (#962) | Not started; translator/Wine host absent. |
| M3 | Modern ARM big-core tuning (#963) | Not started; Box64 v0.4.6 is pinned, no CPU tuning yet. |
| M3 | UDP error handling (#876/#961) | Not started. |
| M4 | GPU D3D9 + D3D11 + OpenGL paths | Not started; DXVK v2.7.1 is planned, no D3D code yet. |
| M4 | Persistent shader cache (#789) | Not started. |
| M4 | Async/deduped command submission (#790) | Not started. |
| M4 | Native ARM64 graphics/sound drivers (#791) | Partial: M2 loads native Vulkan/Turnip on Android; no audio. |
| M4 | Experimental Windows Vulkan bridge (#849) | Not started. |
| M5 | Gamepad compatibility fixes (v0.5.6) | Not started. |
| M5 | Multi-language keyboard / Alt+Shift (#721) | Not started. |
| M5 | Window edge snapping (#799) | Not started. |
| M5 | Touch gestures | Not started. |

## Milestone 3 architecture contract (Wine ARM64EC + new WoW64)

Status: **Blocked**. Replaces the Superseded standalone Bionic `Bin/FEX` spike
(`287b5b892bf1d4a8c0f6ce62aaeafbae86ccb5fa`). No Wine, translator, or Windows
guest code is in this repo. No fake stubs.

**Goal.** Run real x86_64 and i386 Windows `.exe` files and Windows PE DLLs on
Android `arm64-v8a` inside Wine:

- **Core ABI:** Wine (ARM64EC + new WoW64). Wine handles syscalls and unixcalls
  natively on ARM64. Android Vulkan stays native through Wine's Vulkan bridge
  and the app's `VK_KHR_android_surface` / `VK_KHR_swapchain` path. Wine has an
  ARM64EC PE side (Microsoft's ARM64 ABI that can call and be called by x64
  code). New WoW64 lives in PE modules (`wow64.dll`, `wow64win.dll`,
  `wow64cpu.dll`); no 32-bit Unix libraries.
- **Primary 16 KB-capable translator target:** Box64 v0.4.6
  (`585183f5d39a8d19a62ca65f8f7ac8d5acda6703`) as Windows PE DLLs: Box64EC
  (`box64ec.dll`, x64 via ARM64EC) + WoWBox64 (`wowbox64.dll`, i386).
- **Secondary 4 KB-kernel backend:** FEX as Windows PE DLLs:
  `libarm64ecfex.dll` (x64 via HODLL64) + `libwow64fex.dll` (i386 via HODLL).
  FEX supports only 4 KB host pages. 16 KB kernels cannot run FEX natively and
  route to Box64EC/WoWBox64. Box64 v0.4.6 cautions that its 16 KB support is
  workarounds, not full 4 KB page emulation, so not 100% of 4 KB games are
  expected to work on 16 KB yet.
- **Milestone 4 alignment:** DXVK Windows PE DLLs: `arm64ec`/`x64` in
  `system32`, `x86` in `syswow64`, matching the Wine ABI.
- **Android rules:** all Android-side native `.so` libs and APK zip entries
  stay 16 KB-aligned (`-Wl,-z,max-page-size=16384`). Gate at run time on
  `sysconf(_SC_PAGESIZE)`.
- Translators are Windows PE DLLs loaded by new WoW64. Not Linux ELF processes.
  No `FEXServer`, no Linux rootfs.

**Layers.** App + `libpocketnt_gpu_vk.so` (Android ELF `.so`, `arm64-v8a`,
16 KB LOAD alignment) owns the window/swapchain (proved on emulator). Wine Unix
layer (to port to bionic; Android ELF `.so`, 16 KB LOAD alignment) is the only
layer calling bionic/NDK APIs and must map 4 KB Windows pages on a 16 KB host.
Wine PE side + new WoW64 (Windows PE, ARM64EC) is the core ABI with native
ARM64 syscalls/unixcalls and loads the translator PE DLLs. Wine's Vulkan bridge
keeps Android Vulkan native and forwards DXVK (M4) calls. DXVK is Milestone 4
only: Windows PE DLLs, `arm64ec`/`x64` in `system32`, `x86` in `syswow64`.

**Hard rules.**

1. No fake stubs: every module is real upstream source built in CI or absent.
2. No committed vendor binaries (APKs, prebuilt Windows DLLs, driver blobs,
   rootfs images) and no secrets. Build outputs stay in ignored `build/`.
3. 16 KB rule: every Android-side native `.so` and every APK zip entry stays
   16 KB-aligned (`-Wl,-z,max-page-size=16384`; uncompressed `.so` entries in
   the APK). PE DLLs load through Wine, not the Android linker.
4. 16 KB host pages: gate at run time on `sysconf(_SC_PAGESIZE)`. 16 KB kernels
   cannot run FEX natively (issue #3496: 4 KB host pages only; 153 hardcoded
   4096 sites in 43 files); route to Box64EC/WoWBox64. Box64 v0.4.6 does not
   claim 100% of 4 KB games work on 16 KB yet. No shim.
5. CPU gate stays (`src/cpu-gate/`: ARMv8.0-A + FEAT_FP + FEAT_CRC32). Preflight
   only; re-check against ARM64EC and the translator.
6. Load paths: app-private storage only. Shared storage (`/sdcard`, `/storage`,
   `/mnt`, `/media`, `/data/media`) stays blocked for loadable code.
7. Surface path: `VK_KHR_android_surface` + `VK_KHR_swapchain` must stay green
   (the app's on-screen triangle proves it).
8. Truthful status: Milestone 3 stays **Blocked** until the gates pass with
   real code.

**Acceptance gates for Milestone 3.** A gate passes only with real code and
real runs:

- G1 Build. Wine ARM64EC + new WoW64 PE modules, Wine Unix libraries, Box64
  v0.4.6 PE DLLs (`box64ec.dll`, `wowbox64.dll`), and FEX PE DLLs
  (`libarm64ecfex.dll`, `libwow64fex.dll`) build from pinned source in CI;
  Android `.so` files and APK zip entries are 16 KB-aligned.
- G2 Guest `.exe`. Real x86_64 and i386 console `.exe` files, built from source
  in CI (never committed), run under Wine ARM64EC/new WoW64 with each backend's
  real PE DLLs, print expected stdout, and return exit codes (smoke-test
  contract below).
- G3 PE DLL load. A real Windows PE test DLL, built from source in CI, loads in
  the same process (`LoadLibrary`/`GetProcAddress`) and returns expected
  results.
- G4 Page-size rules and memory. The run checks `sysconf(_SC_PAGESIZE)`. On a
  16 KB kernel it uses Box64EC/WoWBox64 (not FEX), has no RWX JIT mapping that
  Android blocks, and reports the CPU gate.
- G5 Repo rules. No stubs, vendor binaries, rootfs images, or secrets; 16 KB
  alignment, APK entry alignment, and script-mode checks stay green.

After Milestone 3, Milestone 4 adds DXVK PE DLLs and a D3D11 triangle on the
Android surface using the same PE load and surface path.

**Future CI smoke-test contract (Milestone 3):**

- Build one minimal x86_64 console `.exe` and one minimal i386 console `.exe`
  from source in CI. Never commit them; keep output in ignored `build/`. Each
  prints one known ASCII line to stdout and exits with a known code.
- Run each `.exe` under Wine ARM64EC + new WoW64 on an ARM64 runner with one
  backend at a time: Box64 primary (`box64ec.dll` for x86_64, `wowbox64.dll`
  for i386); FEX secondary, 4 KB-kernel only (`libarm64ecfex.dll` for x86_64,
  `libwow64fex.dll` for i386).
- Assert exact stdout line, exact exit code, and log evidence that the expected
  translator DLL loaded. Capture raw stdout, stderr, and exit status as build
  artifacts. No stub DLLs, no replayed logs. A missing toolchain or Wine build
  fails or skips with an explicit reason. Do not claim success without a real
  run. Current x86_64 Android emulator CI cannot run ARM64EC/WoW64 PE DLLs, so
  this needs new ARM64 CI capacity.

**Open blockers (facts, not solved):**

- GameNative `proton-wine` `ad1a826e` publishes an ARM64EC `.wcp`, but no
  Android host in this repo runs it; the release ships no CPU translator DLLs,
  disables `wineandroid.drv`, and needs GameNative's app runtime (X11 server,
  `libandroid-sysvshm`, Vulkan) plus registry setup. The Android app sandbox
  and 4 KB Windows guest pages on a 16 KB host are unproven; no on-device run
  exists.
- No translator PE DLL is committed or loaded by an Android host. Box64 v0.4.6
  PE DLLs build on `ubuntu-22.04-arm` in `m3-box64-pe.yml`; `m3-wine-smoke.yml`
  uses them on a Linux ARM64 host. FEX PE DLLs need LLVM-MinGW
  `arm64ec-w64-mingw32-*` and `aarch64-w64-mingw32-*` on an ARM64 host; this
  x86_64 host has neither. FEX supports only 4 KB host pages.
- Box64 v0.4.6 PE DLLs set `box64_pagesize = 4096` and delegate memory
  mapping/protection to Wine (`Nt*VirtualMemory`); the non-4K workarounds are
  in the Linux Box64 executable path. Wine's `ad1a826e` handling merges 4 KB
  guest protections per 16 KB host page (OR union), so sub-page protection,
  guard, and write-watch granularity is not fully emulated. Real 16 KB
  behavior with Box64 DLLs is unproven.
- GameNative x64/ARM64EC translator selection is registry-only (no `HODLL64`);
  i386 supports `HODLL` (active patch) or the `Wow64\x86` registry value. No
  source or release evidence shows this Wine loading `box64ec.dll` /
  `wowbox64.dll`; both registry defaults name FEX DLLs, which the release does
  not ship.
- No Windows `.exe` or PE test DLL is committed. CI builds the two smoke
  `.exe` files from `tests/m3-smoke/` sources (run `53027783920` passed on
  Linux ARM64); the G3 PE test DLL is still absent.
- DXVK (Milestone 4) is not integrated. `src/translator/` has notes only.

## Superseded: standalone Bionic Bin/FEX spike (2026-12-31)

Status: **Superseded** by the Wine ARM64EC + new WoW64 contract above. Closed.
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

## Runtime CPU feature gate (independent of the translator)

`src/cpu-gate/cpu_gate.{h,cpp}` checks ARMv8.0-A + FEAT_FP + FEAT_CRC32 via
`AT_HWCAP` (`getauxval`) on `arm64-v8a`: `pass`, `blocked` (missing bits
listed), or `n/a` (non-arm64; never pass). The app, logcat, probe, and
`cpu_gate_check` host test cover the gate; x86_64 emulator CI reports `n/a`.
No arm64 16 KB run has tested it yet; Milestone 3 stays blocked.

## Device report JSON

`pocketnt_probe` prints one `PocketNT report: {...}` line (schema version 1)
with `arch`, `page`, `elf`, `cpu`, `vulkan`, `triangle`, `turnip`, `surface`,
and `requirements` fields. `surface` holds the real on-screen swapchain
result: `status` (`pass`, `fail`, or `untested`), `report`, and `vk_result`
(the exact `VkResult` name on a Vulkan-call failure, `VK_SUCCESS` on pass, or
`none`). The standalone probe has no `ANativeWindow`, so it reports
`surface.status=untested` and `requirements.android_surface=untested`. The app
logs the same JSON with its real surface result in chunked `PocketNT report:`
and `PocketNT report+:` logcat lines. `requirements` holds
live verdicts (`pass`, `fail`, or `untested`) for `page_size_4k`, `cpu_gate`,
`vulkan_api`, `android_surface`, `bcn`, and `memory_features`.
`tests/device_report_schema.py` and ctest `device_report_check` validate six
sample reports. `./scripts/pull-device-report.sh [out.json]` pushes the probe
and `libpocketnt_gpu_vk.so`, runs it over adb, validates JSON, and writes
`build/device-report.json` plus a raw probe log.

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
images and SwiftShader (CPU Vulkan), not a phone GPU. Run `52997012507` on
commit `3aa11247`: `verify`, `android`, `emulator`, and `emulator-16k` passed.
Both emulator jobs logged `surface: PASS ...` (1080x2400, SwiftShader
Subzero), passed the `screen.png` triangle check, alive 10 s, offscreen
SwiftShader triangle, JSON report schema, and five negative fallback cases
(corrupt ICD, failed ICD negotiation, 4 KB ICD, `/sdcard` ICD, corrupt Turnip
ZIP). `tests/run-emulator.sh` relaunches the app once if the emulator kills it
with no app crash record; an app crash or a second failure still fails.

CI-verified: host `ctest` (`vk_host_check`, `icd_loader_check`,
`cpu_gate_check`, `device_report_check`), `arm64-v8a` NDK r27c build with
16 KB LOAD alignment on every `.so` and Turnip hooks in the APK, app library
size under 102,400 B with no libc++ dependency, and probe JSON validation.

Needs a real phone:

- Adreno stock Vulkan and a real Turnip ZIP via libadrenotools/liblinkernsbypass
  (KGSL mapping and hooks); Mali, Xclipse, PowerVR drivers; PanVK opt-in.
- Real hardware caps (driver/vendor strings, IDs, API version, external memory
  fd, dma_buf, GPL, hardware BCn), on-screen triangle + device report from
  `scripts/pull-device-report.sh` on a real GPU, panel look/touch, thermal,
  suspend/resume, and long-run stability.
- Milestones 3 to 5 features (Wine ARM64EC + new WoW64, PE translator DLLs,
  x86_64/i386 `.exe`, DXVK, BCn fallback, Oboe audio, input). Milestone 3 is
  blocked; no Wine or translator code is in this repo.
- Translator runtime on real Android hardware, untested without an ARM64
  device: JIT W^X/RWX mapping behavior (Box64EC dynarec allocates
  `PAGE_EXECUTE_READWRITE` in `src/os/os_wine.c:280-299`; FEX uses an RWX JIT
  buffer), SELinux policy for executable memory, real 16 KB kernel behavior
  (Wine 4 KB guest pages on 16 KB host pages, page-protection merging,
  `STATUS_DYNAMIC_CODE_BLOCKED`), and Vulkan swapchain/driver quirks on real
  GPUs with DXVK.
