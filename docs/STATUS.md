# Project Status

Audit date: 2026-12-31. Remote: https://github.com/jayday55654/pocketnt-lab,
default branch `main`.

## Milestones

| Milestone | Scope | Status | Evidence |
| --- | --- | --- | --- |
| 1 | Vulkan capability prober, CPU/page-size check, offscreen triangle | Done | CI green (run `52997012507`, commit `3aa11247`) |
| 2 | Universal Vulkan ICD loader, fallback tests, on-screen `VK_KHR_android_surface` triangle, JSON device report | Done | Run `52997012507` (commit `3aa11247`): all four jobs green; on-screen triangle passed on both emulator images (see CI section). |
| 3 | CPU and runtime boundary: Wine (ARM64EC + new WoW64) with Windows PE translator DLLs | Blocked | Standalone Bionic `Bin/FEX` spike (commit `287b5b89`) is Superseded. No Wine ARM64EC build, no PE translator DLL, no x86_64 Windows `.exe` run yet. Runtime CPU feature gate added and host-tested (`cpu_gate_check`). Contract below. No stubs. |
| 4 | DXVK Windows PE DLLs, BCn fallback, caps | Not started | No DXVK/D3D11 code or BCn fallback yet |
| 5 | Oboe audio and controller/touch input | Not started | No audio or input code yet |

Milestone 3 is **Blocked**. Its scope changed from a standalone Bionic
Linux-host `Bin/FEX` to Wine (ARM64EC + new WoW64) with Windows PE translator
DLLs. The old standalone Bin/FEX spike (commit `287b5b89`) is Superseded; see
"Milestone 3 architecture contract" and "Superseded: standalone Bionic Bin/FEX
spike" below. `src/translator/` holds notes only, and `drivers/` and `patches/`
do not exist yet. Milestones 4 and 5 are not started. Nothing in this repo
claims Milestones 3 to 5 are complete, and there are no translator, Wine, or
DXVK stubs or placeholders. The runtime CPU feature gate in `src/cpu-gate/` is
independent of the translator and does not make Milestone 3 complete.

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
  and fallback reason in logcat. `pocketnt_probe` also prints the same values
  as one `PocketNT report: {...}` JSON object (schema version 1).
- When a Vulkan driver is ready, the app renders a real triangle to the window
  through `VK_KHR_android_surface` and a `VK_KHR_swapchain` swapchain (clear
  color `(0.03, 0.06, 0.10)`, red/green/blue-cyan vertex colors) and logs
  `surface: PASS provider=... device="..." size=WxH format=... present=...
  images=N frame=N`. If the swapchain path fails, or no Vulkan driver is
  usable, the app falls back to the CPU-drawn status screen.
- Single-process rendering needs `VK_KHR_surface`, `VK_KHR_android_surface`,
  `VK_KHR_swapchain`, and a graphics queue with present support. External
  memory fd and dma_buf are required only for cross-process sharing.

## Pinned upstream versions

| Component | Pin | Status |
| --- | --- | --- |
| libadrenotools | `8fae8ce254dfc1344527e05301e43f37dea2df80` | Used by `arm64-v8a` build (FetchContent in `CMakeLists.txt`). Upstream HEAD on 2026-12-31. |
| liblinkernsbypass | `aa3975893d83ef1bc84c321ec60c65fbf1287887` | Pulled by libadrenotools as a submodule. Upstream HEAD on 2026-12-31. |
| FEX-Emu | `FEX-2612.1` (`89de358992ff7d14a789010f320d067866d9697d`) | **Superseded** for Milestone 3: standalone Bionic `Bin/FEX` spike (commit `287b5b89`) is closed. Not integrated; no FEX code in the repo. |
| Wine (ARM64EC + new WoW64) | Not pinned yet | Planned Milestone 3 base. No Wine source, PE translator DLL, or guest binary is integrated. |
| DXVK | `v2.7.1` (`c3dd74be6baec53786d4e064a572185b70347a17`) | Planned for Milestone 4. Not integrated. |

Known upstream constraints to check at the start of Milestone 3 and 4:

- FEX-Emu: upstream issue #3496 says FEX supports only 4 KB host pages (153
  hardcoded 4096 sites in 43 files). The standalone Bionic `Bin/FEX` spike is
  Superseded (see below). No FEX code is in this repo.
