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
| GameNative `proton-wine` | https://github.com/GameNative/proton-wine, branch `proton_11.0-3`, tag `proton-11.0-3-20261229` = `ad1a826e2c9932c0a4478450ffecf8ba79245e52` (release 2026-12-29; verified assets `proton-11.0-3-arm64ec.wcp` 119,112,401 B and `proton-wine-11.0-3-arm64ec.wcp.xz` 107,476,800 B), LGPL-2.1-or-later (Wine `LICENSE`, `COPYING.LIB`) | Yes: `android/patches/arm64ec/` stack; ARM64X hybrid PE DLLs in `aarch64-windows`. x64/ARM64EC CPU module from registry `HKLM\Software\Microsoft\Wow64\amd64` default value (default `libarm64ecfex.dll`; no `HODLL64` in tree). i386 CPU DLL from env `HODLL` (active `test-bylaws/dlls_wow64_syscall_c.patch:41`) or registry `...\Wow64\x86` default value (default `libwow64fex.dll`); both load from `C:\windows\system32` | Partial: Android build sets `--enable-wineandroid_drv=no` (`build-step-arm64ec.sh:158`); releases ship `winex11.drv` + `winevulkan` + `libandroid-sysvshm.so` and depend on GameNative's X11/Vulkan runtime; no `wineandroid.drv` in release | Host-page-aware, not 4 KB sub-page emulation: `host_page_size = sysconf(_SC_PAGESIZE)` (`dlls/ntdll/unix/virtual.c:3920`) and per-4 KB protection table merged by OR per host page (`virtual.c:1269-1285, 2049-2071`); release ELF LOAD align 0x4000; not run on a 16 KB device |
| Winlator Cmod Bionic | https://github.com/coffincolors/winlator, branch `cmod_bionic` = `49bfb90fce932107cf6a7c1af62f910e7a1a2bfd` (2025-12-09), latest release `winlator_cmod_update_december_2025`, MIT (app repo; Wine is LGPL-2.1 and prebuilt, not pinned in repo) | Yes: `proton-9.0-arm64ec_container_pattern.tzst`; `BionicProgramLauncherComponent` sets `HODLL` to `wowbox64.dll` or `libwow64fex.dll` | Yes: native `/system/lib64/libvulkan.so` (`app/src/main/cpp/winlator/vulkan.cpp`), `dxvk-2.3.1-arm64ec-gplasync.tzst` | No 16 KB handling found; branch is stale (no commit since 2025-12-09) |
| Hangover | https://github.com/AndreRH/hangover, tag `hangover-12.0-rc3` = `27d73d7c99b2976c422078c8f78a5fbd08f5f47f` (2026-12-20), Wine submodule `AndreRH/wine` `4ddf1ba125d126a583e064172e1c114a3f0e6de0`, LGPL-2.1 | Yes: x64 via ARM64EC (FEX default; `HODLL64` selects the CPU DLL), i386 via new WoW64 (`HODLL` selects `wowbox64.dll` or `libwow64fex.dll`) | No: glibc Linux X11/Wayland host, not Android/Bionic; no Android surface | Wine Unix layer is host-page-size aware, but Hangover is not an Android build and 16 KB is unproven here |

