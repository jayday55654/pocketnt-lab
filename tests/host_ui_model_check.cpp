#include "ui_model.h"
#include "ui_render.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(cond, msg)                                   \
  do {                                                     \
    ++g_checks;                                            \
    if (!(cond)) {                                         \
      ++g_failures;                                        \
      std::printf("FAIL: %s (line %d)\n", msg, __LINE__);  \
    }                                                      \
  } while (0)

PocketntUiDevice make_device(int ram_mb, const char* family, long page,
                             int gate_ok, int bcn, int vk_status) {
  PocketntUiDevice d{};
  d.ready = 1;
  std::snprintf(d.abi, sizeof(d.abi), "ARM64");
  d.abi_bits = 64;
  d.page_size = page;
  d.requires_16k_shim = page > 4096 ? 1 : 0;
  d.is_arm64 = 1;
  d.cpu_gate_ok = gate_ok;
  std::snprintf(d.cpu_gate, sizeof(d.cpu_gate), "%s",
                gate_ok ? "pass" : "blocked");
  d.vk_status = vk_status;
  std::snprintf(d.vk_status_text, sizeof(d.vk_status_text), "READY");
  std::snprintf(d.provider, sizeof(d.provider), "system");
  std::snprintf(d.gpu_family, sizeof(d.gpu_family), "%s", family);
  std::snprintf(d.driver, sizeof(d.driver), "Test Vulkan");
  std::snprintf(d.device, sizeof(d.device), "Test GPU");
  std::snprintf(d.vendor, sizeof(d.vendor), "qualcomm");
  d.vendor_id = 0x5143;
  d.api_major = 1;
  d.api_minor = 3;
  d.api_patch = 0;
  d.android_surface = 1;
  d.single_process = 1;
  d.bcn = bcn;
  d.ram_total_mb = ram_mb;
  d.ram_avail_mb = ram_mb / 2;
  d.battery_pct = 80;
  d.thermal_status = 0;
  d.network_state = 1;
  d.hour = 12;
  d.minute = 34;
  std::snprintf(d.app_version, sizeof(d.app_version), "0.2.0");
  return d;
}

bool file_exists(const char* path) {
  struct stat st {};
  return stat(path, &st) == 0;
}

void write_file(const char* path, const char* text) {
  FILE* f = std::fopen(path, "wb");
  if (!f) return;
  std::fwrite(text, 1, std::strlen(text), f);
  std::fclose(f);
}

std::string read_file(const char* path) {
  std::string out;
  FILE* f = std::fopen(path, "rb");
  if (!f) return out;
  char buf[1024];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
  std::fclose(f);
  return out;
}

void test_components(const char* source_dir) {
  int count = 0;
  const PocketntUiComponent* comps = pocketnt_ui_components(&count);
  CHECK(comps != nullptr && count == 9, "nine component entries");
  const char* ids[6] = {"box64", "fex", "proton-wine", "dxvk",
                        "vkd3d-proton", "sdl3"};
  const char* tags[6] = {"v0.4.6", "FEX-2612.1", "proton-11.0-3-20261229",
                         "v3.2.1", "v3.2", "release-3.4.22"};
  const char* milestones[6] = {"M3", "M3", "M3", "M4", "M4", "M5"};
  int pinned[6] = {1, 1, 1, 0, 0, 0};
  std::string cfg = read_file((std::string(source_dir) +
                               "/config/upstreams.json").c_str());
  CHECK(cfg.size() > 100, "config/upstreams.json readable");
  for (int i = 0; i < 6; ++i) {
    bool found = false;
    for (int j = 0; j < count; ++j) {
      if (std::strcmp(comps[j].id, ids[i]) == 0 &&
          std::strcmp(comps[j].pinned_tag, tags[i]) == 0) {
        found = true;
        CHECK(comps[j].sha_pinned == pinned[i], "sha_pinned flag matches");
        CHECK(std::strcmp(comps[j].milestone, milestones[i]) == 0,
              "component milestone matches");
      }
    }
    CHECK(found, "component id/tag present in UI metadata");
    std::string needle = std::string("\"pinned_tag\": \"") + tags[i] + "\"";
    CHECK(cfg.find(needle) != std::string::npos,
          "component tag matches config/upstreams.json");
  }
  bool pocketnt = false;
  for (int j = 0; j < count; ++j) {
    if (std::strcmp(comps[j].id, "pocketnt-advisory") == 0) {
      pocketnt = true;
      CHECK(comps[j].advisory == 1, "PocketNT is advisory");
      CHECK(std::strcmp(comps[j].license, "GPL-3.0") == 0,
            "PocketNT license GPL-3.0");
      CHECK(comps[j].note &&
                std::strstr(comps[j].note,
                            "feature-parity reference only") != nullptr &&
                std::strstr(comps[j].note, "do not copy code") != nullptr,
            "PocketNT note");
      CHECK(std::strcmp(comps[j].pinned_tag, "v0.5.7") == 0,
            "PocketNT advisory tag");
    }
  }
  CHECK(pocketnt, "PocketNT advisory entry in UI metadata");
  CHECK(cfg.find("\"license\": \"GPL-3.0\"") != std::string::npos,
        "config has GPL-3.0 advisory");
}