- Wine: the ARM64EC + new WoW64 path is not built for Android/bionic yet.
  Wine's Unix layer needs a bionic port. Check the ARM64EC and new WoW64 build
  requirements before code work.
- Windows PE translator DLL: not chosen and not built. A candidate must show
  real 16 KB host-page support on Android arm64 and must not rely on local
  shims.
- DXVK: newest upstream release is `v3.2.1` (2026-12-08). The planned `v2.7.1`
  pin matches the Vulkan 1.3 / Wine 8.14+ target. Re-check at Milestone 4.

## Milestone 3 architecture contract (Wine ARM64EC + new WoW64)

Status: **Blocked**. This contract replaces the Superseded standalone Bionic
`Bin/FEX` spike (commit `287b5b892bf1d4a8c0f6ce62aaeafbae86ccb5fa`). No Wine,
translator, or Windows guest code is in this repo. No fake stubs are added.

**Goal.** Run real x86_64 Windows `.exe` files and Windows PE DLLs on Android
`arm64-v8a` inside Wine:

- Wine is built for Android with an **ARM64EC** PE side. ARM64EC is
  Microsoft's ARM64 ABI that can call and be called by x64 code.
- Wine uses the **new WoW64** layer: WoW64 support lives in PE modules (for
  example `wow64.dll`, `wow64win.dll`, `wow64cpu.dll`) loaded in a 64-bit
  process. No 32-bit Unix libraries.
- The x86_64 CPU backend is one or more **Windows PE translator DLLs** loaded
  by new WoW64. It is not a Linux ELF process and needs no `FEXServer` or
  Linux rootfs.
- Windows `.exe` files and DXVK Windows PE DLLs load as Windows PE modules.
  DXVK itself is Milestone 4.

**Components and boundaries.**

| Layer | Module | Runs as | Contract |
| --- | --- | --- | --- |
| Android app | PocketNT app and `libpocketnt_gpu_vk.so` (`VK_KHR_android_surface` + `VK_KHR_swapchain` triangle) | Android ELF `.so`, `arm64-v8a`, 16 KB LOAD alignment | Owns the window, the Vulkan instance/device, and the on-screen swapchain. Proved on the emulator with the triangle. |
| Wine Unix layer | Wine's Unix-side libraries, ported to Android bionic | Android ELF `.so`, 16 KB LOAD alignment | The only layer that calls bionic/NDK APIs (threads, memory, window surface via `ANativeWindow`, file I/O). Does not exist yet. |
| Wine PE side | Wine builtin PE modules (ARM64EC) | Windows PE, ARM64EC | Real upstream Wine source built for ARM64EC. No copied Microsoft DLLs. |
| New WoW64 | WoW64 PE modules (for example `wow64.dll`, `wow64win.dll`, `wow64cpu.dll`) | Windows PE, ARM64EC | Runs x86_64 Windows code inside an ARM64EC Wine process without 32-bit Unix libraries. |
| Translator | Windows PE translator DLL(s): x86_64 CPU backend | Windows PE | Real translator built from public source. Source is not chosen or built yet. No stub. |
| Vulkan bridge | Wine's Vulkan bridge (PE module and Unix library) | Windows PE + Android ELF | Forwards Vulkan calls from Windows PE modules (DXVK in Milestone 4) to the app's Vulkan loader and the Android surface. |
| DXVK (`dxgi.dll`, `d3d11.dll`) | Windows PE DLLs | Windows PE | Milestone 4 only. Not part of Milestone 3. |

**Hard rules.**

1. No fake stubs. Every Wine, WoW64, translator, or DXVK module is real
   upstream source built in CI or it is absent. No placeholder exports and no
   fake PE DLLs.
2. No committed vendor binaries. No APKs, prebuilt Windows DLLs (Microsoft,
   DXVK releases), driver blobs, or rootfs images in git. Build outputs stay
   in ignored `build/`.
3. No secrets in files, logs, or commits.
4. 16 KB rule. Every Android ELF `.so` (app, Vulkan layer, Wine Unix
   libraries) must keep 16 KB LOAD alignment. PE DLLs are loaded by Wine, not
   by the Android linker.
5. 16 KB host pages. The translator runs on a 16 KB Android kernel. Upstream
   FEX issue #3496 says FEX supports only 4 KB host pages (153 hardcoded 4096
   sites in 43 files). Any translator candidate must show real 16 KB host-page
   support, not a shim.