**Recommended Bionic base candidate: GameNative `proton-wine` at
`ad1a826e2c9932c0a4478450ffecf8ba79245e52`** (`proton-11.0-3-20261229`,
LGPL-2.1-or-later). It is the only active Android/Bionic Wine tree checked
(2026-12-31) with an ARM64X/ARM64EC hybrid PE build, Bionic `android_sysvshm`,
Vulkan-enabled `winex11.drv`/`winevulkan`, and runtime `sysconf(_SC_PAGESIZE)`
host-page handling. Trade-offs: it carries a large out-of-tree Android patch
stack; releases are GameNative `.wcp` containers and ship no CPU translator
DLLs; its display path is `winex11.drv` over X11 (the in-tree
`wineandroid.drv` is disabled at configure time), not a native Android
surface; its x64/ARM64EC CPU DLL is chosen by registry only (no `HODLL64`),
while i386 uses `HODLL` or the `Wow64\x86` registry value; 16 KB handling
merges 4 KB guest protections per 16 KB host page and is not full sub-page
emulation; it is not verified on a 16 KB Android device. Winlator Cmod
Bionic is simpler (MIT app, ARM64EC container pattern, native Vulkan) but
stale since 2025-12-09 with no 16 KB evidence. Hangover stays the glibc Linux
ARM64 CI reference host (smoke test above), not an Android base. Milestone 3
stays **Blocked** until an Android host actually runs a real `.exe` on a
device. Any patch reuse needs license review; do not copy GPL-3.0 app code
from GameNative or PocketNT.

## GameNative/proton-wine `ad1a826e` audit (2026-12-31)

Shallow clone of tag `proton-11.0-3-20261229` at
`ad1a826e2c9932c0a4478450ffecf8ba79245e52` in ignored
`build/proton-wine-src` (not committed). Release asset examined in ignored
`build/proton-wine-artifacts` (not committed). License: Wine LGPL-2.1-or-later
(`LICENSE`, `COPYING.LIB`); GitHub reports NOASSERTION because it is a fork.

### 16 KB host-page handling (source evidence)

- Host page size is read at run time: `dlls/ntdll/unix/virtual.c:303-304`
declares `host_page_size`/`host_page_mask` under `__aarch64__`;
`virtual.c:3920-3922` sets `host_page_size = sysconf(_SC_PAGESIZE)`.
- Windows page size stays 4096: `dlls/ntdll/unix/unix_private.h:153`
`page_size = 0x1000`; `virtual.c:298-299` `page_shift = 12`,
`page_mask = 0xfff`; `virtual_get_system_info` reports `PageSize = page_size`
(`virtual.c:4023`); WoW64 sets `NativeSystemPageSize = 0x1000`
(`dlls/wow64/syscall.c:840`).
- Protections are tracked per 4 KB guest page (`pages_vprot`,
`virtual.c:352-355`, `get_page_vprot` `:1250-1258`), but host `mprotect` runs
per host page using the **union of the four 4 KB vprot bytes**:
`get_host_page_vprot` ORs `host_page_size / page_size` bytes
(`virtual.c:1269-1285`); `get_unix_prot` maps that byte to `PROT_*`
(`:1525-1541`); `mprotect_range` aligns to `host_page_mask` and calls
`mprotect_exec` per host page (`:2049-2071`).
- `NtProtectVirtualMemory` rounds to 4 KB (`page_mask`), calls
`set_protection` -> `set_vprot` -> `set_page_vprot` + `mprotect_range`
(`virtual.c:5867-5890, 2079-2118`). `virtual_handle_fault` also looks up the
union via `get_host_page_vprot` (`virtual.c:4906-4915, 4954`). There is no
sub-page trap, split mapping, or per-4 KB protection emulation.
- Consequences on a 16 KB host:
  - Sub-page protections can be permissive: a `PAGE_NOACCESS` or
    `PAGE_READONLY` 4 KB page that shares a 16 KB host page with an
    accessible page does not fault, because host `mprotect` uses the OR
    union. A write-watch bit on one sub-page clears `PROT_WRITE` for the whole
    host page, and a fault clears `VPROT_WRITEWATCH` for all four pages
    (`virtual.c:4948-4950`).
  - Android disables kernel write-watch: `kernel_writewatch_init` sets
    `use_kernel_writewatch = 0` under `__ANDROID__`
    (`android/patches/arm64ec/dlls_ntdll_unix_virtual_c.patch:36-50`), so
    write-watch relies on that mprotect path.
  - `decommit_pages` unmaps only complete interior host pages (rounds start up
    and end down to 16 KB) and clears `VPROT_COMMITTED` for the requested
    4 KB range (`virtual.c:2713-2725`); a 4 KB decommit inside a still-used
    host page does not discard the data or zero it on recommit.
  - Partial frees must be host-page aligned in the checked cases; otherwise
    they log `unaligned partial free` and return `STATUS_CONFLICTING_ADDRESSES`
    (`virtual.c:2822-2852`). `create_view` asserts a host-page-aligned base
    (`:1921`); `map_fixed_area` rejects non-host-aligned explicit bases
    (`:2420`); `NtMapViewOfSection` rejects a 4 KB placeholder address that is
    not host-page aligned (`:6783`, `:6857`). Allocations round host mapping
    size up with `ROUND_SIZE(..., host_page_mask)` (`:2561`).
  - `map_file_into_view` only calls `mmap` when the view offset and size are
    host-page aligned (`:2624`); otherwise it falls back to `pread`/copy for
    read-only data, and rejects unaligned writable shared mappings (`:2654`).
    On Android all PE images are forced through the anonymous copy path for
    strict W^X (`dlls_ntdll_unix_virtual_c.patch:159-163`).
  - Some paths are explicitly host-page aware: thread-stack guard uses
    `2 * host_page_size` (`virtual.c:4730-4748`); build flags include
    `-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES` and `-Wl,-z,max-page-size=16384`
    (`build-scripts/build-step-arm64ec.sh:48,52`). Checked release ELFs
    (`ntdll.so`, `wineserver`, `winex11.so`, `winevulkan.so`) have LOAD
    alignment `0x4000`.
