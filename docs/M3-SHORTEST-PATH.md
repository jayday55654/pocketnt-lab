# Shortest path: main 135f060 -> a real Windows app on the Galaxy S22

Start point: `main` at `135f060` (all upstream pins current, four CI jobs green).
Current release: `v0.3.2-alpha` (versionCode 7), built from this tree.

## The gap

- The M3 runtime (GameNative/proton-wine `proton-11.0-3-20261229`, Bionic ARM64
  Wine) plus Box64 v0.4.6 PE DLLs (`box64ec.dll`, `wowbox64.dll`) are already
  published and pinned by size + SHA-256 in `config/runtime-manifest.json`.
- No real ARM64 phone has run a `.exe` yet, so Milestone 3 is still **Blocked**.
- The APK has no in-app display server. A visible Windows GUI app inside the
  APK needs X11 runtime libs + an X server in the app, or a rebuilt Wine Android
  display driver. The Bionic `.wcp` expects Termux's library path
  (`/data/data/com.termux/files/usr/lib`) and needs `libandroid-sysvshm.so` for
  `winex11.so`; Termux already provides `libX11`/`libXext` and the Termux:X11
  display app.
- The app launch path did not stage the prefix or import the Wow64 registry,
  and did not set `HOME`/`TMPDIR` (fixed in `v0.3.2-alpha`).

Shortest path = **Termux lane first** (one command on the S22, no Wine rebuild),
then fold the proof into the APK lane.

## Step 0 - done in the repo (`v0.3.2-alpha`)

1. `scripts/m3-termux-run.sh`: one-command S22 Termux runner (no PC, no adb).
   It downloads the four pinned runtime files, verifies size + SHA-256, extracts
   `.wcp` and `prefixPack.txz`, installs `wine-preloader-16k`, stages the prefix
   (`system32`/`syswow64` PE files, Box64 DLLs, `c:`/`z:` dosdevices), builds
   `libandroid-sysvshm.so` from pinned GameNative/proton-wine source
   (`android_sysvshm.c` sha256 `d64750d4...`, `sys/shm.h` sha256 `2f27ccff...`),
   compiles `hello_x64.exe` and `hello_i386.exe` with Termux LLVM-MinGW, runs
   `wine reg import`, proves the two `.exe` markers, then starts Termux:X11 and
   launches `notepad.exe`.
2. App-side M3 launch fixes: `m3_bootstrap` stages prefix dosdevices + core PE
   and translator files; `session_launch` sets `HOME`/`TMPDIR` and runs
   `wine reg import <prefix>/m3-box64-wow64.reg` before the target `.exe`.
3. This plan in `docs/M3-SHORTEST-PATH.md`.

## Step 1 - on the S22: install Termux + Termux:X11 (once)

Install the Termux app and the Termux:X11 app (F-Droid or their GitHub
releases). Then in Termux:

```sh
pkg update
pkg install -y git python curl tar zstd xz-utils clang lld llvm-mingw-w64 x11-repo
pkg install -y libx11 libxext termux-x11-nightly libc++
git clone https://github.com/jayday55654/pocketnt-lab.git
cd pocketnt-lab
git checkout v0.3.2-alpha
./scripts/m3-termux-run.sh
```

## Step 2 - on the S22: read the proof

The runner prints and logs:

- `hello_x64.exe`: exit 0 + exact line `POCKETNT_M3_OK_X64`; `+loaddll` shows
  `box64ec.dll`.
- `hello_i386.exe`: exit 0 + exact line `POCKETNT_M3_OK_I386`; `+loaddll` shows
  `wowbox64.dll`.
- `POCKETNT_M3_TERMUX_RESULT x64=PASS i386=PASS`.
- Then it starts `termux-x11 :0`; open the Termux:X11 app and the real Windows
  `notepad.exe` window appears. `--no-gui` skips this, `--app <file.exe>`
  launches another app-private `.exe`.

Logs are saved in `~/pocketnt-m3/logs/<timestamp>/`. Keep them.

If a step fails, the script stops with the exact error and keeps the logs
(`hello_x64.log`, `hello_i386.log`, `reg-import.log`, `gui.log`); send those
lines back to get the fix.

## Step 3 - on the S22: APK console proof

Install the `v0.3.2-alpha` arm64-v8a pre-release APK. Setup & Checks ->
Download & Set Up Runtime (four pinned files). Copy a real console `.exe` (for
example the `hello_x64.exe` the runner compiled) into app-private storage and
launch it from Files. The launch now sets `HOME`/`TMPDIR`, imports the Wow64
registry and runs `wine <file.exe>`; the Launch Log shows the real stdout and
exit code. Milestone 3 flips from **Blocked** to **Done** only after real S22
logs show the markers.

## Step 4 - next repo steps after the proof

1. Visible Windows apps inside the APK: stage the Termux X11 runtime libs
   (`libX11.so`, `libXext.so`, `libxcb.so`, ...) next to `winex11.so` with an
   `$ORIGIN` RUNPATH and add an in-app X11 display server (or rebuild the Wine
   Android display driver) - not in `v0.3.2-alpha`.
2. Then M4 (DXVK/VKD3D-Proton PE DLLs, Vulkan/Turnip on the S22) and M5
   (audio, controller/touch).

## Why this is the shortest path

No Wine rebuild, no new Android SDK/NDK build, no root, no PC. The existing
pinned runtime and Box64 DLLs run inside Termux with libraries Termux already
ships, and Termux:X11 gives the S22 a real X display for `winex11.so`.