6. Runtime CPU gate stays. `src/cpu-gate/` checks ARMv8.0-A + FEAT_FP +
   FEAT_CRC32 at runtime. It is a preflight check only. Re-check the CPU
   requirements against ARM64EC and the chosen translator.
7. Load paths. Wine, translator, and PE DLLs load from app-private storage
   only. Shared storage (`/sdcard`, `/storage`, `/mnt`, `/media`,
   `/data/media`) stays blocked for loadable code, as for ICDs.
8. Surface path. DXVK needs a working `VK_KHR_android_surface` +
   `VK_KHR_swapchain` path. The app's on-screen Vulkan triangle is the
   existing proof of that path; Milestone 3 keeps it green.
9. Truthful status. Milestone 3 stays **Blocked** until the acceptance gates
   below pass with real code. No partial claim.

**Acceptance gates for Milestone 3.** A gate passes only with real code and
real runs:

- G1 Build. Wine ARM64EC PE modules, new WoW64 PE modules, and the Wine Unix
  libraries build for Android `arm64-v8a` from a pinned upstream commit with
  NDK r27c, with all `.so` files at 16 KB LOAD alignment.
- G2 Guest `.exe`. A real x86_64 Windows console `.exe`, built from source in
  CI (never committed), runs under Wine with the PE translator DLL, prints its
  expected line, and returns its exit code.
- G3 PE DLL load. A real Windows PE test DLL, built from source in CI, loads
  in the same process (`LoadLibrary`/`GetProcAddress`) and returns expected
  results. This is the path DXVK will use.
- G4 16 KB host pages and memory rules. The guest run passes on the 16 KB
  page emulator image and on a 16 KB arm64 device, with no RWX JIT mapping
  that Android blocks, and reports the CPU gate.
- G5 Repo rules. No stubs, no vendor binaries, no rootfs images, no secrets
  in the tree; 16 KB alignment and script-mode checks stay green.

After Milestone 3, Milestone 4 adds DXVK PE DLLs and a D3D11 triangle on the
Android surface using the same PE load and surface path.

**Open blockers (facts, not solved):**

- No Wine ARM64EC Android/bionic build exists yet. Wine's Unix layer must be
  ported to bionic and the Android app sandbox.
- No translator PE DLL is chosen or built. FEX-Emu's Windows/WoW64 build is
  one possible candidate, but upstream FEX issue #3496 supports only 4 KB host
  pages, and the standalone Bionic spike showed compile and runtime blockers
  (below).
- No x86_64 Windows `.exe` or PE test DLL exists yet. Both will be built from
  source in CI, not committed.
- DXVK (Milestone 4) is not integrated.
- `src/translator/` has notes only. There is no translator code.

**Why the pivot.** Facts from the closed spike:

- Standalone Bionic `Bin/FEX` (Superseded, commit `287b5b89`) requires
  `FEXServer` and a Linux x86_64 rootfs at run time.
- It runs Linux x86_64 ELF guests only. It cannot host Windows `.exe` files
  and cannot load DXVK Windows PE DLLs.
- Upstream FEX issue #3496 says FEX supports only 4 KB host pages (153
  hardcoded 4096 sites in 43 files). 16 KB page devices are a project
  requirement.
- The spike built `Bin/FEX` only with local shims in ignored `build/` and never
  ran it. All spike files stay in ignored `build/` (including
  `build/m3-logs/`). No shim or patch is committed.

## Superseded: standalone Bionic Bin/FEX spike (2026-12-31)

Status: **Superseded** by the Wine ARM64EC + new WoW64 contract above.
Closed. No FEX code, shim, or patch is committed. All spike files stay in the
ignored `build/` folder (including `build/m3-logs/`).

A build-only spike ran in the ignored `build/` folder and added no FEX code to
the repo. It was not run on a device.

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
  of 4096"). The spike below lists the specific 16 KB blockers.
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

### Android feasibility spike (2026-12-31)

Setup: pinned source (`89de358992ff7d14a789010f320d067866d9697d`) in
`build/fex-src` with submodules; NDK r27c (`arm64-v8a`, `android-29`, Clang
18.0.3); CMake 4.5.2; Ninja; Release build. Local patch:
`build/m3-logs/fex-spike-port.patch`; forced-include shim:
`build/m3-logs/fex-android-shim.h` (not committed).