- Verdict: **host-page-aware, not genuine 4 KB sub-page emulation.** It rounds
  allocations/mappings to 16 KB host pages and merges the four 4 KB
  protection bytes with bitwise OR for `mprotect`. It does not split mappings
  or emulate sub-page protection/guard/write-watch granularity.

### Interaction with Box64 v0.4.6 PE DLLs

- Box64 v0.4.6 hardcodes `box64_pagesize = 4096`
  (`build/box64-src/wine/box64ec/box64ec_init.c:20`,
  `wine/wow64/wowbox64.c:35`). `GetSystemInfo` takes `dwPageSize` from Wine's
  `NtQuerySystemInformation(SystemBasicInformation)` (`wine/common/wrt.c:210,
  231-240`), which Wine reports as 4096 (`virtual.c:4023`).
- Box64's non-4K `custommem` paths are gated on `box64_pagesize` and stay
  inactive at 4096 (`src/custommem.c:2275,2283,2325,2337,3668`).
- Box64's `mprotect`/`mmap` call Wine's `NtProtectVirtualMemory` /
  `NtAllocateVirtualMemory` at 4 KB granularity (`src/os/os_wine.c:227-243,
  245-278`); Box64EC dynarec memory uses `NtAllocateVirtualMemoryEx` with
  `PAGE_EXECUTE_READWRITE` and `MEM_EXTENDED_PARAMETER_EC_CODE`
  (`os_wine.c:280-303`; Wine `virtual.c:2128-2138, 5547`).
- So Box64 sees standard 4 KB Windows VM APIs and relies on Wine for 16 KB
  host-paging. The union/sub-page limits above apply to Box64's memory too.
  Box64EC does not enable its own 16 KB workarounds inside these PE DLLs, and
  this Wine tree has not loaded `box64ec.dll`/`wowbox64.dll` on an Android
  device.

### Android/Bionic build path and prebuilt artifacts

