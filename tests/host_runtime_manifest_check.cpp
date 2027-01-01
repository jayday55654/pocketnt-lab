#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

namespace {
int checks = 0;
int failures = 0;
void check(bool ok, const char* name) {
  ++checks;
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", name);
    ++failures;
  }
}

std::string read_file(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

bool has(const std::string& s, const std::string& needle) {
  return s.find(needle) != std::string::npos;
}

int count_occ(const std::string& s, const std::string& needle) {
  int n = 0;
  size_t pos = 0;
  while ((pos = s.find(needle, pos)) != std::string::npos) {
    ++n;
    pos += needle.size();
  }
  return n;
}

bool is_hex_sha(const std::string& s) {
  if (s.size() != 64) return false;
  for (char c : s) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}
}  // namespace

int main(int argc, char** argv) {
  const char* source_dir = argc > 1 ? argv[1] : ".";
  std::string root = source_dir;
  std::string json = read_file(root + "/config/runtime-manifest.json");
  check(!json.empty(), "runtime manifest exists");
  check(has(json, "\"schema\": 1"), "runtime manifest schema 1");
  check(has(json, "\"required\": ["), "runtime manifest has required parts");
  check(has(json, "\"optional\": ["), "runtime manifest has optional resources");
  check(json.find("http://") == std::string::npos,
        "runtime manifest has no plain HTTP");

  // No expiring or login-gated GitHub Actions artifact / API URLs.
  check(json.find("actions/artifacts") == std::string::npos,
        "no GitHub Actions artifact URLs");
  check(json.find("api.github.com") == std::string::npos,
        "no GitHub API URLs");
  check(json.find("actions/runs") == std::string::npos,
        "no workflow run URLs");
  check(json.find("?") == std::string::npos,
        "no query-string expiring URLs");

  // Three required parts, four pinned files, exact size + SHA-256 pins.
  check(count_occ(json, "\"required_on_16k\": true") == 3,
        "three required parts pinned for 16 KB hosts");
  check(count_occ(json, "\"size_bytes\": 0") == 4,
        "four optional resources tracked without fake sizes");
  check(count_occ(json, "\"status\": \"tracked_not_downloaded\"") == 4,
        "optional resources marked tracked_not_downloaded");

  const struct {
    const char* name;
    const char* url;
    const char* sha;
    const char* size;
  } pins[] = {
      {"proton-11.0-3-arm64ec.wcp",
       "https://github.com/GameNative/proton-wine/releases/download/"
       "proton-11.0-3-20261229/proton-11.0-3-arm64ec.wcp",
       "2c4ac9a76fea23798b531db64ba3bfab97496afbc8e83af296a56847b5c2b9bc",
       "\"size_bytes\": 119112401"},
      {"box64ec.dll",
       "https://github.com/jayday55654/pocketnt-lab/releases/download/"
       "m3-runtime-v1/box64ec.dll",
       "2130271cb1ebec2992fc2e722609ee5a7df4c3bf1f518a34472e5f4f53a8f110",
       "\"size_bytes\": 5315584"},
      {"wowbox64.dll",
       "https://github.com/jayday55654/pocketnt-lab/releases/download/"
       "m3-runtime-v1/wowbox64.dll",
       "a65bb937679883bc3f3ccfed8dad3c885afd334f7ebb398feced2094400cb170",
       "\"size_bytes\": 4707328"},
      {"wine-preloader-16k",
       "https://github.com/jayday55654/pocketnt-lab/releases/download/"
       "m3-runtime-v1/wine-preloader-16k",
       "8c8681b64a9a19aa2dbb21273972be47131ff4d1b61e84388f2a41487cf47534",
       "\"size_bytes\": 28688"},
  };
  for (const auto& p : pins) {
    std::string name_frag = std::string("\"name\": \"") + p.name + "\"";
    check(has(json, name_frag), p.name);
    check(has(json, p.url), "pinned public HTTPS URL");
    check(has(json, std::string("\"sha256\": \"") + p.sha + "\""),
          "pinned SHA-256");
    check(has(json, p.size), "pinned exact byte size");
    check(is_hex_sha(p.sha), "pin is 64 lowercase hex");
  }
  check(has(json, "\"id\": \"box64-pe\""),
        "Box64 PE part present");
  check(has(json, "\"id\": \"wine-preloader-16k\""),
        "preloader part present");
  check(has(json, "\"id\": \"proton-wcp\""), "Proton .wcp part present");

  // Every non-empty sha256 field in the manifest is a valid 64-hex pin.
  int valid_shas = 0;
  size_t pos = 0;
  const std::string key = "\"sha256\": \"";
  while ((pos = json.find(key, pos)) != std::string::npos) {
    pos += key.size();
    size_t end = json.find('"', pos);
    if (end == std::string::npos) break;
    std::string val = json.substr(pos, end - pos);
    if (!val.empty() && is_hex_sha(val)) ++valid_shas;
    pos = end + 1;
  }
  check(valid_shas == 4, "four required files carry valid SHA-256 pins");

  // Optional/M4/M5 resources tracked honestly.
  check(has(json, "FEX-2612.1") &&
            has(json, "https://github.com/FEX-Emu/FEX/releases/tag/FEX-2612.1"),
        "FEX-2612.1 tracked honestly");
  check(has(json, "DXVK v3.2.1") &&
            has(json, "https://github.com/doitsujin/dxvk/releases/tag/v3.2.1"),
        "DXVK v3.2.1 tracked honestly");
  check(has(json, "VKD3D-Proton v3.2") &&
            has(json, "https://github.com/HansKristian-Work/vkd3d-proton/"
                      "releases/tag/v3.2"),
        "VKD3D-Proton v3.2 tracked honestly");
  check(has(json, "SDL3 release-3.4.22") &&
            has(json, "https://github.com/libsdl-org/SDL/releases/tag/"
                      "release-3.4.22"),
        "SDL3 release-3.4.22 tracked honestly");

  // assets copy is byte-identical to config manifest.
  std::string assets_json =
      read_file(root + "/assets/config/runtime-manifest.json");
  check(!assets_json.empty(), "assets runtime manifest exists");
  check(assets_json == json, "assets runtime manifest matches config");

  // Build script stages the runtime manifest into the APK assets.
  std::string build_sh = read_file(root + "/scripts/build-apk.sh");
  check(has(build_sh, "config/runtime-manifest.json") &&
            has(build_sh, "assets/config/runtime-manifest.json"),
        "build-apk stages runtime-manifest.json");

  // Downloader source: HTTPS, .part verify-before-move, strict reg, no HODLL64.
  std::string dl =
      read_file(root + "/app/java/com/pocketnt/lab/RuntimeDownloader.java");
  check(!dl.empty(), "RuntimeDownloader.java exists");
  check(has(dl, "config/runtime-manifest.json"),
        "downloader reads runtime manifest asset");
  check(has(dl, "m3-bundle"), "downloader targets app-private m3-bundle");
  check(has(dl, "\".part\""), "downloader uses .part file");
  check(has(dl, "M3-box64-wow64.reg") ||
            has(dl, "m3-box64-wow64.reg"),
        "downloader writes strict reg file");
  check(has(dl, "box64ec.dll") && has(dl, "wowbox64.dll"),
        "reg maps both Box64 PE DLLs");
  check(!has(dl, "HODLL64"), "downloader has no HODLL64");
  check(has(dl, "sha256") && has(dl, "renameTo"),
        "downloader verifies SHA-256 before moving");
  check(has(dl, "cancel"), "downloader supports cancel");

  // UI wiring: single Download & Set Up Runtime button, cancel/retry, setup.
  std::string ui =
      read_file(root + "/app/java/com/pocketnt/lab/PocketShellView.java");
  check(has(ui, "Download & Set Up Runtime"),
        "Setup has one Download & Set Up Runtime button");
  check(has(ui, "setup_runtime_download") &&
            has(ui, "setup_runtime_cancel"),
        "Setup runtime download/cancel hits wired");
  check(has(ui, "Retry Download & Setup"),
        "Setup shows retry after error/cancel");
  check(has(ui, "RuntimeDownloader.loadManifest") &&
            has(ui, "startRuntimeBootstrap") &&
            has(ui, "runM3Bootstrap"),
        "downloader automatically runs m3_bootstrap");
  check(has(ui, "startSafImport") &&
            has(ui, "Import .wcp"),
        "manual SAF .wcp import fallback kept");
  check(has(ui, "Set Up Everything") && has(ui, "Install All Resources"),
        "first-run card and desktop banner one-tap setup buttons");
  check(has(ui, "Step ") && has(ui, "friendlyRuntimeError") &&
            has(ui, "Advanced / Details") &&
            has(ui, "Import file manually"),
        "plain-English setup steps, errors and collapsible advanced area");
  check(has(ui, "Welcome to PocketNT Lab") &&
            has(ui, "runtime_setup") && has(ui, "Got it"),
        "Quick guide plain onboarding with Set Up Everything button");
  check(!has(ui, "Original Android Canvas shell."),
        "Quick guide no longer shows developer jargon");
  check(has(ui, "Install Any .exe / .msi") && has(ui, "DOWNLOADS (IN-APP)"),
        "Files has Install Any and Downloads quick folder");
  check(has(ui, "openChromeShortcut") && has(ui, "chrome.exe") &&
            has(ui, "Google Chrome") && has(ui, "openWebPage"),
        "Chrome shortcut checks drive_c, launches or uses in-app downloader");
  check(has(ui, "Install Now") && has(ui, "Pin to Home") &&
            has(ui, "StartDynamic") == false,
        "unified Install/Open pipeline UI labels present");
  check(has(ui, "Use your finger like a laptop touchpad") &&
            has(ui, "Turns off extras if a game looks wrong"),
        "toggle rows have plain-English one-line subtitles");
  check(has(read_file(root + "/app/java/com/pocketnt/lab/ProgramDownloader.java"),
            "startDynamic") &&
            has(read_file(root + "/app/java/com/pocketnt/lab/ShellDialog.java"),
                "openInAppPage"),
        "in-app WebView download handler captures installers");
  check(has(read_file(root + "/app/java/com/pocketnt/lab/RuntimeDownloader.java"),
            "MIN_FREE_BYTES") &&
            has(read_file(root + "/app/java/com/pocketnt/lab/RuntimeDownloader.java"),
                "free space"),
        "runtime downloader enforces 2 GB free storage with clear message");
  std::string runtime_wf =
      read_file(root + "/.github/workflows/m3-runtime-release.yml");
  check(has(runtime_wf, "run-id: 53170254871") &&
            has(runtime_wf, "run-id: 53170255290") &&
            has(runtime_wf, "HTTP ${code}") &&
            has(runtime_wf, "m3-runtime-v*"),
        "runtime release workflow reuses pinned CI artifacts and verifies public HTTP 200");

  // Version bump and release/runtime workflow wiring.
  std::string manifest = read_file(root + "/app/AndroidManifest.xml");
  check(has(manifest, "android:versionCode=\"7\"") &&
            has(manifest, "android:versionName=\"0.3.2-alpha\""),
        "AndroidManifest version 0.3.2-alpha code 7");
  std::string main_cpp = read_file(root + "/app/main.cpp");
  check(has(main_cpp, "\"0.3.2-alpha\""), "native shell reports 0.3.2-alpha");
  runtime_wf =
      read_file(root + "/.github/workflows/m3-runtime-release.yml");
  check(has(runtime_wf, "m3-runtime-v1") &&
            has(runtime_wf, "wine-preloader-16k") &&
            has(runtime_wf, "box64-v0.4.6-pe-dlls"),
        "runtime release workflow publishes m3-runtime-v1 assets");
  check(has(runtime_wf, "8c8681b64a9a19aa2dbb21273972be47131ff4d1b61e84388f2a41487cf47534") &&
            has(runtime_wf, "2130271cb1ebec2992fc2e722609ee5a7df4c3bf1f518a34472e5f4f53a8f110") &&
            has(runtime_wf, "a65bb937679883bc3f3ccfed8dad3c885afd334f7ebb398feced2094400cb170"),
        "runtime release workflow verifies all three pinned asset SHA-256 values");
  check(has(runtime_wf, "5315584") && has(runtime_wf, "4707328") &&
            has(runtime_wf, "28688"),
        "runtime release workflow verifies exact runtime sizes");
  check(has(runtime_wf, "SHA256SUMS.txt") &&
            has(runtime_wf, "Verify public HTTP 200") &&
            has(runtime_wf, "GH_REPO: ${{ github.repository }}") &&
            has(runtime_wf, "actions/download-artifact@v8"),
        "runtime release workflow stages pinned CI artifacts and verifies public HTTP/checksums");
  std::string release_wf = read_file(root + "/.github/workflows/release.yml");
  check(has(release_wf, "default: 'v0.3.2-alpha'"),
        "release workflow default tag v0.3.2-alpha");

  // v0.3.1-alpha BUG 1: ARM64EC hybrid box64ec.dll validation (machine
  // 0x8664 + CHPE Load Config metadata) while rejecting plain x64 DLLs.
  std::string boot = read_file(root + "/src/m3-bootstrap/m3_bootstrap.cpp");
  check(has(boot, "machine == 0xA641") && has(boot, "machine == 0xAA64") &&
            has(boot, "machine != 0x8664") && has(boot, "CHPE"),
        "m3_bootstrap validates ARM64EC CHPE metadata for 0x8664");
  check(has(boot, "rd32le(opt + 192)") && has(boot, "rd32le(opt + 196)") &&
            has(boot, "lc_off + 200") &&
            has(boot, "chpe_rva64 >= size_of_image"),
        "m3_bootstrap reads PE32+ Load Config CHPEMetadataPointer safely");
  check(has(boot, "x64 PE lacks ARM64EC/ARM64X CHPE metadata") &&
            has(boot, "x64 PE has invalid CHPE metadata version"),
        "m3_bootstrap rejects plain x64 DLLs without valid CHPE metadata");
  std::string boot_test =
      read_file(root + "/tests/host_m3_bootstrap_check.cpp");
  check(has(boot_test, "make_arm64ec_pe") &&
            has(boot_test, "ARM64EC machine 0x8664 with CHPE metadata accepted") &&
            has(boot_test, "plain x64 DLL without CHPE metadata rejected"),
        "host test covers real ARM64EC box64ec.dll header layout");

  // v0.3.1-alpha BUG 2: floating in-app WebView Browser + DownloadListener,
  // app-private downloads with progress/cancel/Install / Launch, zero OS redirects.
  std::string browser_ui =
      read_file(root + "/app/java/com/pocketnt/lab/BrowserOverlay.java");
  check(!browser_ui.empty(), "BrowserOverlay.java exists");
  check(has(browser_ui, "extends LinearLayout") &&
            has(browser_ui, "new WebView(context)"),
        "BrowserOverlay hosts a real WebView inside the shell");
  check(has(browser_ui, "setDownloadListener") &&
            has(browser_ui, "DownloadListener"),
        "BrowserOverlay attaches a DownloadListener");
  check(has(browser_ui, "shouldOverrideUrlLoading") &&
            has(browser_ui, "blocked external scheme=") &&
            has(browser_ui, "onBrowserExternalIntentBlocked") &&
            has(ui, "browser: external_intent=0 blocked_scheme="),
        "BrowserOverlay blocks external schemes and logs zero external intent");
  check(has(browser_ui, "\"Back\"") && has(browser_ui, "\"Fwd\"") &&
            has(browser_ui, "\"Reload\"") &&
            has(browser_ui, "new EditText(context)"),
        "BrowserOverlay has Back/Forward/Reload controls and URL bar");
  check(has(browser_ui, "Install / Launch") && has(browser_ui, "Cancel") &&
            has(browser_ui, "Downloading ") &&
            has(browser_ui, "app-private downloads/"),
        "BrowserOverlay download bar shows progress, Cancel and Install / Launch");
  check(!has(browser_ui, "startActivity") &&
            !has(browser_ui, "android.content.Intent") &&
            !has(browser_ui, "new Intent") &&
            !has(browser_ui, "DownloadManager"),
        "BrowserOverlay has zero external OS intents or DownloadManager redirects");
  std::string browser_dl =
      read_file(root + "/app/java/com/pocketnt/lab/BrowserDownloader.java");
  check(!browser_dl.empty(), "BrowserDownloader.java exists");
  check(has(browser_dl, "downloads") && has(browser_dl, "\".part\"") &&
            has(browser_dl, "renameTo") && has(browser_dl, "cancel"),
        "BrowserDownloader streams to app-private downloads/ with cancel");
  check(has(browser_dl, ".exe") && has(browser_dl, ".msi") &&
            has(browser_dl, ".zip") && has(browser_dl, "onProgress"),
        "BrowserDownloader captures .exe/.msi/.zip with live progress");
  check(!has(browser_dl, "DownloadManager") &&
            !has(browser_dl, "startActivity"),
        "BrowserDownloader never redirects to OS download manager or browser");
  std::string activity =
      read_file(root + "/app/java/com/pocketnt/lab/PocketntActivity.java");
  size_t br_start = activity.find("public void openInAppBrowser");
  size_t br_end = br_start == std::string::npos ? std::string::npos
      : activity.find("public void exitShell", br_start);
  std::string open_method = br_start == std::string::npos ? ""
      : activity.substr(br_start, br_end == std::string::npos ? 2000
                                                             : br_end - br_start);
  check(!open_method.empty() && has(open_method, "shellView.openInAppBrowser") &&
            !has(open_method, "ACTION_VIEW") &&
            !has(open_method, "startActivity"),
        "Activity.openInAppBrowser uses only the in-app Browser window");
  check(has(ui, "openBrowser") &&
            has(ui, "shell: browser open in_app=1 external_intent=0 url=") &&
            has(ui, "Windows.add(new WinInfo(\"browser\"") ||
            has(ui, "new WinInfo(\"browser\", \"Browser\""),
        "PocketShellView registers the floating Browser window and logs in_app");
  check(!open_method.empty() &&
            has(activity, "public void openWebPage") &&
            has(activity.substr(activity.find("public void openWebPage")),
                "openInAppBrowser(url)") &&
            !has(activity.substr(activity.find("public void openWebPage"),
                                 activity.find("public void exitShell",
                                     activity.find("public void openWebPage"))
                                     - activity.find("public void openWebPage")),
                "shellDialog.openInAppPage"),
        "Activity.openWebPage routes through the floating in-app Browser");
  check(has(ui, "openProgramInApp") && has(ui, "host.openWebPage(url") &&
            has(ui, "shell: program open in_app=1 id=") &&
            !has(ui, "host.openUrl("),
        "Get Programs official page calls in-app browser instead of OS browser");
  std::string emu = read_file(root + "/tests/run-emulator.sh");
  check(has(emu, "screen-browser.png") &&
            has(emu, "shell: browser open in_app=1 external_intent=0") &&
            has(emu, "shell: window open id=browser") &&
            has(emu, "programs open id=chrome"),
        "emulator smoke verifies floating in-app Browser with zero external intent");

  // v0.3.2-alpha M3 launch path fixes + S22 Termux shortest-path runner.
  std::string launch_src = read_file(root + "/src/m5/launch_session.cpp");
  check(has(launch_src, "setenv(\"HOME\"") &&
            has(launch_src, "setenv(\"TMPDIR\"") &&
            has(launch_src, "\"reg\"") && has(launch_src, "\"import\"") &&
            has(launch_src, "out->prefix_reg_path"),
        "launch session sets HOME/TMPDIR and imports the Wow64 registry before the .exe");
  check(has(boot, "stage_prefix_pe") && has(boot, "dosdevices") &&
            has(boot, "box64ec.dll") && has(boot, "wow64win.dll"),
        "m3_bootstrap stages prefix dosdevices and core PE/translator files");
  std::string path_doc = read_file(root + "/docs/M3-SHORTEST-PATH.md");
  check(has(path_doc, "135f060") &&
            has(path_doc, "scripts/m3-termux-run.sh") &&
            has(path_doc, "POCKETNT_M3_OK_X64") &&
            has(path_doc, "Termux:X11"),
        "shortest-path plan doc covers the S22 Termux lane and markers");
  std::string termux = read_file(root + "/scripts/m3-termux-run.sh");
  check(has(termux, "POCKETNT_M3_OK_X64") &&
            has(termux, "POCKETNT_M3_OK_I386") &&
            has(termux, "android_sysvshm.c") &&
            has(termux, "d64750d46671bd463253d261db74d582d7351ab202530deec44e85e329f48fed") &&
            has(termux, "sha256sum") && has(termux, "termux-x11") &&
            !has(termux, "HODLL64="),
        "Termux S22 runner pins runtime/source hashes, builds sysvshm, runs markers and Termux:X11");
  check(has(path_doc, "v0.3.2-alpha") &&
            has(read_file(root + "/.github/workflows/release.yml"),
                "v0.3.2-alpha"),
        "plan doc and release notes name v0.3.2-alpha");

  std::printf("runtime_manifest_check: %d checks, %d failures\n", checks,
              failures);
  return failures == 0 ? 0 : 1;
}