Result: with the CMake check bypassed and the fixes below, `Bin/FEX` builds and
links as an `arm64-v8a` PIE executable (4,926,240 bytes; needs only `libc.so`,
`libm.so`, `libdl.so`). It was not run: no arm64 device or emulator is here,
and `FEXServer` plus an x86_64 rootfs are needed at run time. The default link
gives LOAD alignment `0x1000` (4 KB), which fails the 16 KB rule; with
`-DCMAKE_EXE_LINKER_FLAGS="-Wl,-z,max-page-size=16384"` all three LOAD
segments are `0x4000` (16 KB).

Configure and build blockers (fixed locally for the spike only):

- CMake system check: `CMakeLists.txt:94` rejects
  `CMAKE_SYSTEM_NAME=Android`; a local one-line patch accepts `Android`.
- CPU tune: the default `TUNE_CPU=native` runs `Scripts/aarch64_fit_native.py`,
  which reads host `/proc/cpuinfo` and needs `pkg_resources` (absent in Python
  3.12). Configure fails at `CMakeLists.txt:583`. `-DTUNE_CPU=none` avoids it.
- glibc allocator hooks: `ENABLE_JEMALLOC_GLIBC_ALLOC=ON` fails on bionic
  (`malloc_usable_size` conflict at
  `External/jemalloc_glibc/pregen/include/jemalloc/jemalloc.h:297`, no
  `secure_getenv`; 50 objects failed). Use `-DENABLE_JEMALLOC_GLIBC_ALLOC=OFF`.
  Thunks need it, so `-DBUILD_THUNKS=OFF` was set.
- `std::atomic_ref`: absent from NDK r27c libc++ (no `__atomic/atomic_ref.h`;
  `__cpp_lib_atomic_ref` disabled). Used in `SpinWaitLock.h`,
  `WritePriorityMutex.h`, `SHMStats.h`, `ArchHelpers/Arm64.cpp`,
  `atomic_bitset.h`, `JIT.cpp`, and more;
  `Source/Windows/WOW64/Module.cpp:84` has a TODO for it. A shim on
  `__atomic_*` builtins was used. Without it, 103 objects failed with 986
  `atomic_ref` error lines.
- bionic header gaps: `getdents64` missing (`FileUtils.cpp:61,154`);
  `memfd_create` only for API 30+ (`EmulatedFiles.cpp:57`,
  `SeccompEmulator.cpp:215`); no `shm_open`/`shm_unlink`
  (`ThreadManager.cpp:32,82,119`); no `ELF32_ST_VISIBILITY`
  (`VDSO_Emulation.cpp:671`).
- `HAS_PROGRAM_INVOCATION_NAME`: bionic has no `program_invocation_name`, so
  CMake defines the macro empty and the `#if` at `ELFCodeLoader.h:931` fails.
- ELF types: NDK `<elf.h>` makes `Elf64_Addr` `unsigned long long` and
  `uint64_t` `unsigned long`; mixed `std::min`/`max` fail
  (`ELFCodeLoader.h:68-69`, `SyscallsSMCTracking.cpp:681-682`).
- `fextl::move_only_function`: the `static_assert` at
  `FEXCore/include/FEXCore/fextl/functional.h:55` fails with libc++ because
  `std::function` move assignment is not `noexcept`.

Runtime blockers for `arm64-v8a` and 16 KB pages (source review, not run):