- Build workflow: `.github/workflows/build-proton.yml` on `ubuntu-24.04`
  x86_64 (`:15`), manual `workflow_dispatch` (`:11`), matrix x86_64 + aarch64.
  It downloads Termux sysroot `termuxfs-aarch64.tar` from
  `GameNative/termux-on-gha` release `build-20260218` (`:76-82`), Android NDK
  **r27d 27.3.13750724** (`android-ndk-r27d-linux.zip`, `:84-98`), and
  LLVM-MinGW **bylaws fork 20250920**
  (`llvm-mingw-20250920-ucrt-ubuntu-22.04-x86_64.tar.xz`, `:100-113`); checks
  out `GameNative/ntsync-android` tag `v0.2.0` (`:119-124`) and Rust targets
  `aarch64-linux-android`, `x86_64-linux-android` (`:126-130`).
- Build steps from the repo root (same as workflow): `bash autogen.sh`;
  `bash build-scripts/build-step0.sh` (host wine-tools);
  `bash build-scripts/build-step-arm64ec.sh --build-sysvshm`; `--build-ffmpeg`
  (downloads FFmpeg 7.1.1 and cross-compiles with NDK);
  `NTSYNC_ANDROID_DIR=$PWD/ntsync-android bash build-scripts/build-step-arm64ec.sh --build-ntsync-android`;
  then `--configure`, `--build`, `--install`.
- `build-step-arm64ec.sh` sets `TARGET=aarch64-linux-android28` (`:14`),
  NDK compiler path `.../ndk/27.3.13750724/...` (`:12`), LLVM-MinGW path
  (`:13`), and `--enable-archs=arm64ec,aarch64,i386 --host=$TARGET
  --with-mingw=clang --enable-win64 --enable-wineandroid_drv=no
  --with-vulkan` (`:146-193`). It applies about 90 patches with bare
  `git apply` (`:421`; patch list `:207-420`) and needs the external Termux
  prefix at `$HOME/termuxfs/aarch64/data/data/com.termux/files/usr` for
  headers, libraries and `libandroid-sysvshm.so`. It downloads
  `prefixPack-arm64ec-11.txz` from `GameNative/bionic-prefix-files` `main`
  (`:452-456`, unpinned) and ICU 6.8.2 from a pinned Valve Proton commit with
  sha256 (`:535-541`).
- `wineandroid.drv` is disabled (`:158`). The release ships `winex11.drv` and
  `winevulkan` plus `libandroid-sysvshm.so`; `winevulkan` C sources have no
  `ANativeWindow`/`VK_KHR_android_surface` path (grep: zero), and
  `wineandroid.drv` (which contains the `ANativeWindow` code) is not in the
  release. Vulkan and windowing depend on GameNative's app-side X11 server,
  Termux libraries, `ANDROID_SYSVSHM_SERVER`, and Android's
  `libvulkan`/Turnip; this repo does not document that app-side setup or a
  standalone local build.
- Published release verified: `proton-11.0-3-20261229` (published
  2026-12-29T23:51:08Z) points to build commit `ad1a826e...` and has 4 assets:
  `proton-11.0-3-arm64ec.wcp` (119,112,401 B, HTTP 200),
  `proton-wine-11.0-3-arm64ec.wcp.xz` (107,476,800 B, HTTP 200), and two
  x86_64 packages. The downloaded `arm64ec.wcp` (`profile.json`
  `versionName: 11.0-3-arm64ec`) contains `lib/wine/aarch64-windows` (773
  ARM64X hybrid PE files such as `ntdll.dll`, `winex11.drv`, `winevulkan.dll`
  with `.a64xrm`/`.hexpthk` sections, plus x86_64 `xtajit64.dll` and ICU),
  `lib/wine/i386-windows`, `lib/wine/aarch64-unix`, `bin/`, `share/`. It
  contains **no** `libarm64ecfex.dll`, `libwow64fex.dll`, `box64ec.dll`, or
  `wowbox64.dll`, and no `wineandroid.drv`. `wineserver` and `ntdll.so` are
  Bionic ELF (`/system/bin/linker64`, RUNPATH
  `/data/data/com.termux/files/usr/lib`), LOAD align `0x4000`.
