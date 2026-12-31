# PocketNT Lab

PocketNT Lab is an Android NDK app and CI lab for a PC-game runtime on Android.
It reports the host page size, probes the active Vulkan driver at runtime, runs a
real offscreen Vulkan triangle, and tests driver selection and fallback paths.

Only Milestone 1 and Milestone 2 are implemented. The PC-game runtime layers
(Milestones 3 to 5) are not built yet. Milestone 3 (FEX-Emu) is blocked: the
pinned release fails to configure for Android. A runtime CPU feature gate is
in place; it is independent of FEX and does not make Milestone 3 complete. See
[docs/STATUS.md](docs/STATUS.md#milestone-3-blocker).

## Milestone status

| Milestone | Scope | Status |
| --- | --- | --- |
| 1 | Vulkan capability prober, CPU/page-size check, offscreen Vulkan triangle, host and emulator CI | Done. CI green on `main`. |
| 2 | Universal Vulkan ICD loader: runtime GPU-family detection, Adreno Turnip ZIP through adrenotools, system Vulkan default for Mali/Xclipse/PowerVR/unknown, PanVK opt-in, 16 KB ELF check, shared-storage block, fallback reasons, negative tests | Done. CI green on `main` at `00b7a6a3`. |
| 3 | CPU and runtime boundary: FEX-Emu pin, arm64-v8a and 16 KB check, CPU feature gate, x86_64 console binary test | Blocked. FEX-Emu `FEX-2612.1` fails Android CMake configure at `CMakeLists.txt:94`. Runtime CPU gate added and host-tested. No stubs. |
| 4 | DXVK Windows PE DLLs (`d3d11.dll`, `dxgi.dll`), BCn fallback, GPL and shader cache gating, RAM/VRAM cap, D3D11 triangle | Not started. |
| 5 | Oboe audio, controller/touch input | Not started. |

Details: [docs/STATUS.md](docs/STATUS.md)

## Pinned upstream versions

| Component | Pin | Use in this repo | Status |
| --- | --- | --- | --- |
| libadrenotools | `8fae8ce254dfc1344527e05301e43f37dea2df80` | Turnip loader for `arm64-v8a` (CMake FetchContent) | Used by Milestone 2. Matches upstream HEAD on 2026-12-31. |
| liblinkernsbypass | `aa3975893d83ef1bc84c321ec60c65fbf1287887` | Linker namespace hooks (submodule of libadrenotools) | Used by Milestone 2. Matches upstream HEAD on 2026-12-31. |
| FEX-Emu | `FEX-2612.1` (`89de358992ff7d14a789010f320d067866d9697d`) | Planned x86_64 runtime boundary | Tried for Milestone 3. Blocked: Android configure fails. Not integrated. |
| DXVK | `v2.7.1` (`c3dd74be6baec53786d4e064a572185b70347a17`) | Planned D3D11/DXGI PE DLLs | Planned for Milestone 4. Not integrated. Re-check the pin against the Milestone 3 ABI. |

Newest upstream DXVK release is `v3.2.1` (2026-12-08). The planned baseline is
`v2.7.1` because it matches the Vulkan 1.3 / Wine 8.14+ target. Re-check this at
Milestone 4.

## Build and test

Prerequisites: Linux, CMake 3.22 or newer, Ninja, Python 3, Android NDK r27c,
Android SDK `platforms;android-35` and `build-tools;35.0.0`, and a JDK with
`keytool`. CI caches NDK r27c at `~/android-ndk-r27c`.

Host build and unit tests:

```sh
cmake -S . -B build/ci -G Ninja
cmake --build build/ci -j
ctest --test-dir build/ci --output-on-failure
```

`arm64-v8a` libraries (includes the Turnip hooks):

```sh
ANDROID_NDK_HOME=/path/to/android-ndk-r27c ./scripts/build-pocketnt-lab.sh build/android
```

Debug APK (`arm64-v8a` by default):

```sh
ANDROID_HOME=/path/to/sdk ANDROID_NDK_HOME=/path/to/android-ndk-r27c \
  ./scripts/build-apk.sh build/apk
```

`x86_64` emulator APK:

```sh
ANDROID_HOME=/path/to/sdk ANDROID_NDK_HOME=/path/to/android-ndk-r27c \
  ABI=x86_64 ./scripts/build-apk.sh build/apk-emu
```

Checks:

```sh
./tests/ci-check.sh modes
./tests/ci-check.sh so-align build/android
./tests/ci-check.sh app-lib build/apk/native/libpocketnt_app.so
./tests/ci-check.sh apk-icon build/apk/pocketnt-lab-debug.apk
./tests/smoke-check.sh
```

Emulator run (needs `adb` and a running emulator):

```sh
./tests/run-emulator.sh          # 4 KB page emulator
./tests/run-emulator.sh shim-yes # 16 KB page emulator
```

More detail: [docs/BUILD-AND-TEST.md](docs/BUILD-AND-TEST.md)

## GPU support matrix

| GPU family | Detection (runtime properties) | Auto order | Opt-in path | Status |
| --- | --- | --- | --- | --- |
| Adreno (Qualcomm) | `adreno`, `freedreno`, `turnip`, `qcom`, `qualcomm` | Turnip ZIP, system Vulkan, vendor HALs, SwiftShader | `POCKETNT_VK_PROVIDER=turnip`, `POCKETNT_VK_ICD` | Policy tested on host. Runtime on Adreno not tested. |
| Mali (Arm) | `mali`, `panvk`, `panfrost` | System Vulkan, vendor HALs, SwiftShader | PanVK with `POCKETNT_VK_PROVIDER=panvk` | Policy tested on host. Runtime on Mali not tested. |
| Xclipse (Samsung) | `xclipse` | System Vulkan, vendor HALs, SwiftShader | `POCKETNT_VK_PROVIDER=xclipse` | Policy tested on host. Runtime on Xclipse not tested. |
| PowerVR (Imagination) | `pvr`, `powervr` | System Vulkan, vendor HALs, SwiftShader | `POCKETNT_VK_PROVIDER=powervr` | Policy tested on host. Runtime on PowerVR not tested. |
| Unknown vendor | No family match | System Vulkan, vendor HALs, SwiftShader | `POCKETNT_VK_ICD` | Policy tested on host. |
| Emulator SwiftShader | `ranchu`, `swiftshader`, `goldfish` | SwiftShader HAL, system Vulkan | `POCKETNT_VK_ICD` | CI tested on Android 35 x86_64, 4 KB and 16 KB pages. |

PanVK is never selected automatically. BCn texture support is reported (`bcn`),
but the software BCn fallback is not implemented yet (Milestone 4).

More detail and the Galaxy S26+ (Adreno 840) checklist:
[docs/GPU-SUPPORT.md](docs/GPU-SUPPORT.md)

## CI vs. real-device test gaps

CI verifies: host tests (`vk_host_check`, `cpu_gate_check`, `icd_loader_check`),
`arm64-v8a` build, 16 KB LOAD alignment of every `.so`, app library size (limit
102,400 B) and no libc++ dependency, APK icon resources, and the `x86_64` app
on Android 35 emulator images with 4 KB and 16 KB pages. The emulator tests
check the status line, the `PocketNT cpu:` gate line (reports `n/a` on
`x86_64`), `screen.png` pixels, 10 s alive check, SwiftShader triangle, and
five negative ICD/Turnip fallback cases.

Still needs a real phone: Adreno stock Vulkan, a real Turnip ZIP through
adrenotools and liblinkernsbypass, Mali/Xclipse/PowerVR drivers, PanVK opt-in,
hardware capability flags (`android_surface`, external memory fd, dma_buf, GPL,
BCn), device UI readability, and long-run stability. Milestones 3 to 5 features
are not in this build.

## Docs

- [docs/STATUS.md](docs/STATUS.md): milestone status, pins, CI vs. real-device gaps
- [docs/BUILD-AND-TEST.md](docs/BUILD-AND-TEST.md): build, checks, CI jobs, emulator scripts
- [docs/GPU-SUPPORT.md](docs/GPU-SUPPORT.md): driver policy matrix and Galaxy S26+ checklist
- [src/gpu-vk/README.md](src/gpu-vk/README.md): Vulkan driver layer details
