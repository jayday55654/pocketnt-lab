# Project Status

Audit date: 2027-01-01. Remote: https://github.com/jayday55654/pocketnt-lab,
default branch `main`.

Roadmap: [ROADMAP.md](ROADMAP.md) covers the universal all-phone
M3 -> M4 -> M5 blueprint, Windows 11-style shell, updates, and networking.

## Milestones

| Milestone | Scope | Status | Evidence |
| --- | --- | --- | --- |
| 1 | Vulkan capability prober, CPU/page-size check, offscreen triangle | Done | CI green on `main` (live status: GitHub Actions) |
| 2 | Universal Vulkan ICD loader, fallback tests, on-screen `VK_KHR_android_surface` triangle, JSON device report | Done | All four jobs green on `main` (live status: GitHub Actions; see CI section). |
| 3 | CPU and runtime boundary: Wine (ARM64EC + new WoW64) with Windows PE translator DLLs (Box64 v0.4.6 primary, FEX PE DLLs secondary) | Blocked | Standalone Bionic `Bin/FEX` spike (`287b5b89`) is Superseded. Box64 v0.4.6 and FEX PE DLL spikes ran in ignored `build/`; neither built (missing LLVM-MinGW). Manual `m3-box64-pe.yml` builds the Box64 PE DLLs on `ubuntu-22.04-arm` (run `53020935202`, artifact only). Manual `m3-wine-smoke.yml` run `53027783920` (success) ran real x86_64/i386 console `.exe` files under Hangover 12.0-rc3 Wine with Box64 v0.4.6 PE DLLs on `ubuntu-22.04-arm`: exit 0 and exact stdout `POCKETNT_M3_OK_X64` / `POCKETNT_M3_OK_I386`; Linux glibc host only. No Android/Bionic Wine host, no on-device `.exe` run. `cpu_gate_check` passed. Contract below; spike evidence in `BUILD-AND-TEST.md`. Bionic candidate audited, not integrated: GameNative `proton-wine` `ad1a826e` (release `proton-11.0-3-20261229` exists; host-page-aware, not 4 KB sub-page emulation; `.wcp` ships no CPU translator DLLs; no on-device run). Manual `m3-bionic-bundle.yml` has a `preloader-16k` job that rebuilds ONLY `loader/preloader.c` from pinned GameNative/proton-wine `ad1a826e` with NDK r27c and `-Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384`, verifies PT_LOAD `0x4000`, installs it into the extracted audit tree, ships it as `bundle/wine-preloader-16k`; manual run `53092395251` passed both jobs and audited `total=35 pass=35 fail=0` (main CI does not run this manual workflow); `scripts/run-m3-device-smoke.sh` verifies and installs `bundle/wine-preloader-16k`. App-private staging module `src/m3-bootstrap/` (Zstd+tar `.wcp` extraction, Box64 DLL + `m3-box64-wow64.reg` checks, no shared storage, no execution) and non-executing launch contract `m3_launch` are gated and host-tested (`m3_bootstrap_check` 89 checks, `m3_launch_check` 50 checks, app-private paths, no `HODLL64`, exact Wow64 keys, named-pipe flags `0x0008000b`); launch session wiring (`src/m5/launch_session.*`, `launch_session_check` 61 checks) prepares audio/network/input plus DXVK/VKD3D hook env, GPU-keyed shader-cache path, and budget caps behind the bundle/runtime gate and can spawn only an app-private `.exe` on ARM64 with a passing CPU gate (compiled/wired, pending real ARM64 phone test); no on-device run. No stubs. |
| 4 | DXVK Windows PE DLLs, BCn fallback, caps | Partial (helpers only) | Standalone host-tested helpers in `src/m4/`: software BCn decode BC1-BC7 (BC6H/BC7 included, `bcn_decode_check` 124 checks), GPU/compat metadata (`gpu_compat_check` 54 checks: adapter/vendor/driver, DxDiag-style 32-bit VRAM tier, older-Vulkan fallback flags, 256-color/D3D8/D3D9 flags with zero-copy presentation and D3D9 frame pacing, wired to BCn and memory budget), RAM/VRAM budget cap heuristic, persistent shader cache path/hash helper. Helpers feed the launch session env only (DXVK/VKD3D DLL overrides when present, GPU-keyed cache path, budget caps); no DXVK/D3D11 renderer or Vulkan integration yet |
| 5 | Oboe audio and controller/touch input | Partial (helpers + launch wiring only) | No Oboe/SDL3 audio linked (`integration=0`). Compact host-tested input layer (`input_layer_check` 46 checks) normalizes Android/SDL3 gamepad buttons/axes (ready for Windows.Gaming.Input-style pass-through) and trackpad mouse mode (tap=click, long-press=right-click, 1-finger scroll, 2-finger zoom). Host-tested probes and stub (`m5_readiness_check` 49 checks) detect AAudio/OpenSL ES/SDL3 libraries, report 48000 Hz / 192-frame (4 ms) config, track simulated underruns, and run clean init/teardown. Loopback TCP/UDP probe adds two queued UDP sends, ephemeral port reporting, localhost DNS, and IPv4/IPv6 dual-stack state. Launch session wiring (`launch_session_check` 61 checks) feeds audio, network, and input into the gated M3 launch flow; compiled/wired, pending real ARM64 phone test. No live controller/SDL3/audio connection yet |

Milestone 3 is **Blocked**. Its scope changed from a standalone Bionic
Linux-host `Bin/FEX` to Wine (ARM64EC + new WoW64) with Windows PE translator
DLLs: Box64 v0.4.6 (`box64ec.dll` + `wowbox64.dll`) as the primary 16 KB target
and FEX (`libarm64ecfex.dll` + `libwow64fex.dll`) as the secondary 4 KB-kernel
backend. A Bionic Wine candidate (GameNative `proton-wine` `ad1a826e`) was audited
on 2026-12-31; details are in `src/translator/README.md` and below. No Wine
code is integrated. The old spike (`287b5b89`) is Superseded. `src/translator/` holds notes
only; `drivers/` and `patches/` do not exist. Milestone 4 has standalone
host-tested helpers only (BC1-BC7 decode, GPU/compat metadata, budget/cache);
no DXVK/D3D11 integration exists yet. Milestone 5 has a host-tested input
normalization/trackpad helper and launch session wiring that prepares the
audio stub, network readiness, and input state; there is no live Oboe/SDL3
audio or controller connection yet. No stubs or placeholders exist. The CPU gate in `src/cpu-gate/`
is independent of the translator.

**v0.3.2-alpha M3 launch path fixes and S22 shortest-path runner (M3 still
Blocked):**
- `src/m3-bootstrap/m3_bootstrap.cpp` now stages the Wine prefix best-effort
  after the atomic runtime/registry swap: `dosdevices/c:` -> `../drive_c`,
  `dosdevices/z:` -> `/`, `box64ec.dll` + `wowbox64.dll` and core PE files
  (`ntdll.dll`, `reg.exe`, `wow64.dll`, `wow64win.dll`, plus i386 `ntdll.dll`
  into `syswow64`) in `system32`/`syswow64`. Files are only copied, never
  executed.
- `src/m5/launch_session.cpp` now sets `HOME` (`<data>/m3/home`) and `TMPDIR`
  (`<data>/m3/tmp`), defaults `WINEDLLOVERRIDES=mscoree,mshtml=`, and runs
  `wine reg import <prefix>/m3-box64-wow64.reg` before spawning the target
  `.exe`, so Wine loads the Box64 translators. Host tests cover the new prefix
  staging (`m3_bootstrap_check`) and wiring (`runtime_manifest_check`); no
  on-device run yet.
- New `scripts/m3-termux-run.sh`: one-command Termux runner for the S22 (no PC,
  no adb). Downloads the four pinned runtime files with exact size + SHA-256,
  extracts `.wcp` + `prefixPack.txz`, installs `wine-preloader-16k`, builds
  `libandroid-sysvshm.so` from pinned GameNative/proton-wine source
  (`android_sysvshm.c` sha256 `d64750d4...`), compiles `hello_x64.exe` /
  `hello_i386.exe` with Termux LLVM-MinGW, runs the real `.exe` markers, then
  launches Notepad on Termux:X11. New `docs/M3-SHORTEST-PATH.md` gives the
  step-by-step plan from `135f060` to a real Windows app on the S22.
- `v0.3.2-alpha` is versionCode 7 (manifest, native shell, release notes,
  User-Agent strings). M3 stays **Blocked** until the S22 run prints
  `POCKETNT_M3_OK_X64` and `POCKETNT_M3_OK_I386`.