- Reuse via a manual `workflow_dispatch`: the release is usable only as a
  `.wcp` for the GameNative app runtime and still needs translator DLLs added
  and registry values set. Its build requires external unpinned inputs
  (termuxfs, prefixPack, FFmpeg tarball) and about 90 build-time patches, so
  it is not a simple CI build. A manual job could download the `.wcp` and
  inspect alignment/layout, but no current pocketnt-lab runner is a Bionic
  Android device. Do not add a full Wine build to PR CI.

### Translator DLL loading contract (`ad1a826e`)

- x64/ARM64EC: `dlls/ntdll/loader.c:4468-4500` reads registry key
  `\Registry\Machine\Software\Microsoft\Wow64\amd64` default value
  (`:4472`, `NtOpenKey`/`NtQueryValueKey` `:4480-4491`), default
  `C:\windows\system32\libarm64ecfex.dll` (`:4473`); it loads that module
  (`:4494`) and calls `arm64ec_process_init(wm->ldr.DllBase)` (`:4495`), which
  resolves `ExitToX64`, `DispatchJump`, `RetToEntryThunk`, `BTCpu64*`,
  `ProcessInit`, `ThreadInit` and related exports via
  `RtlFindExportedRoutineByName` (`dlls/ntdll/signal_arm64ec.c:194-238`; called
  at `loader.c:4708`). Wine `wine.inf.in:417` default is `libarm64ecfex.dll`.
  **No `HODLL64` exists anywhere in this tree** (grep: zero). To use Box64EC,
  set `HKLM\Software\Microsoft\Wow64\amd64` default value to `box64ec.dll`;
  `box64ec.def:3-21` exports matching `ProcessInit` and `BTCpu64*`/dispatch
  names (untested).