void test_profiles_and_guard() {
  PocketntUiProfile p{};
  pocketnt_ui_default_profile(&p);
  CHECK(pocketnt_ui_profile_valid(&p), "default profile valid");
  CHECK(p.translator == POCKETNT_TRANSLATOR_BOX64, "Box64 default");
  CHECK(p.fps_cap == 60, "default fps 60");
  CHECK(pocketnt_ui_effective_translator(&p, 16384, 1) ==
            POCKETNT_TRANSLATOR_BOX64,
        "box64 effective");
  PocketntUiProfile fex = p;
  fex.translator = POCKETNT_TRANSLATOR_FEX;
  CHECK(pocketnt_ui_profile_valid(&fex), "FEX profile valid");
  CHECK(pocketnt_ui_effective_translator(&fex, 4096, 1) ==
            POCKETNT_TRANSLATOR_FEX,
        "FEX kept on 4 KB with gate pass");
  CHECK(pocketnt_ui_effective_translator(&fex, 16384, 1) ==
            POCKETNT_TRANSLATOR_BOX64,
        "FEX falls back to Box64 on 16 KB");
  CHECK(pocketnt_ui_effective_translator(&fex, 4096, 0) ==
            POCKETNT_TRANSLATOR_BOX64,
        "FEX falls back when CPU gate fails");
  PocketntUiProfile bad = p;
  bad.fps_cap = 99;
  CHECK(!pocketnt_ui_profile_valid(&bad), "invalid fps rejected");
  bad = p;
  bad.driver = 9;
  CHECK(!pocketnt_ui_profile_valid(&bad), "invalid driver rejected");

  CHECK(pocketnt_ui_resolve_driver(&p, "adreno", 0) == POCKETNT_DRIVER_TURNIP,
        "Auto resolves Adreno to Turnip");
  CHECK(pocketnt_ui_resolve_driver(&p, "mali", 0) == POCKETNT_DRIVER_PANVK,
        "Auto resolves Mali to PanVK");
  CHECK(pocketnt_ui_resolve_driver(&p, "xclipse", 0) == POCKETNT_DRIVER_SYSTEM,
        "Auto resolves Xclipse to System");
  PocketntUiProfile sys = p;
  sys.driver = POCKETNT_DRIVER_TURNIP;
  CHECK(pocketnt_ui_resolve_driver(&sys, "adreno", 1) ==
            POCKETNT_DRIVER_SYSTEM,
        "Safe mode forces System driver");

  PocketntUiProfile safe{};
  pocketnt_ui_safe_profile(&safe);
  CHECK(safe.driver == POCKETNT_DRIVER_SYSTEM, "safe driver system");
  CHECK(safe.software_bcn == 1, "safe software BCn");
  CHECK(safe.resolution == POCKETNT_RES_720P, "safe 720p");
  CHECK(safe.fps_cap == 30, "safe 30 fps");
  CHECK(safe.translator == POCKETNT_TRANSLATOR_BOX64, "safe Box64");
  CHECK(std::strcmp(safe.translator_flags, "safe") == 0, "safe flags");
  CHECK(pocketnt_ui_profile_valid(&safe), "safe profile valid");

  int w = 0, h = 0;
  pocketnt_ui_resolution_pixels(POCKETNT_RES_1080P, &w, &h);
  CHECK(w == 1920 && h == 1080, "1080p pixels");

  PocketntUiDevice small =
      make_device(6144, "adreno", 16384, 1, 1, 0);
  PocketntUiProfile prof{};
  char summary[POCKETNT_UI_MSG_MAX];
  CHECK(pocketnt_ui_autotune(&small, &prof, summary, sizeof(summary)) == 0,
        "autotune ok");
  CHECK(prof.resolution == POCKETNT_RES_720P && prof.fps_cap == 30 &&
            prof.upscaling == POCKETNT_UPSCALE_OFF,
        "6-8 GB tier 720p 30 off");
  CHECK(std::strstr(summary, "6-8 GB") != nullptr, "low tier label");
  PocketntUiDevice mid = make_device(10240, "mali", 4096, 1, 1, 0);
  pocketnt_ui_autotune(&mid, &prof, summary, sizeof(summary));
  CHECK(prof.resolution == POCKETNT_RES_1080P && prof.fps_cap == 60 &&
            prof.upscaling == POCKETNT_UPSCALE_FSR,
        "8-12 GB tier 1080p 60 FSR");
  PocketntUiDevice high = make_device(16384, "adreno", 16384, 1, 1, 0);
  pocketnt_ui_autotune(&high, &prof, summary, sizeof(summary));
  CHECK(prof.resolution == POCKETNT_RES_NATIVE && prof.fps_cap == 120 &&
            prof.upscaling == POCKETNT_UPSCALE_FSR,
        "12-16 GB tier native 120 FSR");
  CHECK(std::strstr(summary, "12-16 GB") != nullptr, "flagship tier label");
  PocketntUiDevice nobcn = make_device(6144, "mali", 16384, 1, 0, 0);
  pocketnt_ui_autotune(&nobcn, &prof, summary, sizeof(summary));
  CHECK(prof.software_bcn == 1, "autotune enables software BCn without BCn");
  PocketntUiDevice novk = make_device(16384, "adreno", 16384, 1, 1, -3);
  pocketnt_ui_autotune(&novk, &prof, summary, sizeof(summary));
  CHECK(prof.resolution == POCKETNT_RES_720P && prof.fps_cap == 30,
        "no Vulkan falls back to 720p 30");

  PocketntUiGuard g{};
  PocketntUiDevice cool = make_device(8192, "adreno", 16384, 1, 1, 0);
  pocketnt_ui_thermal_guard(&cool, &g);
  CHECK(g.level == 0 && g.fps_cap == 0, "guard normal");
  cool.thermal_status = 2;
  pocketnt_ui_thermal_guard(&cool, &g);
  CHECK(g.level == 1 && g.fps_cap == 45 && g.resolution == POCKETNT_RES_720P,
        "guard moderate thermal 45 fps 720p");
  cool.thermal_status = 3;
  pocketnt_ui_thermal_guard(&cool, &g);
  CHECK(g.level == 2 && g.fps_cap == 30, "guard severe thermal 30 fps");
  cool.thermal_status = 4;
  pocketnt_ui_thermal_guard(&cool, &g);
  CHECK(g.level == 3, "guard critical thermal");
  cool.thermal_status = 0;
  cool.battery_pct = 12;
  pocketnt_ui_thermal_guard(&cool, &g);
  CHECK(g.level == 1 && g.fps_cap == 45, "guard low battery advisory");
  cool.battery_pct = 5;
  pocketnt_ui_thermal_guard(&cool, &g);
  CHECK(g.level == 2 && g.fps_cap == 30, "guard very low battery 30 fps");

  PocketntUiGame game{};
  pocketnt_ui_default_profile(&game.profile);
  game.profile.fps_cap = 60;
  game.profile.resolution = POCKETNT_RES_1080P;
  PocketntUiDevice hot = make_device(16384, "adreno", 16384, 1, 1, 0);
  hot.thermal_status = 3;
  PocketntUiGuard hg{};
  pocketnt_ui_thermal_guard(&hot, &hg);
  pocketnt_ui_effective_profile(&game, &hot, &hg, &prof);
  CHECK(prof.fps_cap == 30 && prof.resolution == POCKETNT_RES_720P,
        "effective profile steps down on thermal guard");
  pocketnt_ui_thermal_guard(&cool, &hg);
  cool.battery_pct = 80;
  pocketnt_ui_thermal_guard(&cool, &hg);
  pocketnt_ui_effective_profile(&game, &cool, &hg, &prof);
  CHECK(prof.fps_cap == 60 && prof.resolution == POCKETNT_RES_1080P,
        "effective profile unchanged when guard normal");
}