- 4 KB host page model: `TypeDefines.h:9` sets `FEX_PAGE_SIZE = 4096` ("FEX
  assumes an operating page size of 4096"); 153 uses in 43 files. `GuestMmap`
  (`SyscallsSMCTracking.cpp:305-333`) passes guest 4 KB address, length, and
  offset to host `::mmap`; `GuestMprotect` (`:476`) passes guest length to
  `::mprotect`. On a 16 KB kernel the host needs 16 KB alignment, so guest x86
  ELF pages (4 KB) return `EINVAL` or get 16 KB granularity.
- Host VA probe: `FEXCore/Source/Utils/Allocator.cpp:124-125` maps 4096 bytes
  at `(1 << Bits) - 4096`, not 16 KB aligned; all probes fail and Release
  reaches `FEX_UNREACHABLE` (`:136`).
- JIT guard page: `SharedCodeBufferManager.cpp:25-28` mprotects the last 4 KB
  of the JIT buffer (not 16 KB aligned).
- Call-ret stacks: `ThreadManager.cpp:170-195` allocates 4 KB guard pages and
  mprotects `AllocBase + 4096`.
- Thread fault page: `InternalThreadState.h:90,125` uses `alignas(4096)` and
  a 4 KB `InterruptFaultPage`; `SignalDelegator.cpp:455,641,1062` and
  `Core.cpp:448` mprotect it as 4 KB.
- Signal alt stack: `SignalDelegator.cpp:1050-1062` mprotects the first 4 KB.
- SBRK guard: `Source/Common/Linux/SBRKAllocations.cpp:30-37` maps 4096 bytes
  at a 4 KB-aligned address and traps on failure.
- VDSO: `VDSO_Emulation.cpp:134,806,823-828` maps and protects in 4 KB units.
  (Guest auxv `AT_PAGESIZE=4096` is correct for an x86 guest.)
- Optional code cache: `CodeCache.cpp:981` remaps staging pages;
  `CodeCache.h:228` counts 4 KB pages.

Other runtime blockers (not page-size related; not run):

- JIT memory is RWX: `SharedCodeBufferManager.cpp:21` allocates a 16 MB buffer
  via `VirtualAlloc(Size, true)` = anonymous `PROT_READ|PROT_WRITE|PROT_EXEC`
  (`AllocatorHooks.h:117`). The comment at `SharedCodeBufferManager.cpp:61-75`
  says FEX uses RWX for JIT and MDWE blocks it. Android app use of RWX memory
  was not tested.
- `FEXServer`: `FEXInterpreter.cpp:449-452` starts or connects a separate
  `FEXServer` and exits on failure; not built here.
- RootFS: `FEXInterpreter.cpp:505-512` requires an x86_64 rootfs on AArch64;
  none is bundled.
- Thunks are off, so host Vulkan/GL forwarding is unavailable.
- `ELFCodeLoader.h:413-417` stops if `personality()` fails; `:823`
  `prctl(PR_SET_MM, PR_SET_MM_MAP)` needs capabilities (logs on failure);
  `FEXInterpreter.cpp:488-491` warns below kernel 5.15; `HostFeatures.cpp:31`
  reads `/sys/devices/system/cpu/cpuN/regs/identification/midr_el1` (apps may
  lack access).

Conclusion: FEX-Emu has no Android or bionic support in this pin. Local shims
make it link, but the 4 KB host page model, RWX JIT, `FEXServer`, thunks, and
rootfs are still open. That is why the standalone Bin/FEX path is closed as
Superseded and Milestone 3 pivots to Wine (ARM64EC + new WoW64) with Windows
PE translator DLLs.

### Runtime CPU feature gate (independent of the translator)

`src/cpu-gate/cpu_gate.{h,cpp}` is a real runtime check for the translator CPU
requirements listed in FEX-Emu `Readme.md`: ARMv8.0-A with FEAT_FP and
FEAT_CRC32. It does not build or run a translator and does not unblock
Milestone 3. Re-check the requirements against ARM64EC and the chosen
translator before Milestone 3 work starts.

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

## Device report JSON

`pocketnt_probe` prints one `PocketNT report: {...}` line with schema version 1.
Fields: `arch` (ABI, bits), `page` (host page size, 16 KB shim need), `elf`
(load alignment, 16 KB check), `cpu` (arm64, gate, hwcap, FEAT_FP, FEAT_CRC32,
missing features), `vulkan` (status, provider, path, driver, device, vendor,
IDs, API version, `android_surface`, `bcn`, `external_memory_fd`, `dma_buf`,
`gpl`, queue flags, `single_process`, `cross_process`, `software`, GPU family,
Turnip state, fallback reason), `triangle` (status and report), and `turnip`
(ready and report).

- Host schema test: `tests/device_report_schema.py` validates the JSON. Host
  ctest `device_report_check` validates five sample reports and rejects broken
  and inconsistent ones. The emulator run validates the probe's report line.
- Phone pull script: `./scripts/pull-device-report.sh [out.json]` pushes
  `build/apk/pocketnt_probe` and `build/apk/native/libpocketnt_gpu_vk.so`,
  runs the probe over adb, validates the JSON, and writes
  `build/device-report.json` (or the given path) plus a raw probe log next to
  it.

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

Run `52997012507` on commit `3aa11247`: `verify`, `android`, `emulator`, and
`emulator-16k` all passed.

- `emulator` (4 KB pages): `host_page=4096 requires_16k_shim=0`, `surface: PASS
  provider=system device="SwiftShader Device (Subzero)" size=1080x2400
  format=37 present=fifo images=4 frame=1`, screen check `vulkan_triangle
  bg=2041612 red=97917 green=145709 blue=111092`, app alive after 10 s,
  offscreen triangle `PASS swiftshader 256x256 colored=13778`, JSON report
  schema ok, five negative fallback cases ok.
- `emulator-16k` (16 KB pages): `host_page=16384 requires_16k_shim=1`, same
  `surface: PASS ...` line, screen check `vulkan_triangle bg=2041510
  red=97917 green=145709 blue=111092`, app alive after 10 s, offscreen
  triangle `PASS swiftshader 256x256 colored=13778`, JSON report schema ok,
  five negative fallback cases ok.
- Earlier runs: `52993194356` on `1070b23a` logged `surface: PASS ...` on both
  emulator images but failed the old screen check (wrong triangle colors,
  fixed in `82e79b19`). `52995725180` on `82e79b19` passed `verify`, `android`,
  and `emulator`; `emulator-16k` passed the triangle and screen check, then
  the emulator's own `system_server` crashed (`SIGSEGV` in
  `UserManager$4.recompute`) and the Android framework restarted, killing the
  app before the 10 s alive check. The app did not crash. Run `52998039154` on
  `1ca6b1fe` failed `emulator-16k` again: the triangle and screen check passed,
  then system mem-pressure killed the app (no app crash record in the crash
  buffer). `tests/run-emulator.sh` now relaunches the app once when the
  process is gone with no app crash record and repeats the surface, screen, and
  10 s alive checks; an app crash or a second failure still fails the job.