- i386: `dlls/wow64/syscall.c:721-737` `load_64bit_module` builds
  `get_machine_wow64_dir(IMAGE_FILE_MACHINE_TARGET_HOST)` + `\` + name
  (`:727-731`); that dir is `\??\C:\windows\system32`
  (`dlls/wow64/wow64_private.h:64-73`, `dlls/ntdll/unix/loader.c:1872-1887`).
  `get_cpu_dll_name` (`dlls/wow64/syscall.c:743-783`) reads registry
  `\Registry\Machine\Software\Microsoft\Wow64\x86` default value (`:756`),
  default `libwow64fex.dll` on ARM64 (`:757`), and `wine.inf.in:419` sets that
  default. `get_cpu_dll_name` is called at `:850`; Wine resolves
  `BTCpuGetBopCode`, `BTCpuGetContext`, `BTCpuProcessInit`, `BTCpuSimulate`
  and the other `BTCpu*` exports (`:851-872`) and calls `pBTCpuProcessInit()`
  (`:878`). The active build patch
  `android/patches/test-bylaws/dlls_wow64_syscall_c.patch:35-44` adds an
  **`HODLL` env var** override before the registry lookup (`:41`);
  `arm64ec/dlls_wow64_syscall_c.patch` is commented out
  (`build-step-arm64ec.sh:272-273`) and the `test-bylaws` one is applied
  (`:378`). So i386 accepts `HODLL=wowbox64.dll` or registry
  `HKLM\Software\Microsoft\Wow64\x86` = `wowbox64.dll`. `wowbox64.def:3-21`
  exports the core `BTCpu*` names; its export list differs from Wine's optional
  notify/term lookups, so this pair is untested.
- Both CPU DLLs load from `C:\windows\system32` (the `.wcp` layout maps
  builtins from `lib/wine/aarch64-windows`). No `HODLL64` variable exists for
  the x64/ARM64EC path.

## App-private bootstrap module and wine-preloader 16 KB rebuild (2027-01-01)

Status: **Blocked**. The bootstrap module, launch contract, and preloader
rebuild workflow are host/CI prep only. No on-device `.exe` run exists.

### App-private bootstrap (`src/m3-bootstrap/`)

`src/m3-bootstrap/m3_bootstrap.h` is a C API compiled for Android as
`libpocketnt_m3_bootstrap.so` (bundled in the APK) and linked into the app as
a gated one-shot call. `pocketnt_m3_bootstrap_auto()` returns `SKIPPED` with no
log and no file changes unless all of these hold:
`<internalDataPath>/m3-bundle/proton-11.0-3-arm64ec.wcp` exists, the runtime
CPU gate passed, the data path is app-private, the host page size is 4096 or
16384, and `POCKETNT_M3_BOOTSTRAP` is not `0`. On x86_64 emulators the CPU
gate reports `n/a` (`gate_ok=0`), so the existing Vulkan triangle and JSON
report behavior stay untouched.

- `.wcp` extraction (`src/m3-bootstrap/m3_wcp.cpp`): Zstd streaming decode
  (facebook/zstd `v1.6.0`, pinned tarball SHA-256 in `CMakeLists.txt`, static
  link only into the M3 library) and a POSIX/PAX/GNU tar parser. It supports
  regular files, directories, relative symlinks, PAX `path`/`linkpath`/`size`
  headers, and GNU long names. It rejects absolute paths, `..`, symlink targets
  that escape the destination, writes through symlinks, hardlinks, device
  nodes, bad checksums, truncated Zstd streams, more than 12,000 entries, and
  more than 2 GiB extracted data. File modes are kept (no setuid/setgid bits).
- `pocketnt_m3_bootstrap_stage()` extracts into a staging directory under
  `<data_dir>/m3/`, checks the layout (`profile.json`,
  `lib/wine/aarch64-unix/ntdll.so`), checks both translator DLLs as PE with
  machine ARM64EC (`0xA641`), ARM64X (`0xA64E`), or ARM64 (`0xAA64`), copies them
  to `runtime/lib/wine/aarch64-windows/{box64ec.dll,wowbox64.dll}`, checks
  `m3-box64-wow64.reg` (both Wow64 keys with `box64ec.dll`/`wowbox64.dll`
  defaults, no `HODLL64`), and installs `runtime/` and
  `prefix/m3-box64-wow64.reg` with rename. Failures keep the previous runtime.
- Path policy (`src/path-gate/`): absolute paths only. `/sdcard`, `/storage`,
  `/mnt`, `/media`, `/data/media`, `..` traversal, and resolving symlinks to
  those paths are rejected for data and bundle directories. Nothing is
  executed and nothing is read from shared storage.
- Local check: the extractor parsed the real ignored
  `build/proton-wine-artifacts/proton-11.0-3-arm64ec.wcp` (`sha256
  2c4ac9a7...`) with 2,253 entries (2,228 files, 11 directories, 14 symlinks,
  899,460,680 bytes) and zero errors. Host tests create their own synthetic
  fixtures; no `.wcp`, `.dll`, or `.exe` is committed.
- Current limit: staging is synchronous on the app init path when a bundle is
  present. No bundle is shipped in the APK, so normal app startup does no work.
  Moving staging to a worker thread belongs to the M3 launcher UI work.

### `wine-preloader` 4 KB ELF: root cause and 16 KB fix plan

The only non-16 KB ELF in `proton-11.0-3-arm64ec.wcp` is
`lib/wine/aarch64-unix/wine-preloader` (`PT_LOAD` `p_align` `0x1000`; the other
34 ELFs are `0x4000`).

Root cause (source at `ad1a826e`, ignored `build/proton-wine-src`):
`configure.ac:1013` (`linux-android*`) sets
`WINEPRELOADER_LDFLAGS="-static -nostartfiles -nodefaultlibs -Wl,-Ttext=0x7d400000"`.
The upstream build script exports `LDFLAGS=... -Wl,-z,max-page-size=16384`
(`build-scripts/build-step-arm64ec.sh:52`), but the preloader's static link
does not apply that page size to its program headers, so the release binary
keeps the toolchain default 4 KB page alignment.

Rebuild fix (implemented in manual `m3-bionic-bundle.yml`): the workflow has
a separate `preloader-16k` job that downloads ONLY `loader/preloader.c`,
`loader/main.h`, and `include/wine/asm.h` from the pinned GameNative
`proton-wine` commit `ad1a826e2c9932c0a4478450ffecf8ba79245e52` (verified
against its pinned SHA-256), generates the preloader config headers, and
compiles with NDK r27c using the equivalent link flags:

```
-O2 -fno-builtin -fPIC -static -nostartfiles -nodefaultlibs \
  -Wl,-Ttext=0x7d400000 -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384
