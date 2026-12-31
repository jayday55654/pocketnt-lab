# Project Status

Audit date: 2026-12-31. Remote: https://github.com/jayday55654/pocketnt-lab,
default branch `main`.

## Milestones

| Milestone | Scope | Status | Evidence |
| --- | --- | --- | --- |
| 1 | Vulkan capability prober, CPU/page-size check, offscreen triangle | Done | CI green on `main` |
| 2 | Universal Vulkan ICD loader and fallback tests | Done | CI run `52925007661` on commit `00b7a6a3`: `verify`, `android`, `emulator`, `emulator-16k` all green |
| 3 | CPU and runtime boundary (FEX-Emu) | Blocked | FEX-Emu `FEX-2612.1` (`89de358992ff7d14a789010f320d067866d9697d`) fails Android CMake configure at `CMakeLists.txt:94`. Runtime CPU feature gate added and host-tested (`cpu_gate_check`). 2026-12-31 build spike links `Bin/FEX` with local shims in ignored `build/`; it was not run and 16 KB page, RWX JIT, and bionic blockers remain. No FEX code, console test, or 16 KB arm64 run yet. No stubs. |
| 4 | DXVK Windows PE DLLs, BCn fallback, caps | Not started | No DXVK/D3D11 code or BCn fallback yet |
| 5 | Oboe audio and controller/touch input | Not started | No audio or input code yet |

Milestone 3 is blocked by upstream FEX-Emu (see "Milestone 3 blocker" below).
`src/translator/` holds notes only and `drivers/` and `patches/` do not exist
yet. Milestones 4 and 5 are not started. Nothing in this repo claims
Milestones 3 to 5 are complete, and there are no FEX-Emu stubs or
placeholders. The runtime CPU feature gate in `src/cpu-gate/` is independent
of FEX and does not make Milestone 3 complete.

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
| FEX-Emu | `FEX-2612.1` (`89de358992ff7d14a789010f320d067866d9697d`) | Tried for Milestone 3. Blocked: stock Android configure fails at `CMakeLists.txt:94`; 2026-12-31 spike links `Bin/FEX` with local shims only (not run). Not integrated. |
| DXVK | `v2.7.1` (`c3dd74be6baec53786d4e064a572185b70347a17`) | Planned for Milestone 4. Not integrated. |

Known upstream constraints to check at the start of Milestone 3 and 4:

- FEX-Emu: the pinned build rejects Android as a CMake system name before it
  compiles any code, and FEX assumes 4 KB host pages. The 2026-12-31 spike
  builds `Bin/FEX` with local shims but finds 16 KB page, RWX JIT, and bionic
  blockers. Milestone 3 is blocked; see "Milestone 3 blocker" below. No fake
  stubs are added.
- DXVK: newest upstream release is `v3.2.1` (2026-12-08). The planned `v2.7.1`
  pin matches the Vulkan 1.3 / Wine 8.14+ target. Re-check at Milestone 4.

## Milestone 3 blocker

Status: blocked. No FEX-Emu code or x86_64 console binary test is in this
repo. The runtime CPU feature gate is present (see below), but no FEX run uses
it yet. No fake stubs are added. A build-only spike ran in the ignored
`build/` folder (see "Android feasibility spike" below) and added no FEX code
to the repo.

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

Status: Milestone 3 stays blocked. This spike added no FEX code to the repo and
did not run FEX. All spike files are in the ignored `build/` folder.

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
rootfs are still open. Milestone 3 stays blocked.

### Runtime CPU feature gate (independent of FEX)

`src/cpu-gate/cpu_gate.{h,cpp}` is a real runtime check for the translator CPU
requirements in FEX-Emu `Readme.md`: ARMv8.0-A with FEAT_FP and FEAT_CRC32.
It does not build or run FEX and does not unblock Milestone 3.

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

- Host `ctest`: `vk_host_check` (ELF alignment, blocked paths, corrupt file),
  `icd_loader_check` (provider order per GPU family, Turnip ZIP rejection,
  host fallback), and `cpu_gate_check` (CPU gate pass, blocked, and non-arm64
  cases).
- `arm64-v8a` build with NDK r27c; every `.so` has 16 KB LOAD alignment; the
  Turnip hooks `libmain_hook.so` and `libhook_impl.so` are packaged in the APK.
- App library size (74,728 B on `arm64-v8a`, limit 102,400 B) and no libc++
  dependency; APK icon resources.
- Emulator runs on 4 KB and 16 KB page images: status line, `PocketNT cpu:`
  gate line, `screen.png` pixel check, 10 s alive check, SwiftShader triangle
  (`colored=13778`), and five negative fallback cases (corrupt ICD, failed ICD
  negotiation, 4 KB ICD, `/sdcard` ICD, corrupt Turnip ZIP).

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
  Milestone 3 is blocked on upstream FEX-Emu Android support.