CI-verified:

- Host `ctest`: `vk_host_check` (ELF alignment, blocked paths, corrupt file),
  `icd_loader_check` (provider order per GPU family, Turnip ZIP rejection,
  host fallback), `cpu_gate_check` (CPU gate pass, blocked, and non-arm64
  cases), and `device_report_check` (JSON device report schema for arm64
  Adreno, x86_64 SwiftShader, blocked gate, 4 KB pages, and escaped strings;
  rejects broken and inconsistent reports).
- `arm64-v8a` build with NDK r27c; every `.so` has 16 KB LOAD alignment; the
  Turnip hooks `libmain_hook.so` and `libhook_impl.so` are packaged in the APK.
- App library size (under the 102,400 B limit; 89,384 B in the local NDK r27c
  build) and no libc++ dependency; APK icon resources.
- Emulator runs on 4 KB and 16 KB page images: status line, `PocketNT cpu:`
  gate line, on-screen `VK_KHR_android_surface` swapchain triangle
  (`surface: PASS ...` logcat line and `screen.png` pixel check of the red,
  green, and blue triangle on the clear color), 10 s alive check, SwiftShader
  offscreen triangle in the probe, five negative fallback cases (corrupt ICD,
  failed ICD negotiation, 4 KB ICD, `/sdcard` ICD, corrupt Turnip ZIP), and the
  probe's `PocketNT report:` JSON line validated against the schema.

Needs a real phone:

- Adreno stock Vulkan driver and a real Turnip ZIP loaded through
  libadrenotools/liblinkernsbypass (KGSL mapping and hooks).
- Mali, Xclipse, and PowerVR system Vulkan drivers, and PanVK opt-in.
- Real hardware capability values: driver/vendor strings, vendor ID, device ID,
  API version, external memory fd, dma_buf, GPL, hardware BCn.
- On-screen `VK_KHR_android_surface` swapchain triangle on a real GPU, and the
  JSON device report pulled from the phone with `scripts/pull-device-report.sh`.
- On-screen app look and touch behavior on a real panel.
- Thermal, suspend/resume, and long-run stability.
- Milestones 3 to 5 features (Wine ARM64EC + new WoW64 runtime, Windows PE
  translator DLLs, x86_64 Windows `.exe`, DXVK, BCn fallback, Oboe audio,
  input). Milestone 3 is blocked; no Wine or translator code is in this repo.