```

(The upstream source change is appending
`-Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384` to
`WINEPRELOADER_LDFLAGS` in `configure.ac`; `loader/Makefile.in:21` passes it
to the preloader link.) Local check on 2027-01-01 with NDK r27c:
`aarch64-linux-android29-clang` compiling `loader/preloader.c` at `ad1a826e`
with the base flags gives four `PT_LOAD` entries at `0x1000` (same as the
release); adding the page-size flags gives five `PT_LOAD` entries at `0x4000`
with valid offset/vaddr congruence. The `bundle` job downloads that artifact,
verifies every `PT_LOAD` is `0x4000`, installs it into the extracted audit tree
as `lib/wine/aarch64-unix/wine-preloader`, then runs the full 35-ELF audit and
ships it as `bundle/wine-preloader-16k` (the patched-tree gate reported
35/35 in manual run `53092395251`; the main CI does not run this manual
workflow).
`scripts/run-m3-device-smoke.sh` verifies and installs
`bundle/wine-preloader-16k` before pushing. No Wine binary is committed here.

Bypass/replacement fallback (implemented in the bootstrap for the current
release):

- On a 16 KB host page, if the extracted preloader fails the 16 KB ELF check
  (AArch64 ELF64 `ET_EXEC`/`ET_DYN`, every `PT_LOAD` `p_align >= 16384` and a
  multiple of 16384), the bootstrap uses an optional
  `<bundle>/wine-preloader-16k` when it passes the same check and installs it
  (`preloader=replaced-16k`).
- Otherwise it removes the 4 KB `wine-preloader` and the `bin/wine-preloader`
  symlink (`preloader=bypassed-4k`). Wine's `preloader_exec()`
  (`dlls/ntdll/unix/loader.c:548-575`) calls `execv` on the `-preloader`
  binary and falls through to `execv(argv[1])`, the PIE `wine` loader (`LOAD`
  align `0x4000`). Trade-off: without the preloader, Wine does not pre-reserve
  the low address ranges; the `wine` loader still starts.
- On 4 KB hosts the 4 KB preloader stays (`preloader=kept-4k`); an already
  16 KB preloader reports `ok-16k`.

Neither path has run on a 16 KB Android device yet. Milestone 3 stays
**Blocked** until real x86_64/i386 `.exe` stdout runs on an ARM64 phone.

## Milestone 3 contract (short form)

The full contract, spike findings, and host inventory are in
[docs/STATUS.md](../../docs/STATUS.md#milestone-3-architecture-contract-wine-arm64ec--new-wow64).

**App launch contract.** `src/m3-bootstrap/m3_launch.{h,cpp}` (host-tested by
`m3_launch_check`) builds a clean, non-executing plan connecting the Desktop/
Home UI to the M3 runtime: app-private `<data>/m3/runtime`,
`<data>/m3/prefix`, `<data>/m3/prefix/m3-box64-wow64.reg` and app-private
bundle path, no `HODLL64`, exact `Wow64\amd64`/`Wow64\x86` registry defaults
(`box64ec.dll`/`wowbox64.dll`), named-pipe permission flags (`0x0008000b`),
and a refusal when any check fails. It never fakes Windows `.exe` stdout and
never launches an `.exe` until the real runtime exists.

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