void test_state_and_features(const char* tmp) {
  char cfg[512];
  std::snprintf(cfg, sizeof(cfg), "%s/ui-state.cfg", tmp);
  PocketntUiState s{};
  PocketntUiDevice dev = make_device(8192, "adreno", 4096, 1, 1, 0);
  pocketnt_ui_state_init(&s, tmp);
  s.device = dev;
  int idx = -1;
  CHECK(pocketnt_ui_game_import(&s, "My Game.exe", "/sdcard/game.exe",
                                &idx) == -3,
        "import rejects /sdcard source");
  CHECK(pocketnt_ui_game_import(&s, "My Game.exe", "/storage/emulated/0/x",
                                &idx) == -3,
        "import rejects /storage source");
  CHECK(pocketnt_ui_game_import(&s, "", "content://x/y", &idx) == -1,
        "import rejects empty name");
  CHECK(pocketnt_ui_game_import(
            &s, "My Game.exe",
            "content://com.android.providers.downloads.documents/x",
            &idx) == 0 && idx == 0,
        "import accepts SAF content URI");
  CHECK(s.game_count == 1, "game stored");
  CHECK(s.games[0].profile.resolution == POCKETNT_RES_720P &&
            s.games[0].profile.fps_cap == 30,
        "imported game gets autotuned starter");
  CHECK(std::strstr(s.games[0].status, "M3") != nullptr,
        "game status is honest about M3");

  s.games[0].profile.translator = POCKETNT_TRANSLATOR_BOX64;
  CHECK(pocketnt_ui_cycle_setting(&s, 0, POCKETNT_UI_SET_TRANSLATOR) == 1,
        "4 KB gate pass allows FEX");
  CHECK(s.games[0].profile.translator == POCKETNT_TRANSLATOR_FEX, "FEX set");
  s.device.page_size = 16384;
  CHECK(pocketnt_ui_cycle_setting(&s, 0, POCKETNT_UI_SET_TRANSLATOR) == 1,
        "cycle back to Box64");
  CHECK(s.games[0].profile.translator == POCKETNT_TRANSLATOR_BOX64,
        "Box64 restored");
  CHECK(pocketnt_ui_cycle_setting(&s, 0, POCKETNT_UI_SET_TRANSLATOR) == 0,
        "16 KB rejects FEX");
  CHECK(s.games[0].profile.translator == POCKETNT_TRANSLATOR_BOX64,
        "FEX not set on 16 KB");
  s.device.page_size = 4096;
  pocketnt_ui_cycle_setting(&s, 0, POCKETNT_UI_SET_TRANSLATOR);
  CHECK(pocketnt_ui_cycle_setting(&s, 0, POCKETNT_UI_SET_DRIVER) == 1,
        "driver cycle");
  CHECK(s.games[0].profile.driver == POCKETNT_DRIVER_TURNIP, "driver Auto->Turnip");
  pocketnt_ui_cycle_setting(&s, 0, POCKETNT_UI_SET_RESOLUTION);
  pocketnt_ui_cycle_setting(&s, 0, POCKETNT_UI_SET_RESOLUTION);
  CHECK(s.games[0].profile.resolution == POCKETNT_RES_1440P, "res cycle");
  s.games[0].profile.fps_cap = 60;
  pocketnt_ui_cycle_setting(&s, 0, POCKETNT_UI_SET_FPS);
  CHECK(s.games[0].profile.fps_cap == 120, "fps cycle 60->120");
  pocketnt_ui_cycle_setting(&s, 0, POCKETNT_UI_SET_FPS);
  CHECK(s.games[0].profile.fps_cap == 30, "fps cycle 120->30");
  pocketnt_ui_cycle_setting(&s, 0, POCKETNT_UI_SET_UPSCALE);
  CHECK(s.games[0].profile.upscaling == POCKETNT_UPSCALE_FSR, "upscale cycle");
  pocketnt_ui_cycle_setting(&s, 0, POCKETNT_UI_SET_CONTROLLER);
  pocketnt_ui_cycle_setting(&s, 0, POCKETNT_UI_SET_CONTROLLER);
  CHECK(s.games[0].profile.controller_layout ==
            POCKETNT_CONTROLLER_PLAYSTATION,
        "controller cycle");
  CHECK(pocketnt_ui_mark_last_good(&s, 0) == 0 &&
            s.games[0].has_last_good == 1,
        "mark last good");
  s.setup.autocheck = POCKETNT_AUTOCHECK_WIFI_DAILY;
  s.setup.channel = POCKETNT_CHANNEL_PREVIEW;
  s.setup.theme = POCKETNT_THEME_LIGHT;
  CHECK(pocketnt_ui_state_save(&s) == 0, "state save");

  PocketntUiState loaded{};
  pocketnt_ui_state_init(&loaded, tmp);
  loaded.device = dev;
  CHECK(pocketnt_ui_state_load(&loaded) == 0, "state load");
  CHECK(loaded.game_count == 1, "game count persisted");
  CHECK(std::strcmp(loaded.games[0].name, "My Game.exe") == 0,
        "game name persisted");
  CHECK(std::strcmp(loaded.games[0].profile.translator_flags, "default") == 0,
        "profile flags persisted");
  CHECK(loaded.games[0].profile.translator == POCKETNT_TRANSLATOR_FEX,
        "translator persisted");
  CHECK(loaded.games[0].profile.controller_layout ==
            POCKETNT_CONTROLLER_PLAYSTATION,
        "layout persisted");
  CHECK(loaded.setup.autocheck == POCKETNT_AUTOCHECK_WIFI_DAILY &&
            loaded.setup.channel == POCKETNT_CHANNEL_PREVIEW &&
            loaded.setup.theme == POCKETNT_THEME_LIGHT,
        "setup persisted");
  CHECK(loaded.games[0].has_last_good == 1, "last good flag persisted");

  PocketntUiState corrupt{};
  pocketnt_ui_state_init(&corrupt, tmp);
  write_file(cfg, "garbage-not-a-state\n");
  CHECK(pocketnt_ui_state_load(&corrupt) == -1, "corrupt state rejected");
  CHECK(corrupt.game_count == 0 &&
            corrupt.setup.autocheck == POCKETNT_AUTOCHECK_LAUNCH,
        "defaults kept after corrupt load");

  /* Crash recovery and safe mode. */
  PocketntUiState sc{};
  pocketnt_ui_state_init(&sc, tmp);
  sc.device = dev;
  CHECK(pocketnt_ui_game_import(&sc, "Crash Test", "content://a/b", &idx) == 0,
        "import for crash test");
  sc.games[0].profile = loaded.games[0].profile;
  pocketnt_ui_mark_last_good(&sc, 0);
  PocketntUiProfile good = sc.games[0].profile;
  CHECK(pocketnt_ui_note_crash(&sc, 0) == 0 && sc.games[0].crash_count == 1 &&
            sc.games[0].safe_mode == 0,
        "first crash recorded, safe mode waits");
  CHECK(pocketnt_ui_note_crash(&sc, 0) == 1 && sc.games[0].safe_mode == 1,
        "second crash enables safe mode");
  CHECK(sc.games[0].profile.driver == POCKETNT_DRIVER_SYSTEM &&
            sc.games[0].profile.software_bcn == 1 &&
            sc.games[0].profile.resolution == POCKETNT_RES_720P &&
            sc.games[0].profile.fps_cap == 30 &&
            std::strcmp(sc.games[0].profile.translator_flags, "safe") == 0,
        "safe mode profile values");
  PocketntUiGuard sg{};
  PocketntUiProfile eff{};
  pocketnt_ui_effective_profile(&sc.games[0], &dev, &sg, &eff);
  CHECK(eff.driver == POCKETNT_DRIVER_SYSTEM && eff.software_bcn == 1 &&
            eff.resolution == POCKETNT_RES_720P,
        "safe mode effective profile");
  CHECK(pocketnt_ui_clear_safe_mode(&sc, 0) == 0 && sc.games[0].safe_mode == 0 &&
            sc.games[0].crash_count == 0,
        "safe mode cleared");
  CHECK(std::memcmp(&sc.games[0].profile, &good, sizeof(good)) == 0,
        "last-known-good restored");

  /* Backup slots. */
  char saves_dir[512], drive_dir[512], saves_file[512], save_backup[512];
  std::snprintf(saves_dir, sizeof(saves_dir), "%s/games/crash-test/saves", tmp);
  std::snprintf(drive_dir, sizeof(drive_dir), "%s/games/crash-test/drive_c",
                tmp);
  std::snprintf(saves_file, sizeof(saves_file), "%s/slot.txt", saves_dir);
  std::snprintf(save_backup, sizeof(save_backup),
                "%s/backups/crash-test/saves/slot.txt", tmp);
  CHECK(pocketnt_ui_backup_save(&sc, 0, 0) == 1 && sc.games[0].saves.has == 0,
        "missing saves dir is not faked as a backup");
  char cmd[768];
  std::snprintf(cmd, sizeof(cmd),
                "mkdir -p '%s' '%s' && printf 'v1' > '%s' && printf 'pfx' > "
                "'%s/prefix.reg'",
                saves_dir, drive_dir, saves_file, drive_dir);
  CHECK(std::system(cmd) == 0, "create test game dirs");
  CHECK(pocketnt_ui_backup_save(&sc, 0, 0) == 0 && sc.games[0].saves.has == 1 &&
            sc.games[0].saves.bytes == 2,
        "saves backup saved");
  CHECK(file_exists(save_backup), "backup file exists");
  write_file(saves_file, "v2-changed");
  CHECK(pocketnt_ui_backup_restore(&sc, 0, 0) == 0, "saves restore ok");
  CHECK(read_file(saves_file) == "v1", "saves restored to backup content");
  CHECK(pocketnt_ui_backup_save(&sc, 0, 1) == 0 &&
            sc.games[0].prefix.bytes == 3,
        "prefix backup saved");
  CHECK(pocketnt_ui_backup_restore(&sc, 0, 1) == 0, "prefix restore ok");
  CHECK(std::strstr(sc.games[0].prefix.note, "RESTORED") != nullptr,
        "prefix slot note restored");
  char state2[512];
  std::snprintf(state2, sizeof(state2), "%s/state2", tmp);
  mkdir(state2, 0755);
  PocketntUiState sc2{};
  pocketnt_ui_state_init(&sc2, state2);
  sc2.device = dev;
  pocketnt_ui_game_import(&sc2, "No Backup", "content://a/c", &idx);
  CHECK(pocketnt_ui_backup_restore(&sc2, 0, 0) == 1,
        "missing backup restore reports unavailable");

  /* Explorer listing. */
  PocketntUiState ex{};
  pocketnt_ui_state_init(&ex, tmp);
  pocketnt_ui_refresh_explorer(&ex);
  int ex_idx = -1;
  pocketnt_ui_game_import(&ex, "Crash Test", "content://a/b", &ex_idx);
  char exp_dir[512];
  std::snprintf(exp_dir, sizeof(exp_dir), "%s/drive_c", tmp);
  mkdir(exp_dir, 0755);
  char f1[512], f2[512], d1[512];
  std::snprintf(f1, sizeof(f1), "%s/b.txt", exp_dir);
  std::snprintf(f2, sizeof(f2), "%s/a.txt", exp_dir);
  std::snprintf(d1, sizeof(d1), "%s/dir", exp_dir);
  write_file(f1, "b");
  write_file(f2, "a");
  mkdir(d1, 0755);
  pocketnt_ui_refresh_explorer(&ex);
  CHECK(ex.explorer_exists == 1 && ex.explorer_count == 3,
        "explorer lists app-private drive_c");
  CHECK(std::strcmp(ex.explorer_entries[0], "a.txt") == 0 &&
            std::strcmp(ex.explorer_entries[1], "b.txt") == 0 &&
            std::strcmp(ex.explorer_entries[2], "dir/") == 0,
        "explorer sorted with directory marker");
  PocketntUiState ex_missing{};
  char empty_dir[512];
  std::snprintf(empty_dir, sizeof(empty_dir), "%s/no-drive", tmp);
  mkdir(empty_dir, 0755);
  pocketnt_ui_state_init(&ex_missing, empty_dir);
  pocketnt_ui_refresh_explorer(&ex_missing);
  CHECK(ex_missing.explorer_exists == 0 && ex_missing.explorer_count == 0,
        "explorer reports missing prefix honestly");

  /* Diagnostic bundle export. */
  const char* sample_report =
      "{\"schema\":1,\"arch\":{\"abi\":\"ARM64\",\"bits\":64}}";
  std::snprintf(sc.device_report_json, sizeof(sc.device_report_json), "%s",
                sample_report);
  char logs_dir[512], crash_file[512];
  std::snprintf(logs_dir, sizeof(logs_dir), "%s/logs", tmp);
  std::snprintf(crash_file, sizeof(crash_file), "%s/last-crash.log", logs_dir);
  mkdir(logs_dir, 0755);
  write_file(crash_file, "line1\n\"quote\" \\ slash\n");
  std::snprintf(sc.last_crash_log_path, sizeof(sc.last_crash_log_path), "%s",
                crash_file);
  CHECK(pocketnt_ui_export_diagnostics(&sc) == 0,
        "diagnostic bundle export ok");
  CHECK(file_exists(sc.last_export_path), "diagnostic bundle file exists");
  std::string bundle = read_file(sc.last_export_path);
  CHECK(bundle.find("\"schema\":1") != std::string::npos, "bundle schema");
  CHECK(bundle.find("\"milestone3\":\"Blocked\"") != std::string::npos,
        "bundle milestone3 blocked");
  CHECK(bundle.find("\"personal_data\":false") != std::string::npos,
        "bundle marks no personal data");
  CHECK(bundle.find(sample_report) != std::string::npos,
        "bundle embeds device report");
  CHECK(bundle.find("\\\"quote\\\"") != std::string::npos,
        "bundle escapes crash log");
  CHECK(bundle.find("content://") == std::string::npos,
        "bundle omits SAF source URIs");
  CHECK(bundle.find("/sdcard") == std::string::npos, "bundle has no /sdcard");
  char pycmd[768];
  std::snprintf(pycmd, sizeof(pycmd),
                "python3 -c \"import json,sys; json.load(open(sys.argv[1], "
                "encoding='utf-8'))\" '%s'",
                sc.last_export_path);
  CHECK(std::system(pycmd) == 0, "diagnostic bundle is valid JSON");

  /* Component pack manifest and SHA-256 verification. */
  const char* hello_sha =
      "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824";
  char manifest[512];
  std::snprintf(manifest, sizeof(manifest),
                "# comment\npack render-pack 1.0 %s 5 Starter pack\n",
                hello_sha);
  PocketntUiPack packs[POCKETNT_UI_PACK_MAX];
  char notice[POCKETNT_UI_MSG_MAX];
  int pc = pocketnt_ui_pack_parse(packs, POCKETNT_UI_PACK_MAX, manifest,
                                  notice, sizeof(notice));
  CHECK(pc == 1 && std::strcmp(packs[0].id, "render-pack") == 0 &&
            packs[0].bytes == 5 && packs[0].verified == 0,
        "pack manifest parsed, not yet verified");
  CHECK(pocketnt_ui_pack_verify_hash(&packs[0], "hello", 5) == 1,
        "pack SHA-256 matches");
  CHECK(pocketnt_ui_pack_verify_hash(&packs[0], "hellO", 5) == 0,
        "pack SHA-256 mismatch rejected");
  CHECK(pocketnt_ui_pack_verify_hash(&packs[0], "hello", 4) == 0,
        "pack size mismatch rejected");
  char pack_file[512];
  std::snprintf(pack_file, sizeof(pack_file), "%s/hello.pack", tmp);
  write_file(pack_file, "hello");
  CHECK(pocketnt_ui_pack_verify_file(&packs[0], pack_file) == 1,
        "pack file verified");
  write_file(pack_file, "hell0");
  CHECK(pocketnt_ui_pack_verify_file(&packs[0], pack_file) == 0,
        "pack file modified rejected");
  const char* bad_manifest = "pack bad 1.0 abc 5 bad\n";
  CHECK(pocketnt_ui_pack_parse(packs, POCKETNT_UI_PACK_MAX, bad_manifest,
                               notice, sizeof(notice)) == -1,
        "short SHA rejected by manifest parser");
  const char* upper =
      "pack bad 1.0 2CF24DBA5FB0A30E26E83B2AC5B9E29E1B161E5C1FA7425E730433629"
      "38B9824 5 bad\n";
  CHECK(pocketnt_ui_pack_parse(packs, POCKETNT_UI_PACK_MAX, upper, notice,
                               sizeof(notice)) == -1,
        "uppercase SHA rejected by manifest parser");
}