**v0.3.1-alpha bug fixes (M3 still Blocked):**
- **BUG 1 `m3_bootstrap rc=-8` fixed:** the published `box64ec.dll` (SHA-256
  `2130271cb1ebec2992fc2e722609ee5a7df4c3bf1f518a34472e5f4f53a8f110`,
  5,315,584 B) is a valid ARM64EC/ARM64X hybrid PE: COFF machine `0x8664`,
  PE32+ (`0x20B`), 14 sections including `.hexpthk`/`.a64xrm`, Load Config
  directory RVA `0x4d4d50` size `0x138`, `CHPEMetadataPointer` at Load Config
  +200 = `0x1804d2830` (RVA `0x4d2830`), CHPE metadata version `1`.
  `wowbox64.dll` is machine `0xAA64`. The old `validate_pe` accepted only
  `0xA641`/`0xA64E`/`0xAA64`, so a valid ARM64EC hybrid returned
  `POCKETNT_M3_ERR_BAD_BINARY = -8`. `validate_pe` now accepts those machines
  and for `0x8664` requires PE32+ optional header (>=240 B, magic `0x20B`,
  >=11 data directories, nonzero image base/size), a valid Load Config
  directory, a mapped section table, a `CHPEMetadataPointer` VA inside the
  mapped image, and CHPE metadata version 1..3; plain x64 DLLs without CHPE
  metadata are rejected. Runtime files needed no republish. `m3_bootstrap_check`
  passes 89 checks (host test covers the real ARM64EC header layout and
  plain-x64/no-Load-Config/bad-CHPE rejection); the real published `box64ec.dll`
  and `wowbox64.dll` stage successfully (`rc=0`) on the host.
- **BUG 2 floating in-app Browser and downloader:** Get Programs and Chrome
  official pages no longer launch Android's external browser. `PocketntActivity`
  (`openInAppBrowser` / `openWebPage`) routes to the Desktop shell, which opens
  a real floating `Browser` window (`BrowserOverlay.java`, a `LinearLayout`
  hosting a real `WebView` plus Back/Fwd/Reload, URL bar and Go) inside the
  shell with drag/resize/min/max/close. A `DownloadListener` captures
  `.exe`/`.msi`/`.zip` downloads into app-private `downloads/` through
  `BrowserDownloader.java` (`.part` then rename, live progress %, Cancel) and
  shows a single "Install / Launch" button that enters the gated M3 launch
  flow when the runtime is ready. Non-http(s) schemes are blocked inside the
  WebView with zero external OS intents and no DownloadManager redirect. The
  emulator smoke opens Get Programs, taps the first row action (Google Chrome)
  to open its official page, verifies `shell: browser open in_app=1
  external_intent=0 url=`, `shell: window open id=browser`, `browser: load
  url=`, zero external `ACTION_VIEW` intent and `com.pocketnt.lab` still
  focused, checks Browser maximize/restore/close, and saves
  `screen-browser.png`; `runtime_manifest_check` passes 95 checks (static
  wiring checks for both fixes).

**v0.3.0-alpha one-tap setup, Chrome/Downloads and unified install flow (M3
still Blocked):** Setup & Checks has a plain-English first-run card that
auto-detects the page size (4 KB vs 16 KB) and free storage, recommends the
matching mode automatically, and has ONE big "Set Up Everything" button.
Downloads show "Step X of 3", overall percentage, Cancel and one-tap Retry;
errors are short friendly sentences with Retry or Repair Cache (never raw error
codes on screen), and technical logs plus "Import file manually" live under
the collapsible "Advanced / Details" toggle. A Desktop first-run banner offers
"Install All Resources" while the runtime is missing. The downloader checks
for at least 2 GB free first and explains low storage clearly. It is wired to
`RuntimeDownloader.java`. It reads `assets/config/runtime-manifest.json`
(byte-identical to `config/runtime-manifest.json`), which pins 3 required parts
/ 4 files with exact public HTTPS URLs, byte sizes and SHA-256:
`proton-11.0-3-arm64ec.wcp` (upstream GameNative/proton-wine tag
`proton-11.0-3-20261229`, 119,112,401 B) plus `box64ec.dll` (5,315,584 B),
`wowbox64.dll` (4,707,328 B) and `wine-preloader-16k` (28,688 B) from public
release tag `m3-runtime-v1` (published by
`.github/workflows/m3-runtime-release.yml`; the workflow stages the pinned
CI-built artifacts, verifies exact sizes and SHA-256 against
`config/runtime-manifest.json`, publishes the release, and verifies public
HTTP 200 + `SHA256SUMS.txt` without auth; the app downloads only the public
non-expiring release URLs and refuses any size/SHA-256 mismatch). Downloads run in the background to app-private `m3-bundle/<name>.part`
with live per-file progress %, cancel and retry; size and SHA-256 are checked
BEFORE moving to the final name. The downloader writes the strict
`m3-box64-wow64.reg` (`box64ec.dll` + `wowbox64.dll`) and automatically calls
`libpocketnt_m3_bootstrap.so`, which extracts and swaps `m3/runtime/` and
`m3/prefix/` atomically with rollback on failure and installs
`wine-preloader-16k` on 16 KB hosts. Manual SAF `.wcp` import stays as the
offline fallback under Advanced. Optional FEX-2612.1 (4 KB only), DXVK v3.2.1,
VKD3D-Proton v3.2 and SDL3 release-3.4.22 are listed honestly as
`tracked_not_downloaded` (no fake sizes or SHA pins). The public
`m3-runtime-v1` release assets are live with HTTP 200 without auth and match
`SHA256SUMS.txt`. On the x86_64 emulator the CPU gate is n/a, so bootstrap
stays skipped and reports that honestly; no binary is bundled in the APK and no
`.exe` stdout is claimed. Host `runtime_manifest_check` passes 95 checks. M3
remains **Blocked** until a real ARM64 phone prints x64/i386 `.exe` stdout.

**v0.3.0-alpha shell UX:** The Quick guide is plain-English onboarding with a
one-tap "Set Up Everything" button beside "Got it"; technical, license and M3
contract notes moved to Settings -> About / Advanced, and the dialog card no
longer draws a stray accent strip outside its rounded corner. Desktop icons
are slightly tighter with short built-in labels (Files, Search, Terminal,
Setup, Programs) and the corner shortcut badge is reserved for external/user
app shortcuts only. Chrome is pinned on Desktop and Start Menu (no Chrome
binaries in the APK): tap checks `drive_c/` for `chrome.exe` and launches it
through the M3 path, otherwise opens Setup -> Set Up Everything when the
runtime is missing, or the official page inside the in-app WebView download
handler (captured `.exe`/`.msi` lands in app-private `downloads/` with an
"Install Now" button). Files has a Downloads quick folder listing those
installers plus a prominent "Install Any .exe / .msi" button (also in Quick
Actions and the Start menu). Every Get Programs row has one obvious action
(Install / Downloading % / Checking / Open / Pin to Home): pinned direct URLs
download with progress/cancel, verify SHA-256, run in the active runtime and
auto-refresh Desktop/Start Menu; dynamic maker pages open inside the in-app
WebView. Every launch checks the runtime first and shows a friendly one-tap
"Set Up Everything" dialog instead of failing or crashing. Safe Mode, Thermal
Guard, Trackpad Mouse Mode, One-Finger-Draws and Performance HUD each carry a
plain-English one-line subtitle. Emulator smoke captures the Quick guide
(`screen-guide.png`) and Desktop for review.

## What Milestone 2 does

Milestone 2 detects the GPU family at runtime, tries ICDs in order, loads a user
Turnip ZIP only into app-private storage, rejects shared-storage ICDs and
non-16 KB ELF files, reports driver/caps and `PocketNT report: {...}` JSON, and
renders the on-screen `VK_KHR_android_surface` + `VK_KHR_swapchain` triangle
(logs `surface: PASS ...`; CPU status screen fallback). PanVK is opt-in only.

## Pinned upstream versions