int count_colors(const unsigned int* px, int count, unsigned int* first) {
  unsigned int seen[16];
  int n = 0;
  for (int i = 0; i < count && n < 16; ++i) {
    bool found = false;
    for (int j = 0; j < n; ++j) {
      if (seen[j] == px[i]) found = true;
    }
    if (!found) seen[n++] = px[i];
  }
  if (n > 0) *first = seen[0];
  return n;
}

void test_render_and_tap(const char* tmp) {
  PocketntUiState s{};
  pocketnt_ui_state_init(&s, tmp);
  s.device = make_device(8192, "adreno", 4096, 1, 1, 0);
  s.explorer_open = 0;
  const int w = 720, h = 1280;
  unsigned int* px =
      static_cast<unsigned int*>(std::calloc(static_cast<size_t>(w) * h,
                                             sizeof(unsigned int)));
  PocketntUiCanvas cv{w, h, px};
  CHECK(pocketnt_ui_render(&s, &cv) == 0, "home render ok");
  unsigned int first = 0;
  CHECK(count_colors(px, w * h, &first) >= 6, "home renders multiple colors");
  CHECK(px[0] != 0, "home background drawn");

  /* Tabs: tap SETUP and DESKTOP using the layout formula. */
  int sc = 2, pad = 4, tab_h = 56, tw = (w - 2 * pad - 4) / 3;
  CHECK(pocketnt_ui_tap(&s, w, h, pad + tw + tw / 2, 2 + tab_h / 2) == 1 &&
            s.screen == POCKETNT_UI_SCREEN_SETUP,
        "tap SETUP tab switches screen");
  CHECK(pocketnt_ui_render(&s, &cv) == 0, "setup render ok");
  CHECK(count_colors(px, w * h, &first) >= 6, "setup renders multiple colors");
  int sy = s.setup.autocheck;
  /* First setup button is below the header block. */
  int line = 18, bh = 52;
  int by = 2 * pad + 28 * sc + pad; /* content.y */
  by += line + pad + line + 7 * line + pad + 2 * line + pad + bh / 2;
  CHECK(pocketnt_ui_tap(&s, w, h, w / 2, by) == 1 &&
            s.setup.autocheck == (sy + 1) % 3,
        "tap setup auto-check cycles");
  CHECK(pocketnt_ui_tap(&s, w, h, pad + 2 * (tw + sc) + tw / 2, 2 + tab_h / 2) ==
            1 && s.screen == POCKETNT_UI_SCREEN_DESKTOP,
        "tap DESKTOP tab switches screen");
  CHECK(pocketnt_ui_render(&s, &cv) == 0, "desktop render ok");
  CHECK(count_colors(px, w * h, &first) >= 6, "desktop renders multiple colors");

  /* Desktop start button toggles the start menu. */
  int tb_h = 28 * sc;
  int taskbar_x = pad, taskbar_y = h - tb_h - 2 * sc;
  int start_x = taskbar_x + pad, start_y = taskbar_y + (tb_h - bh) / 2;
  CHECK(pocketnt_ui_tap(&s, w, h, start_x + 10, start_y + bh / 2) == 1 &&
            s.start_menu_open == 1,
        "tap START opens start menu");
  CHECK(pocketnt_ui_render(&s, &cv) == 0, "start menu render ok");

  /* Start menu item 2: File Explorer. */
  int menu_h = line + 2 * pad + 6 * (bh + 4);
  int menu_y = taskbar_y - 4 - menu_h;
  if (menu_y < 2 * pad + 28 * sc + pad) menu_y = 2 * pad + 28 * sc + pad;
  int mi_y = menu_y + line + pad + 2 * (bh + 4) + bh / 2;
  CHECK(pocketnt_ui_tap(&s, w, h, w / 2, mi_y) == 1 && s.explorer_open == 1 &&
            s.start_menu_open == 0,
        "start menu opens File Explorer");
  CHECK(pocketnt_ui_render(&s, &cv) == 0, "explorer render ok");
  /* Close explorer. */
  int desk_y = 2 * sc + 28 * sc + pad;
  int desk_h = taskbar_y - 4 - desk_y;
  int close_y = desk_y + desk_h - bh - pad + bh / 2;
  CHECK(pocketnt_ui_tap(&s, w, h, w / 2, close_y) == 1 && s.explorer_open == 0,
        "tap closes explorer");

  /* Home sheet with a game. */
  int idx = -1;
  pocketnt_ui_game_import(&s, "Demo Game.exe", "content://demo/game", &idx);
  s.screen = POCKETNT_UI_SCREEN_HOME;
  s.sheet_game = 0;
  CHECK(pocketnt_ui_render(&s, &cv) == 0, "game sheet render ok");
  s.sheet_game = -1;
  CHECK(pocketnt_ui_render(&s, &cv) == 0, "home with game list render ok");
  pocketnt_ui_note_crash(&s, 0);
  pocketnt_ui_note_crash(&s, 0);
  CHECK(pocketnt_ui_render(&s, &cv) == 0, "home safe mode render ok");

  /* Light theme changes background. */
  PocketntUiState dark{};
  pocketnt_ui_state_init(&dark, tmp);
  unsigned int dark_bg = 0;
  PocketntUiCanvas dark_cv{w, h, px};
  pocketnt_ui_render(&dark, &dark_cv);
  dark_bg = px[0];
  dark.setup.theme = POCKETNT_THEME_LIGHT;
  pocketnt_ui_render(&dark, &dark_cv);
  CHECK(px[0] != dark_bg, "light theme changes background");

  /* Landscape and 1080p portrait render. */
  const int lw = 1280, lh = 720;
  unsigned int* lpx =
      static_cast<unsigned int*>(std::calloc(static_cast<size_t>(lw) * lh,
                                             sizeof(unsigned int)));
  PocketntUiCanvas lcv{lw, lh, lpx};
  s.screen = POCKETNT_UI_SCREEN_DESKTOP;
  s.start_menu_open = 0;
  s.explorer_open = 0;
  s.hud_open = 1;
  CHECK(pocketnt_ui_render(&s, &lcv) == 0, "landscape desktop HUD render ok");
  s.hud_open = 0;
  s.screen = POCKETNT_UI_SCREEN_SETUP;
  CHECK(pocketnt_ui_render(&s, &lcv) == 0, "landscape setup render ok");
  s.screen = POCKETNT_UI_SCREEN_HOME;
  CHECK(pocketnt_ui_render(&s, &lcv) == 0, "landscape home render ok");
  free(lpx);
  free(px);
}

}  // namespace

int main(int argc, char** argv) {
  const char* source_dir = argc > 1 ? argv[1] : ".";
  test_components(source_dir);
  test_profiles_and_guard();

  char tmpl[] = "/tmp/pocketnt-ui-check-XXXXXX";
  char* tmp = mkdtemp(tmpl);
  CHECK(tmp != nullptr, "temp dir created");
  if (tmp) {
    test_state_and_features(tmp);
    test_render_and_tap(tmp);
    char cleanup[256];
    std::snprintf(cleanup, sizeof(cleanup), "rm -rf '%s'", tmp);
    if (std::system(cleanup) != 0) {
      std::printf("WARN: temp cleanup failed\n");
    }
  }
  if (g_failures != 0) {
    std::printf("ui_model_check: %d failures out of %d checks\n", g_failures,
                g_checks);
    return 1;
  }
  std::printf("ui_model_check: %d checks passed\n", g_checks);
  return 0;
}