| Component | Pin | Status |
| --- | --- | --- |
| libadrenotools | `8fae8ce254dfc1344527e05301e43f37dea2df80` | Used by `arm64-v8a` build (FetchContent in `CMakeLists.txt`). Upstream HEAD on 2027-01-01. |
| liblinkernsbypass | `aa3975893d83ef1bc84c321ec60c65fbf1287887` | Pulled by libadrenotools as a submodule. Upstream HEAD on 2027-01-01. |
| Box64 | `v0.4.6` (`585183f5d39a8d19a62ca65f8f7ac8d5acda6703`) | **Primary 16 KB-capable translator target**: Windows PE DLLs `box64ec.dll` (Box64EC) + `wowbox64.dll` (WoWBox64). Local x86_64 spike built nothing (missing LLVM-MinGW). Manual workflow `.github/workflows/m3-box64-pe.yml` builds both DLLs on `ubuntu-22.04-arm`. `v0.3.0-alpha` adds `.github/workflows/m3-runtime-release.yml`, which stages the pinned CI-built Box64 v0.4.6 PE DLL artifacts and `wine-preloader-16k`, verifies their exact sizes and SHA-256 against `config/runtime-manifest.json`, publishes them as public release assets under tag `m3-runtime-v1` (the app uses only these public non-expiring release URLs, never Actions artifact URLs), and verifies public HTTP 200 + `SHA256SUMS.txt` without auth. No Box64 code or DLL is committed or bundled in the APK. |
| FEX-Emu | `FEX-2612.1` (`89de358992ff7d14a789010f320d067866d9697d`) | **Superseded** for the standalone Bionic `Bin/FEX` spike (`287b5b89`). **Secondary 4 KB-kernel backend**: Windows PE DLLs `libarm64ecfex.dll` (x64 via HODLL64) + `libwow64fex.dll` (i386 via HODLL). Spike built nothing. Not integrated; no FEX code in the repo. |
| Wine (ARM64EC + new WoW64) | Bionic candidate: GameNative `proton-wine` `proton-11.0-3-20261229` (`ad1a826e2c9932c0a4478450ffecf8ba79245e52`), LGPL-2.1-or-later (fork; GitHub reports NOASSERTION). Linux ARM64 CI reference: Hangover `hangover-12.0-rc3` (`27d73d7c99b2976c422078c8f78a5fbd08f5f47f`) | Planned M3 core ABI (syscalls/unixcalls natively on ARM64; native Android Vulkan). Candidate audited, not integrated; no committed binaries. NDK r27d + bylaws LLVM-MinGW 20250920 + Termux sysroot build; `wineandroid.drv` disabled; release `.wcp` verified (`proton-11.0-3-arm64ec.wcp` 119,112,401 B) but ships no CPU translator DLLs. Linux ARM64 CI smoke host: Hangover Wine submodule `4ddf1ba125d126a583e064172e1c114a3f0e6de0`. Details in `src/translator/README.md`. |
| DXVK | `v3.2.1` (target v3.2+; SHA not yet pinned) | Zlib. Planned for Milestone 4. Not integrated. Tracked in `config/upstreams.json`. |
| VKD3D-Proton | target v3.2 (`v3.2` verified latest 2027-01-01; SHA not yet pinned) | LGPL-2.1. Planned for Milestone 4 (D3D12). Not integrated. Tracked in `config/upstreams.json`. |
| SDL3 | target 3.4.x (`release-3.4.22` verified latest stable 2027-01-01; SHA not yet pinned) | Zlib. Planned for Milestone 5 (controllers, hotplug, IME, audio). Not integrated. Tracked in `config/upstreams.json`. |
| Mesa Turnip / PanVK | advisory: mesa-26.3.3 (27.0-devel tracking) ([tags](https://gitlab.freedesktop.org/mesa/mesa/-/tags)) | MIT. Advisory only (no single GitHub release repo); custom ICDs for Adreno (Turnip) and Mali (PanVK). |
| ntsync-android | advisory: GameNative/ntsync-android `v0.2.0` (no GitHub releases) | LGPL-3.0. Advisory only; kernel-gated NTSync on 6.12/6.14+ with standard Wine sync fallback. |

Known upstream constraints (check at the start of Milestone 3 and 4):

- FEX-Emu: issue #3496 says FEX supports only 4 KB host pages (153 hardcoded
  4096 sites in 43 files; `FEX_PAGE_SIZE = 4096`). 16 KB kernels cannot run
  FEX natively; route them to Box64EC/WoWBox64. No FEX code is in this repo.
- Box64 v0.4.6: primary 16 KB-capable target, built as PE DLLs. Release notes
  call its non-4K handling workarounds, not proper 4 KB page emulation. PE
  DLLs set `box64_pagesize = 4096` and use Wine's `Nt*VirtualMemory` APIs;
  16 KB behavior depends on Wine's Unix layer. Not 100% of 4 KB games are
  expected to work on 16 KB yet.
- Wine: not built in this repo; no Android host integrated. Bionic candidate
  GameNative `proton-wine` `ad1a826e` (`proton-11.0-3-20261229`) is
  host-page-aware, not 4 KB sub-page emulation; release ships no CPU
  translator DLLs and no `wineandroid.drv`. 16 KB device behavior is
  unverified. Box64 PE DLLs build in `m3-box64-pe.yml`; no Android host loads
  them yet. No local shims or stubs.
- DXVK: latest upstream release is `v3.2.1` (2026-12-08); target `v3.2+` with
  low-VRAM eviction and Wayland pacing. VKD3D-Proton latest is `v3.2`; SDL3
  latest stable is `release-3.4.22`. Re-check with `scripts/check-upstreams.py`
  or the weekly `upstream-watch.yml`; bumps are never automatic.

### GameNative `proton-wine` `ad1a826e` audit (2026-12-31)

Source: tag `proton-11.0-3-20261229` at
`ad1a826e2c9932c0a4478450ffecf8ba79245e52` (Wine LGPL-2.1-or-later; fork,
GitHub reports NOASSERTION) in ignored `build/`; full evidence is in
`src/translator/README.md`.

- **16 KB verdict:** host-page-aware, not 4 KB sub-page emulation. Wine keeps
  `page_size = 0x1000` and per-4 KB protection, but `get_host_page_vprot` ORs
  the four entries per 16 KB host page and `mprotect_range` protects whole
  host pages. Sub-page protection can leak, partial frees/unaligned bases can
  fail, and Android disables kernel write-watch. Release ELFs are 16 KB LOAD
  aligned (`0x4000`), except `wine-preloader` (`0x1000`, see below).
- **Box64 interaction:** Box64 v0.4.6 PE DLLs hardcode `box64_pagesize = 4096`,
  read Wine's 4096 `PageSize`, and map/protect through `Nt*VirtualMemory`; they
  inherit Wine's sub-page limits. Untested on hardware.
- **Build/release:** upstream `.github/workflows/build-proton.yml` (NDK r27d,
  LLVM-MinGW 20250920, Termux sysroot, `--enable-archs=arm64ec,aarch64,i386
  --with-mingw=clang --enable-wineandroid_drv=no --with-vulkan`). Release
  `proton-11.0-3-20261229` has `proton-11.0-3-arm64ec.wcp` (119,112,401 B):
  773 ARM64X PE DLLs in `aarch64-windows`, `i386-windows`, Bionic
  `wineserver`/`ntdll.so` (RUNPATH `/data/data/com.termux/files/usr/lib`), no
  translator DLLs, no `wineandroid.drv`. `.wcp` is Zstandard-compressed tar
  (2,253 entries).
- **Translator loading:** x64/ARM64EC `dlls/ntdll/loader.c` reads
  `HKLM\Software\Microsoft\Wow64\amd64` default and loads
  `C:\windows\system32\<value>`; no `HODLL64`. i386 `dlls/wow64/syscall.c`
  reads `Wow64\x86`, plus active patch env override `HODLL`. Both registry
  defaults name FEX DLLs, which the release does not ship; Box64 loading is
  unproven on hardware.

### M3 Bionic smoke bundle and device runner (2026-12-31)

Status: **Blocked**. No on-device run has happened. Manual workflow
`.github/workflows/m3-bionic-bundle.yml` (`workflow_dispatch` only,
`permissions: contents: read`, `ubuntu-22.04-arm`) stages one lightweight
Android smoke-test bundle without rebuilding Wine:

- Downloads GameNative `proton-wine` release `proton-11.0-3-20261229` asset
  `proton-11.0-3-arm64ec.wcp` (119,112,401 B, SHA-256
  `2c4ac9a76fea23798b531db64ba3bfab97496afbc8e83af296a56847b5c2b9bc`) and
  verifies it is Zstandard-compressed tar (magic `28b52ffd`), not ZIP. Top
  level after extraction: `bin/`, `lib/`, `share/`, `prefixPack.txz`,
  `profile.json`; 2,253 tar entries. The workflow checks archive paths from
  the listing instead of guessing them.
- Builds Box64 v0.4.6 (`585183f5d39a8d19a62ca65f8f7ac8d5acda6703`)
  `box64ec.dll` + `wowbox64.dll` with pinned LLVM-MinGW
  `llvm-mingw-20260616-ucrt-ubuntu-22.04-aarch64` using the exact Release
  flags from `m3-box64-pe.yml`; cross-compiles `tests/m3-smoke/hello_x64.c`
  and `hello_i386.c` in the runner temp directory.
- Generates `m3-box64-wow64.reg` with both keys and no `HODLL64`:
  `HKLM\Software\Microsoft\Wow64\amd64` @=`box64ec.dll` (x64; loaded as
  `C:\windows\system32\box64ec.dll` by `dlls/ntdll/loader.c:4468-4500`),
  `HKLM\Software\Microsoft\Wow64\x86` @=`wowbox64.dll` (i386;
  `dlls/wow64/syscall.c`). `HODLL=wowbox64.dll` is documented as an i386-only
  fallback supported by the active patch; `HODLL64` does not exist in this
  Wine tree.
- **16 KB ELF audit (honest failure, 1 of 35):** `llvm-readelf -lW` over every
  ELF in the extracted `.wcp` requires each `PT_LOAD` `p_align` to be at least
  16384 and a multiple of 16384. 34 ELFs pass with `0x4000`; 1 fails:
  `lib/wine/aarch64-unix/wine-preloader` has `0x1000` (static ET_EXEC, no
  RUNPATH). No ELF is filtered out. The workflow records the full PASS/FAIL
  list in `wcp-elf-align.txt`, uploads artifact `m3-bionic-smoke-bundle`
  (`retention-days: 14`), then fails its final alignment gate, so the run
  status is failure while the artifact remains downloadable. The preloader is
  used by `dlls/ntdll/unix/loader.c` (`preloader_exec`), so executing `wine`
  on a 16 KB-page device may fail at `execv`; this is unverified on hardware.
- **RUNPATH / missing Termux libs:** 34 dynamic ELFs have RUNPATH
  `/data/data/com.termux/files/usr/lib` (Termux path, absent/inaccessible on
  a stock phone). `.wcp` NEEDED libraries not shipped by `.wcp` or core Android:
  `libandroid-sysvshm.so`, `libX11.so`, `libXext.so` (`winex11.so`);
  `libasound.so` (`winealsa.so`); `libpulse.so` (`winepulse.so`);
  `libavutil.so.59`, `libavcodec.so.61`, `libavformat.so.61` (`winedmo.so`);
  GStreamer/GLib libs (`winegstreamer.so`); `libc++_shared.so`
  (`lsteamclient.so`). The device script checks these up front and keeps the
  exact linker/dlopen stderr.
- `scripts/run-m3-device-smoke.sh` (mode 100755) accepts the extracted bundle
  directory and optional `ANDROID_SERIAL`, verifies `sha256.txt`, prints
  device ground truth first (`uname -a`, `getconf PAGE_SIZE`,
  `ro.product.model`, Android SDK/release, `/dev/ntsync` presence), extracts `.wcp` and
  `prefixPack.txz` on the host, stages common PE files in prefix `system32` /
  `syswow64` plus `box64ec.dll` / `wowbox64.dll` in system32 and
  `lib/wine/aarch64-windows`, pushes to `/data/local/tmp/pocketnt-m3` (never
  `/sdcard`), recreates `dosdevices/c:` and `z:`, imports the reg file, and
  runs both `.exe` files headless with `WINEDEBUG=+loaddll`, CRLF normalized.
  It strictly asserts exit 0 plus exact lines `POCKETNT_M3_OK_X64` and
  `POCKETNT_M3_OK_I386`; i386 retries with `HODLL=wowbox64.dll` only if the
  primary registry-default run fails. Logs are saved under
  `build/m3-device-logs/<UTC timestamp>/`.
- No Android device is attached to this workspace; the bundle has not been
  run on a phone. Milestone 3 stays **Blocked** until real x64 and i386 `.exe`
  stdout is observed on an ARM64 Android device.

### M3 app-private bootstrap and wine-preloader 16 KB plan (2027-01-01)

Status: **Blocked**. Prep work only; no on-device `.exe` run exists.

- `src/m3-bootstrap/` (`libpocketnt_m3_bootstrap.so` in the APK) stages the M3
  bundle inside app-private storage: Zstd+tar `.wcp` extraction (zstd `v1.6.0`
  pinned in `CMakeLists.txt`), PE checks for `box64ec.dll`/`wowbox64.dll`
  (ARM64EC/ARM64X/ARM64), `m3-box64-wow64.reg` checks (both Wow64 keys, no
  `HODLL64`), atomic `runtime/` install, and `prefix/m3-box64-wow64.reg`.
  Tar entries with absolute paths, `..`, escaping symlinks, writes through
  symlinks, hardlinks, or device nodes are rejected. Shared storage is blocked
  for data and bundle paths; nothing is executed.
- Gated entry `pocketnt_m3_bootstrap_auto()` skips with no log and no writes
  unless `<internalDataPath>/m3-bundle/proton-11.0-3-arm64ec.wcp` exists, the
  CPU gate passed, the host page size is 4 KB or 16 KB, and
  `POCKETNT_M3_BOOTSTRAP` is not `0`. x86_64 emulators report CPU gate `n/a`,
  so the Vulkan triangle and JSON report path are untouched.
- Local host check: the extractor parsed the real ignored `.wcp` (2,253
  entries, 899,460,680 bytes) with zero errors; `m3_bootstrap_check` passes
  89 checks (including the real ARM64EC header layout test).
- `wine-preloader` (`0x1000`, the only 4 KB ELF of 35): manual
  `m3-bionic-bundle.yml` now rebuilds ONLY `loader/preloader.c` at `ad1a826e`
  with NDK r27c and
  `-Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384`, verifies the
  output's `PT_LOAD` segments are `0x4000`, installs it into the audit tree,
  and ships it as `bundle/wine-preloader-16k`; manual run `53092395251`
  reported `# summary: total=35 pass=35 fail=0` with preloader `0x4000` (local
  NDK r27c compile check also gives `0x4000`). The bootstrap also
  implements the fallback: on a 16 KB host it installs an optional validated
  `<bundle>/wine-preloader-16k` (`replaced-16k`) or removes the 4 KB preloader
  and its `bin/` symlink (`bypassed-4k`) so Wine's `preloader_exec()` falls
  back to the PIE `wine` loader (`0x4000`). Details: `src/translator/README.md`.
  No on-device run exists.

## Milestone 4 helper building blocks (2027-01-01)

Standalone, host-tested helpers in `src/m4/`; they feed the launch session
configuration (not a DXVK/Vulkan renderer) yet:

- Software BCn decoder (`bcn_decode.{h,cpp}`): BC1-BC7 block and image decode
  with edge clipping, alpha modes, punch-through, BC6H signed/unsigned output,
  and BC7 mode handling. `bcn_decode_check` passes 124 checks.
- GPU/compat metadata (`gpu_compat.{h,cpp}`): adapter name, vendor, driver,
  32-bit/DxDiag-style VRAM tier, older-Vulkan fallback flags, and
  256-color/D3D8/D3D9 compat flags (zero-copy presentation, D3D9 frame-pacing
  targets), wired to BC1-BC7 decode selection and the memory-budget helper.
  `gpu_compat_check` passes 54 checks.
- RAM/VRAM budget cap heuristic (`mem_budget.{h,cpp}`): 6-24 GB RAM tiers,
  guest cap 2 GB (6 GB) to 7 GB (16 GB), VRAM cap 1.5-4 GB, shader cache cap
  192-512 MB, reduced by low available RAM. `mem_budget_check` passes 25
  checks.
- Persistent shader cache path/hash helper (`shader_cache.{h,cpp}`): SHA-256,
  version-keyed GPU/driver key, app-private
  `<data>/shader-cache/v<format>/<gpu-key16>/<pipeline-sha256>.bin` path, and
  safe directory creation; shared storage is rejected. `shader_cache_check`
  passes 31 checks.
- Manifest: `app/AndroidManifest.xml` now declares `INTERNET` and
  `ACCESS_NETWORK_STATE` for live network status in the desktop HUD and future
  online multiplayer. No online game, TLS, or external DNS runtime code
  exists yet; `src/m5/net_probe.{h,cpp}` checks loopback TCP/UDP (including two
  queued UDP sends), reports bound ephemeral ports, and reports localhost
  DNS plus IPv4/IPv6 dual-stack socket state for `pocketnt_probe` and the
  launch session. Real phone networking stays untested.
- M5 readiness probes and audio stub (`src/m5/audio_probe.{h,cpp}`,
  `net_probe.{h,cpp}`, `m5_readiness_check` 49 checks): `pocketnt_probe`
  prints `PocketNT audio: platform_ok=... backend=... integration=0
  sample_rate=48000 buffer_frames=192 buffer_ms=4 underruns=0 ...` (detects
  `libaaudio.so`, `libOpenSLES.so`, `libSDL3.so` with `dlopen`; never links or
  starts Oboe/SDL3 audio). The isolated audio stub validates rate/buffer
  (8000..192000 Hz, 16..4096 frames), rounds burst ms up, tracks underruns
  and rendered frames, and tears down cleanly while keeping `integration=0`.
  `PocketNT net: ready=... ephemeral_bind=1 tcp_port=... udp_port=...
  dns_ipv4=... dns_ipv6=... ipv6_loopback=... dual_stack=... dns="LOCALHOST
  V4" stack="V4=OK V6=OK DUAL=OK" status="TCP=OK UDP=OK QUEUED=OK"` covers
  loopback send/receive, two queued UDP sends, ephemeral port binding,
  localhost DNS resolution, and IPv4/IPv6 dual-stack socket state (no
  external traffic). Emulator probe logs show the AAudio backend with
  `integration=0` and `ready=1`. These probes change no smoke-mode code path
  and add no online runtime.
- Launch session wiring (`src/m5/launch_session.{h,cpp}`, `libpocketnt_session.so`
  in the APK, `launch_session_check` 61 checks): **compiled/wired, pending real
  ARM64 phone test**. The Setup M3 launch action builds the validated
  app-private launch plan first; a missing bundle/runtime/prefix/registry
  produces a clear Setup prompt and never crashes. When ready it fills GPU
  compat/DxDiag-style VRAM info, software BCn flag, RAM/VRAM/shader-cache caps,
  GPU/driver-keyed `DXVK_STATE_CACHE_PATH`/`DXVK_CONFIG`, DXVK/VKD3D-Proton
  `WINEDLLOVERRIDES` only when the DLLs exist in the app-private prefix, Wine
  prefix/loader/wineserver env, named-pipe flags, audio stub init/teardown,
  loopback/DNS network state, and gamepad/trackpad input normalization. Safe
  Mode disables DXVK/VKD3D overrides. A real `.exe` spawn requires an
  app-private target (`exe` string intent extra), ARM64, a passing CPU gate,
  and the `allow_spawn` runtime flag; child output goes to
  `<data>/m3/run/last-launch.log`, and no Windows stdout is ever faked.
  Real-device audio latency verification is still open: measure AAudio/Oboe
  callback latency and underruns on a phone once Oboe/SDL3 is linked.
- App UI model/screens (`src/app-ui/`, `libpocketnt_ui.so`, `ui_model_check`
  239 checks): see "App UI screens" below.

## Upstream watcher and 2026 stack pins

`config/upstreams.json` is the single source of truth for pinned tags/SHAs,
licenses, milestones and channels. `scripts/check-upstreams.py` (stdlib only)
checks each non-advisory entry against GitHub Releases (`--json` supported;
writes `has_updates` to `GITHUB_OUTPUT`), logs exact HTTP/network errors as
`CHECK_FAILED`, and never fakes `UP_TO_DATE`. Advisory entries with
`watch_releases` (PocketNT) are checked for new releases and reported as
`ADVISORY_UPDATE`/`ADVISORY_UP_TO_DATE`; manual advisory entries stay
`ADVISORY`. Release notes are classified into priority flags: CPU
translation/dynarec, 16 KB page size, Vulkan/DXVK/VKD3D-Proton, NTSync, frame
pacing, shader cache, networking/online multiplayer, and controller/USB/
Bluetooth. `.github/workflows/upstream-watch.yml` runs weekly (Monday 12:00
UTC) and on `workflow_dispatch` with least privilege (`contents: read`,
`issues: write`). If updates exist, it creates or updates one open issue
titled `Upstream Component Updates Available` (`upstream-update`) with
priority highlights; otherwise it does nothing. It never commits, merges or
pushes; never auto-merge, and any bump needs 4/4 CI + 16 KB alignment + M3
smoke checks. Current verified targets: DXVK `v3.2.1` (target v3.2+),
VKD3D-Proton `v3.2`, SDL3 `release-3.4.22`, Box64 `v0.4.6`, FEX
`FEX-2612.1`, proton-wine `proton-11.0-3-20261229`; Mesa 26.3.3/27.0-devel
(Turnip/PanVK), ntsync-android, and `everettjf/PocketNT` `v0.6.3` (`687ea46f9ea19364b6173c3369731743614fa21f`; GPL-3.0,
feature-parity reference only — do not copy code) are advisory. See
[ROADMAP.md](ROADMAP.md).

## Online Multiplayer & Networking checklist (M3/M5)

- [x] Android manifest permissions: `INTERNET` and `ACCESS_NETWORK_STATE` are
  declared in `app/AndroidManifest.xml` for live network status and future
  online multiplayer.
- [ ] Runtime networking prerequisites: no online/TLS code ships yet. Minimal
  loopback send/receive and two-queued-UDP-send readiness checks exist in
  `src/m5/net_probe.{h,cpp}` and run in `pocketnt_probe`; DNS, IPv4/IPv6
  `getaddrinfo`, and CA/TLS store work stay open.
- [ ] Wine/Bionic networking: DNS without a hardcoded `/etc/resolv.conf`
  assumption; IPv4/IPv6 `getaddrinfo`; system/bundled CA certificate store for
  HTTPS/TLS (store logins, patchers, cloud saves, matchmaking APIs).
- [ ] UDP/socket stability: PocketNT v0.5.6 parity (#876/#961) so unread UDP
  datagrams and long-lived lobbies do not freeze or break later sends. The
  host/emulator loopback probe only checks two queued sends before the first
  receive; Wine/Bionic lobby parity stays open.
- [ ] Local smoke plan after M3 device smoke passes: minimal loopback TCP/UDP
  plus DNS and HTTPS check under Wine.
- [ ] Honest boundary: covers standard online games, co-op, LAN, and titles
  whose developers officially opt into Proton/Linux anti-cheat; does not
  bypass kernel-level anti-cheat (use Moonlight/Sunshine PC streaming).

## Windows 11-style desktop shell & UX

Original, clean Windows 11-style desktop on Wine's virtual desktop; no Microsoft
ISO, trademarks, icons, wallpapers, or copied PocketNT GPL-3.0 code. Full plan:
[ROADMAP.md](ROADMAP.md).

- Shell: centered taskbar with tray/clock/battery/network, Start menu and pinned
  apps/games, desktop icons and right-click menu, Alt+Tab, minimize/maximize/
  resize, edge window snapping (#799), dark/light theme toggle.
- Utilities: file explorer for app-private `C:\` plus user-selected
  Downloads/SAF folder (never execute from `/sdcard`); Settings/Control Panel
  (resolution, 120 Hz, FPS cap, driver/translator selector, per-game profiles,
  audio, language/keyboard); live Task Manager/perf overlay (CPU, RAM, GPU API,
  FPS, thermals); shared Android <-> Windows clipboard.
- Input/display: full keyboard with Alt+Shift switching (#721), touchpad/pointer
  with drag/scroll, XInput + DirectInput gamepads, optional external display /
  DeX-style mode.
- Ergonomics: `.exe`/`.msi` installer launcher, shortcut creation, Wine prefix
  backup/reset, per-app overrides (Box64 vs FEX, Turnip/PanVK/system, crash
  fallback). See [ROADMAP.md](ROADMAP.md) for in-app Updates & Components.

## Visual shell v0.3.1-alpha (native Android Java)

`v0.3.1-alpha` (versionCode 6) keeps the `v0.3.0-alpha` one-tap setup,
Chrome/Downloads and unified install flow and fixes the real-device
`m3_bootstrap rc=-8` ARM64EC rejection plus replaces external browser launches
with the floating in-app WebView Browser/downloader described above. M3 stays
**Blocked**; no `.exe` stdout is claimed.

## Visual shell v0.3.0-alpha (native Android Java)

`v0.3.0-alpha` (versionCode 5) adds the one-tap 3-part M3 runtime downloader
while keeping all `v0.2.1-alpha` shell features intact (original code only,
zero PocketNT GPL-3.0 code, zero Microsoft/Windows icons or binaries):
- **Runtime downloader:** Setup & Checks shows a full-width "Download & Set Up
  Runtime" strip (with live per-file progress %, Cancel and Retry) above a
  3-column x 5-row checks grid; the download/cancel/retry actions are
  `setup_runtime_download` / `setup_runtime_cancel`. Required files use only
  pinned public HTTPS release URLs from `config/runtime-manifest.json`; strict
  size + SHA-256 on `.part` before move; automatic `m3_bootstrap` atomic
  staging with rollback and 16 KB `wine-preloader-16k` replacement; manual
  SAF `.wcp` import fallback unchanged. Optional M4/M5 resources tracked
  honestly and not downloaded.
- **Catalog and labels:** Get Programs status wording now shows "Not
  installed" / "Downloading %" / "Installed • Ready to run"; Start menu
  entries renamed "Setup & Checks" and "Cleanup / Cache Repair".
- **Blocked:** M3 stays Blocked until a real ARM64 phone proves x64/i386
  `.exe` stdout; x86_64 emulator reports CPU gate n/a and bootstrap skipped.

## Visual shell v0.2.1-alpha (native Android Java)

`v0.2.1-alpha` (versionCode 4) upgrades the original Java shell while keeping
original code only (zero PocketNT GPL-3.0 code, zero Microsoft/Windows icons or
binaries):
- **Desktop + Start menu:** smaller, cleaner shortcut icons with crisp labels;
  rounded Start menu with live search, Pinned grid, Recently added, and a
  scrollable 2-column Apps A-Z list (built-in tools, 27 catalog programs, C:
  apps) with instant refresh on install/pin; RTL mirroring for taskbar, Start
  menu and menus; Setup launch log geometry unchanged.
- **File Search window:** indexes real app-private `drive_c/` and persisted SAF
  D: in the background, instant filter, sortable Name/Path/Size/Date Modified,
  `N objects` counter, tap to open folders, launch gated `.exe`/`.msi`, or send
  other files to Android's "Open with" chooser (`PocketFileProvider` shares C:
  files read-only).
- **Get Programs:** 27 official programs in 6 ordered groups (Basics, Everyday
  Tools, Gaming, Dev & Coding, Media & Creative, Productivity) with rounded
  scrollable grouped rows, status (not installed / downloading % / ready /
  installed), Pin, Open site, Cancel/Download/Launch; official HTTPS pages only,
  no bundled `.exe`/`.msi`, 7-Zip SHA-256 pinned and verified. Manifest at
  `config/get-programs.json` and `assets/config/get-programs.json`.
- **Input & compat:** Trackpad Mouse Mode overlay with pointer speed slider
  (40-300%), captured-mouse delta mode, one-finger-draws toggle; hardware/
  Bluetooth right mouse button no longer triggers Android Back; window
  edge-resize highlight; self-healing cache with crash-marker quarantine
  (`shader_cache_launch_begin/end`); active network/VPN DNS state in `net_probe`
  and Setup; up to 4 GB VRAM advertised via gpu_compat/mem_budget; advisory
  PocketNT pin bumped to `v0.6.2` (`bca8a4948c8decd27fad4ef3e7fe2a94b69e658d`).
- **Still Blocked:** M3 remains Blocked until a real ARM64 phone proves
  x64/i386 `.exe` stdout. Emulator x86_64 has CPU gate n/a.

## Visual shell v0.2.0-alpha (native Android Java)

`v0.2.0-alpha` extends the original landscape visual shell in native Android
Java Views/Canvas (`app/java/com/pocketnt/lab/PocketShellView.java`,
`ShellDialog.java`, `PocketntActivity.java`, `ShellFiles.java`,
`ProgramDownloader.java`). `libpocketnt_app.so` stays under the 102,400 B
limit (70,152 B arm64-v8a, 70,120 B x86_64 emulator build), links no libc++,
and is untouched by font blobs; all text uses Android system anti-aliased
fonts. Art is original: procedural purple/indigo + magenta/orange wallpaper
drawn with gradients, Canvas vector icons, and an original pocketnt-lab
splash emblem. No Microsoft/Windows icons or wallpapers and no copied
PocketNT GPL-3.0 code are included.

### v0.2.0-alpha live wiring (2027-01-01)

Verified by a local x86_64 Android 35 emulator run (real phone behavior
remains unverified; Milestone 3 is still **Blocked**):

- **Floating multitasking windows:** Files, Setup & Checks, Get Programs,
  Terminal / Console, and Launch Log are real draggable, resizable,
  minimizable, maximizable, closable floating windows in the Desktop. The
  taskbar shows a button per open window; Task View lists open windows; Alt+Tab
  cycles the in-app window stack. Windows re-place safely on surface size
  changes. Maximize/restore, drag, resize, minimize/restore, and window focus
  were tapped and checked on the emulator.
- **Real File Explorer (`C:` & `D:`):** `C:` browses the real app-private
  `<data>/drive_c` directory (seeded README.txt, notes.txt, Games/ when
  missing); `D:` browses the user-picked SAF document tree with persisted
  `takePersistableUriPermission` (no broad storage permissions; survives
  force-stop/reinstall). Files shows real names, sizes, folders, Up/scroll;
  `.exe`/`.msi` taps start the gated M3 launch flow or the honest Setup
  prompt.
- **Real SAF hooks:** live `ACTION_OPEN_DOCUMENT_TREE` folder picker;
  `.wcp`/`.exe` importer copies the SAF file into app-private storage with
  progress/status and triggers real `libpocketnt_m3_bootstrap.so` extraction
  (x86_64 honestly reports skipped, rc=1, no fake output); real
  `ShortcutManager.requestPinShortcut` ("Files" shortcut confirmed on the
  launcher); real `FLAG_ACTIVITY_NEW_DOCUMENT | FLAG_ACTIVITY_MULTIPLE_TASK`
  "Window of its own" Activity.
- **Real Get Programs downloader:** HTTPS background download with redirects,
  live progress %, cancel, and SHA-256 + byte-size verification before saving
  into app-private `downloads/`. Pinned 7-Zip 25.01 x64
  (`7z2501-x64.exe`, 1,643,509 B, SHA-256
  `78afa2a1c773caf3cf7edf62f857d2a8a5da55fb0fff5da416074c0d28b2b55f`) was
  downloaded, verified on-device (device `sha256sum` matched the pin), and
  showed "Ready to run" with a Launch button wired to the M3 launch flow.
  No installer is bundled in the APK; other catalog entries open their
  official site.
- **M3 launch and Launch Log:** Desktop/Files/Get Programs "Launch" actions
  call the native gated launch contract (`nativeShellLaunch` →
  `pocketnt_m3_launch`, app-private paths, strict Wow64 registry, named-pipe
  flags, single-UID). Missing bundle/runtime fails cleanly, opens Setup with a
  one-tap Import Bundle (.wcp), and never fakes Windows `.exe` stdout. Real
  stdout/stderr/exit code stream into Launch Log / Terminal when a real ARM64
  bundle runs.
- **Live input and diagnostics:** Android `MotionEvent`/`KeyEvent` gamepad
  events route through the native normalization layer with a live Controller
  Tester in Setup; Trackpad Mouse Mode draws a real movable pointer with
  tap=click, long-press right-click, 1-finger scroll, 2-finger zoom; Setup
  surfaces live `pocketnt_probe` audio (AAudio / OpenSL ES / SDL3 detection,
  `integration=0`) and TCP/UDP loopback probe results (TCP/UDP/queued/bind/
  DNS/dual-stack).
- **Regression safety:** `--es mode smoke` (Vulkan triangle + JSON report) and
  `--es screen home|setup|desktop|splash|start|ui` are unchanged. The new
  `tests/run-emulator.sh` shell multitasking smoke captures
  `screen-files.png`, `screen-programs.png`, `screen-terminal.png`,
  `screen-launchlog.png`, `screen-windows.png`, and `screen-taskview.png`
  and checks landscape/non-blank pixels; local emulator run passed. CI
  verification of this release is tracked below.

The base `v0.1.1-alpha` shell features remain:

- **Boot:** landscape deep-navy splash with the original emblem and a short
  fade into the desktop. `--es screen splash` shows it directly for CI.
- **Desktop:** `sensorLandscape`; no top HOME/SETUP/DESKTOP tab bar in Desktop
  mode; no empty band above the taskbar; immersive sticky fullscreen via
  `WindowInsetsController` (API 30+) with legacy immersive flags and
  cutout/inset padding. Left shortcut grid: Files, Terminal / Shell, Setup &
  Checks, Get Programs, Settings, Trash plus user-pinned apps, with ellipsis
  labels, shortcut-arrow badges, and a long-press context menu.
- **Taskbar (48dp):** original 4-tile rounded Start button, Task View, Menu
  (≡) opening Quick Actions (Trackpad Mouse Mode, 100-350% Display Scaling,
  Setup & Updates, Performance HUD, Exit), tray icons, and live stacked
  `HH:MM` / `M/D/YYYY` clock. The Performance HUD is a small top-right corner
  overlay, OFF by default, toggled from Quick Actions.
- **Start menu:** rounded dark frosted-style card anchored bottom-left above
  the taskbar, live "Type here to search" field filtering Pinned and Recently
  added, Pinned grid (Files, Text Editor, Terminal, Task Monitor,
  Registry/Config, Setup & Updates, Get Programs, Settings, plus D:/app
  tiles), Recently added 2-column list, and footer avatar/Power.
- **Honest actions:** Setup & Checks shows real device data (page size,
  GPU/Vulkan, storage, M3 bundle status, live audio/network probe results,
  last launch, Controller Tester) with Re-check, SAF `D:` folder picker,
  Import .wcp/.exe, Run M3 bootstrap, Safe Mode, Thermal Guard, Terminal,
  Launch Log, Own window, and Pin to Home; Get Programs loads the curated
  `assets/config/get-programs.json` list (official URLs only) and downloads
  verified items; desktop app tiles open the M3 launch-contract dialog with
  "Open Setup & Checks" while the bundle/runtime is missing.
- **Compatibility:** `--es mode smoke` keeps the native Vulkan swapchain
  triangle, UI navigation smoke, and JSON report path unchanged (Java shell
  dialog is not created in smoke mode; native rendering skips periodic UI
  draws only when the Java shell is active). `--es screen
  home|setup|desktop|splash|start|ui` still works. `--es screen start` opens
  the desktop with the Start menu visible for CI.
- **Emulator checks:** `tests/run-emulator.sh` sets
  `immersive_mode_confirmations=confirmed`, waits for
  `shell: ready WxH orientation=landscape`, captures `screen-splash.png` and
  `screen-start.png`, checks every UI screenshot with both
  `tests/ci-check.sh ui-screen` and `ui-landscape`, and runs the v0.2.0
  shell multitasking smoke (floating windows, Files `C:`/`D:`, Setup,
  Programs, Terminal, Launch Log, Task View). Local x86_64 Android 35
  emulator runs verified splash, desktop, Start menu, live search typing,
  Quick Actions, context menu, M3 launch-contract prompt, Setup, Home,
  floating window operations, SAF picker/import, pinned shortcut, 7-Zip
  download/verify, trackpad, and smoke triangle navigation. Real Galaxy S26+
  / ARM64 phone behavior stays unverified.

## App UI screens (2027-01-01, model/UI ready)

`src/app-ui/` adds three original single-UID screens in `libpocketnt_ui.so`.
Default launch still renders the Vulkan triangle and report; tap the triangle,
press Back/Menu, or use `--es screen ui|home|setup|desktop`. Live in the UI:
Home empty state with SAF note, auto-tuned starter card, per-game settings
sheet (Box64 default / FEX on 4 KB only, driver, resolution, FPS 30/45/60/120,
upscaling Off/FSR, controller layout); Setup pinned list matching
`config/upstreams.json`, auto-check/channel toggles, SHA-256 status, honest
rollback `Not installed yet`; desktop shell with taskbar, Start menu,
shortcuts, dark/light theme, app-private `C:\` File Explorer, live HUD
(`page_size`, `cpu_gate`, GPU/driver, RAM, `android_surface`, battery, network,
thermal), and diagnostic bundle export. Safe Mode state, backups,
SHA-256 pack verify, auto-tune tiers, and thermal guard are model/UI only.
Waiting on a real ARM64 phone: game launch `.exe` stdout (Setup M3 launch is
now wired to `launch_session`, gated by bundle/runtime presence and Safe Mode),
real SAF import, rollback packs, translator/driver application, live audio
latency, and live controller/touch pass-through. Host tests (`ui_model_check`, 239
checks) cover the UI model, Setup live checks (page size, GPU/Vulkan, storage,
M3 bundle present/missing) with re-check and M3 bootstrap trigger when the
bundle exists, Get programs manifest/state machine, SAF tree validation -> D:,
100-350% display scaling clamp with crisp icons >250%, dark menu bar and
transparent surface flags, CJK fallback metadata, and request plumbing
(`own_window_request`, `pin_shortcut_request`, `saf_picker_request`). Local
x86_64 emulator smoke and emulator screenshots are in `tests/run-emulator.sh`;
the layout and 16 KB device behavior still need review on a real phone. See
[ROADMAP.md](ROADMAP.md).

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
| M3 | UDP error handling (#876/#961) | Partial: host/emulator loopback probe checks two queued UDP sends; Wine/Bionic lobby parity stays open. |
| M4 | GPU D3D9 + D3D11 + OpenGL paths | Partial: DXVK 3.2+ and VKD3D-Proton 3.2 are planned; host-tested BC1-BC7 software decode plus GPU/compat metadata (VRAM tier, older-Vulkan fallback, 256-color/D3D8/D3D9 flags, D3D9 frame-pacing targets) exist, no D3D renderer yet. |
| M4 | Persistent shader cache (#789) | Partial: host-tested app-private shader cache path/hash helper (`shader_cache_check`); launch session exports the cache env, DXVK runtime integration not done. |
| M4 | Async/deduped command submission (#790) | Not started. |
| M4 | Native ARM64 graphics/sound drivers (#791) | Partial: M2 loads native Vulkan/Turnip on Android; no audio. |
| M4 | Experimental Windows Vulkan bridge (#849) | Not started. |
| M5 | Gamepad compatibility fixes (v0.5.6) | Partial: host-tested Android/SDL3 gamepad button/axis normalization layer wired into the launch session; no live controller connection/pass-through on a phone yet. |
| M5 | Multi-language keyboard / Alt+Shift (#721) | Partial: CJK font-fallback metadata only; no IME/keyboard switching yet. |
| M5 | Window edge snapping (#799) | Not started. |
| M5 | Touch gestures | Partial: host-tested trackpad mouse mode (tap click, long-press right-click, 1-finger scroll, 2-finger zoom) wired into launch session pointer events; pending real phone pass-through. |

## Milestone 3 architecture contract (Wine ARM64EC + new WoW64)

Status: **Blocked**. Replaces the Superseded standalone Bionic `Bin/FEX` spike
(`287b5b892bf1d4a8c0f6ce62aaeafbae86ccb5fa`). No Wine, translator, or Windows
guest code is in this repo. No fake stubs.

**Goal.** Run real x86_64 and i386 Windows `.exe` files and Windows PE DLLs on
Android `arm64-v8a` inside Wine:

- **Core ABI:** Wine ARM64EC + new WoW64 PE modules (`wow64.dll`,
  `wow64win.dll`, `wow64cpu.dll`); no 32-bit Unix libraries. Android Vulkan
  stays native through `VK_KHR_android_surface` / `VK_KHR_swapchain`.
- **Primary translator:** Box64 v0.4.6 (`box64ec.dll` for x64, `wowbox64.dll`
  for i386), MIT.
- **Secondary translator:** FEX-2612.1 (`libarm64ecfex.dll` via HODLL64,
  `libwow64fex.dll` via HODLL), MIT, 4 KB kernels only; 16 KB kernels route to
  Box64EC/WoWBox64.
- **Milestone 4 alignment:** DXVK 3.2+ (Zlib) and VKD3D-Proton 3.2 (LGPL-2.1)
  PE DLLs: `arm64ec`/`x64` in `system32`, `x86` in `syswow64`.
- **Android rules:** all Android-side `.so` files and APK zip entries stay
  16 KB-aligned (`-Wl,-z,max-page-size=16384`); gate at runtime on
  `sysconf(_SC_PAGESIZE)`; app-private load paths only.

**Hard rules.** (1) No fake stubs: real upstream source built in CI or absent.
(2) No committed vendor binaries (APKs, DLLs, driver blobs, rootfs images) or
secrets; build outputs stay in ignored `build/`. (3) 16 KB alignment for every
Android `.so` and APK zip entry. (4) On 16 KB kernels route to Box64EC/WoWBox64
(not FEX); no shim for 4 KB sub-page emulation. (5) CPU gate stays
(`src/cpu-gate/`: ARMv8.0-A + FEAT_FP + FEAT_CRC32). (6) Shared storage
(`/sdcard`, `/storage`, `/mnt`, `/media`, `/data/media`) stays blocked for
loadable code. (7) Surface path must stay green. (8) Truthful status: M3 stays
**Blocked** until real gates pass.

**Acceptance gates.** G1 Build all real components from pinned source in CI
with 16 KB alignment. G2 Real x64/i386 console `.exe` files, compiled in CI and
never committed, print expected stdout and exit codes under Box64 (and FEX on
4 KB). G3 Real PE test DLL loads via `LoadLibrary`/`GetProcAddress`. G4 Page
size/memory rules: NTSync only if present, no forbidden RWX JIT mapping, CPU
gate reported. G5 Repo rules: no stubs/binaries/rootfs/secrets; modes and 16 KB
alignment green. Smoke contract: one ASCII line and known exit code per `.exe`,
assert exact stdout/exit code plus `+loaddll` evidence; failures are explicit,
never replayed logs.

**Open blockers.**

- `proton-wine` `ad1a826e` `.wcp` has no Android host in this repo, ships no
  translator DLLs, disables `wineandroid.drv`, and needs X11/server,
  `libandroid-sysvshm`, Vulkan, and registry setup. Manual
  `m3-bionic-bundle.yml` (with the `preloader-16k` job that rebuilds ONLY
  `loader/preloader.c` from `ad1a826e` using NDK r27c and the 16 KB page-size
  link flags, then installs it into the audit tree and ships it as
  `wine-preloader-16k`) and `scripts/run-m3-device-smoke.sh` exist; the manual
  workflow's 35/35 patched-tree audit passed in run `53092395251`
  (`total=35 pass=35 fail=0`), but no hardware run has been done. The
  published release `.wcp` still ships the 4 KB preloader; the bootstrap
  replacement/bypass fallback is in
  `src/translator/README.md`. Neither path has run on a device.
  Dynamic ELFs need Termux libraries via RUNPATH
  `/data/data/com.termux/files/usr/lib` that a stock phone lacks. App sandbox,
  preloader execution on 16 KB pages, and 4 KB guest pages on a 16 KB host are
  unproven.
- No translator PE DLL is loaded by an Android host. Box64 DLLs build in
  `m3-box64-pe.yml`; `m3-wine-smoke.yml` proves them on a Linux ARM64 host.
  FEX PE DLLs need LLVM-MinGW ARM64EC/AArch64 toolchains; this x86_64 host has
  neither. FEX supports only 4 KB host pages.
- Box64 v0.4.6 PE DLLs hardcode `box64_pagesize = 4096` and delegate mapping
  to Wine; Wine's `ad1a826e` OR-merges 4 KB guest protections per 16 KB host
  page, so sub-page protection/guard/write-watch is not fully emulated.
- Translator selection is registry-only for x64/ARM64EC (no `HODLL64`); i386
  supports `HODLL` (active patch) or `Wow64\x86`. Release evidence does not
  show this Wine loading Box64 DLLs; defaults name FEX DLLs, which are absent.
- No Windows `.exe` or PE test DLL is committed; the G3 PE test DLL is still
  absent. DXVK 3.2+, VKD3D-Proton 3.2, and SDL3 are not integrated.

## Historical Milestone 3 spike evidence

The Superseded standalone Bionic `Bin/FEX` spike and the Box64 v0.4.6 /
FEX PE DLL spike notes moved to
[BUILD-AND-TEST.md](BUILD-AND-TEST.md#milestone-3-spike-evidence-historical).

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
| `POCKETNT_VK_ICD` | Dev/probe-only custom ICD path override (strict 16 KB ELF check). The release app uses app-private paths only. |
| `POCKETNT_TURNIP_ZIP` | Explicit Turnip ZIP path (probe tests) |
| `POCKETNT_DATA_DIR` | App-private data dir (probe tests) |
| `POCKETNT_GPU_FAMILY` | Host test override: `adreno`, `mali`, `xclipse`, `powervr`, `swiftshader` |
| `POCKETNT_HOOK_DIR` | Override hook library dir for the Turnip loader |

## CI vs. real-device test gaps

CI runs on GitHub-hosted `ubuntu-latest` with Android 35 `x86_64` emulator
images and SwiftShader (CPU Vulkan), not a phone GPU. Live CI status is in
GitHub Actions for the latest `main` commit; `config/upstreams.json` is the
live source of truth for upstream pins. The `verify`, `android`, `emulator`,
and `emulator-16k` jobs cover both emulator images: both emulator jobs check
`surface: PASS ...` (1080x2400, SwiftShader Subzero), the `screen.png`
triangle pixels, alive 10 s, offscreen SwiftShader triangle, JSON report
schema, and five negative fallback cases (corrupt ICD, failed ICD
negotiation, 4 KB ICD, `/sdcard` ICD, corrupt Turnip ZIP).
`tests/run-emulator.sh` relaunches the app once if the emulator kills it with
no app crash record; an app crash or a second failure still fails.

CI-verified: host `ctest` (`vk_host_check`, `icd_loader_check`,
`cpu_gate_check`, `device_report_check`, `m3_bootstrap_check` 89 checks,
`m3_launch_check` 50 checks, `gpu_compat_check` 54 checks,
`input_layer_check` 46 checks, `m5_readiness_check` 49 checks,
`launch_session_check` 61 checks, `get_programs_check` 80 checks,
`bcn_decode_check` 124 checks, `mem_budget_check`, `shader_cache_check`,
`runtime_manifest_check` 95 checks, `ui_model_check` 239 checks),
`check-upstreams-test.py`, `arm64-v8a`
NDK r27c build with 16 KB LOAD alignment on every `.so` and on the `arm64-v8a`
`pocketnt_probe` binary, APK zip entry 16 KB alignment (`apk-align`: stored
`lib/*/*.so` entries at 16 KB data offsets), Turnip hooks in the APK, app
library size under 102,400 B with no libc++ dependency, and probe JSON
validation. Tag-triggered `.github/workflows/release.yml` builds and attaches
the arm64-v8a pre-release APK plus `SHA256SUMS.txt`.
Milestone 3 app-private bootstrap, the non-executing launch contract, and the
launch session wiring (audio stub, network/DNS state, input, DXVK/VKD3D hook
env, gated `.exe` spawn) are host-tested/compiled only (**compiled/wired,
pending real ARM64 phone test**); the manual `wine-preloader` 16 KB rebuild
workflow audited 35/35 in run `53092395251`. The app UI screens passed both emulator jobs in run
`53092379286`, including `screen-home.png`, `screen-setup.png`, and
`screen-desktop.png` non-blank pixel checks. From `v0.1.1-alpha` the same
emulator script also captures `screen-splash.png` and `screen-start.png` from
the native Java shell and requires landscape (`ui-landscape`) plus non-blank
pixel checks for all UI screenshots. From `v0.2.0-alpha` it also runs the
shell multitasking smoke and captures `screen-files.png`,
`screen-programs.png`, `screen-terminal.png`, `screen-launchlog.png`,
`screen-windows.png`, and `screen-taskview.png`. In the smoke Vulkan view, UI
frames are presented through the Vulkan swapchain (fullscreen textured
triangle; no `ANativeWindow_lock` on the Vulkan-owned window and no
`native_window_api_disconnect`); Back logs `ui: closed - back to Vulkan view`
and `surface: PASS ...`, restores the triangle pixels, and CI fails if
`VK_ERROR_NATIVE_WINDOW_IN_USE_KHR` appears in `ui-smoke.log`. No real device
run exists.

Needs a real phone:

- Adreno stock Vulkan and a real Turnip ZIP via libadrenotools/liblinkernsbypass
  (KGSL mapping and hooks); Mali, Xclipse, PowerVR drivers; PanVK opt-in.
- Real hardware caps (driver/vendor strings, IDs, API version, external memory
  fd, dma_buf, GPL, hardware BCn), on-screen triangle + device report from
  `scripts/pull-device-report.sh` on a real GPU, panel look/touch, thermal,
  suspend/resume, and long-run stability.
- Milestones 3 to 5 features (Wine ARM64EC + new WoW64, PE translator DLLs,
  x86_64/i386 `.exe` stdout from the launch session, DXVK, GPU metadata wired
  into rendering, Oboe audio and real-device latency/underrun measurement,
  phone DNS/IPv6 dual-stack/ephemeral-port behavior, live gamepad/touch
  pass-through, actual SAF picker result, pinned shortcut/window task
  behavior). Milestone 3 is blocked; no Wine or translator code is in this repo.
- Translator runtime on real Android hardware, untested without an ARM64
  device: JIT W^X/RWX mapping behavior (Box64EC dynarec allocates
  `PAGE_EXECUTE_READWRITE` in `src/os/os_wine.c:280-299`; FEX uses an RWX JIT
  buffer), SELinux policy for executable memory, real 16 KB kernel behavior
  (Wine 4 KB guest pages on 16 KB host pages, page-protection merging,
  `STATUS_DYNAMIC_CODE_BLOCKED`), and Vulkan swapchain/driver quirks on real
  GPUs with DXVK.
