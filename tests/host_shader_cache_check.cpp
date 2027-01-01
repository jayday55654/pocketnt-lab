#include "shader_cache.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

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

std::string make_temp_dir() {
  char tmpl[] = "/tmp/pocketnt-shader-test-XXXXXX";
  char* dir = mkdtemp(tmpl);
  if (!dir) {
    std::perror("mkdtemp");
    std::exit(2);
  }
  return dir;
}

bool is_hex64(const std::string& s) {
  if (s.size() != 64) return false;
  for (char c : s) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

}  // namespace

int main() {
  using namespace pocketnt::m4;

  check(sha256_hex("", 0) ==
            "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
        "sha256 empty");
  const char* abc = "abc";
  check(sha256_hex(abc, 3) ==
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
        "sha256 abc");
  const char* vec2 =
      "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  check(sha256_hex(vec2, std::strlen(vec2)) ==
            "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
        "sha256 two-block vector");

  GpuFingerprint fp;
  fp.driver_name = "adreno";
  fp.driver_info = "Adreno (TM) 840 0615";
  fp.vendor_id = 0x5143;
  fp.device_id = 0x4405;
  fp.driver_id = 0x00000000;
  fp.api_major = 1;
  fp.api_minor = 4;
  fp.api_patch = 300;
  fp.host_page_bytes = 16384;
  fp.cache_format_version = 1;
  std::string key = shader_cache_gpu_key(fp);
  check(is_hex64(key), "gpu key is 64 hex");
  check(shader_cache_gpu_key(fp) == key, "gpu key deterministic");

  GpuFingerprint changed_driver = fp;
  changed_driver.driver_info = "Adreno (TM) 840 0616";
  check(shader_cache_gpu_key(changed_driver) != key,
        "driver version changes gpu key");
  GpuFingerprint changed_device = fp;
  changed_device.device_id = 0x4406;
  check(shader_cache_gpu_key(changed_device) != key,
        "device changes gpu key");
  GpuFingerprint changed_api = fp;
  changed_api.api_patch = 301;
  check(shader_cache_gpu_key(changed_api) != key, "api changes gpu key");
  GpuFingerprint changed_page = fp;
  changed_page.host_page_bytes = 4096;
  check(shader_cache_gpu_key(changed_page) != key,
        "page size changes gpu key");
  GpuFingerprint changed_format = fp;
  changed_format.cache_format_version = 2;
  check(shader_cache_gpu_key(changed_format) != key,
        "format version changes gpu key");

  std::string tmp = make_temp_dir();
  bool ok = false;
  std::string dir = shader_cache_dir(tmp.c_str(), fp, &ok);
  check(ok, "cache dir ok");
  check(dir == tmp + "/shader-cache/v1/" + key.substr(0, 16),
        "cache dir path format");
  check(shader_cache_dir("/sdcard/cache", fp, &ok).empty() && !ok,
        "cache dir rejects /sdcard");
  check(shader_cache_dir("/storage/emulated/0/cache", fp, &ok).empty() && !ok,
        "cache dir rejects /storage");
  check(shader_cache_dir("/data/user/0/app/../cache", fp, &ok).empty() && !ok,
        "cache dir rejects traversal");
  check(shader_cache_dir("relative/cache", fp, &ok).empty() && !ok,
        "cache dir rejects relative path");
  check(shader_cache_dir(nullptr, fp, &ok).empty() && !ok,
        "cache dir rejects null app dir");
  GpuFingerprint zero_format = fp;
  zero_format.cache_format_version = 0;
  check(shader_cache_dir(tmp.c_str(), zero_format, &ok).empty() && !ok,
        "cache dir rejects format version 0");

  std::string dir_v2 =
      shader_cache_dir(tmp.c_str(), changed_format, &ok);
  check(ok && dir_v2.find("/shader-cache/v2/") != std::string::npos &&
            dir_v2 != dir,
        "cache dir version-keyed");

  const char pipeline_a[] = "spirv-pipeline-A";
  const char pipeline_b[] = "spirv-pipeline-B";
  std::string entry_a =
      shader_cache_entry_path(tmp.c_str(), fp, pipeline_a,
                              sizeof(pipeline_a) - 1, &ok);
  check(ok && entry_a.rfind(dir + "/", 0) == 0 &&
            entry_a.size() == dir.size() + 1 + 64 + 4 &&
            entry_a.substr(dir.size() + 1, 64) ==
                sha256_hex(pipeline_a, sizeof(pipeline_a) - 1) &&
            entry_a.substr(entry_a.size() - 4) == ".bin",
        "entry path format and hash");
  std::string entry_a2 =
      shader_cache_entry_path(tmp.c_str(), fp, pipeline_a,
                              sizeof(pipeline_a) - 1, &ok);
  check(ok && entry_a2 == entry_a, "entry path deterministic");
  std::string entry_b =
      shader_cache_entry_path(tmp.c_str(), fp, pipeline_b,
                              sizeof(pipeline_b) - 1, &ok);
  check(ok && entry_b != entry_a, "different pipeline key gives different path");
  std::string entry_v2 =
      shader_cache_entry_path(tmp.c_str(), changed_format, pipeline_a,
                              sizeof(pipeline_a) - 1, &ok);
  check(ok && entry_v2.rfind(dir_v2 + "/", 0) == 0 && entry_v2 != entry_a,
        "entry path uses versioned dir");
  check(shader_cache_entry_path(tmp.c_str(), fp, pipeline_a, 0, &ok).empty() &&
            !ok,
        "entry path rejects empty key");
  check(shader_cache_entry_path(tmp.c_str(), fp, nullptr, 4, &ok).empty() &&
            !ok,
        "entry path rejects null key");
  check(shader_cache_entry_path("/sdcard", fp, pipeline_a, 1, &ok).empty() &&
            !ok,
        "entry path rejects shared storage");

  check(shader_cache_ensure_dir(dir.c_str()), "ensure_dir creates cache dir");
  struct stat st {};
  check(stat(dir.c_str(), &st) == 0 && S_ISDIR(st.st_mode),
        "ensure_dir results in directory");
  check(shader_cache_ensure_dir(dir.c_str()), "ensure_dir is idempotent");
  check(!shader_cache_ensure_dir("/sdcard/cache"), "ensure_dir rejects /sdcard");
  std::string link_path = tmp + "/link";
  char link_target[1024] = {};
  std::snprintf(link_target, sizeof(link_target), "%s", tmp.c_str());
  if (symlink(tmp.c_str(), link_path.c_str()) == 0) {
    std::string via_link = link_path + "/shader-cache/v1/" + key.substr(0, 16);
    check(!shader_cache_ensure_dir(via_link.c_str()),
          "ensure_dir rejects symlink component");
  }

  // Self-healing cache crash marker: clean start writes and clean end removes
  // it; a dirty end keeps it so the next start quarantines the cache.
  std::string marker = shader_cache_marker_path(tmp.c_str());
  check(marker == tmp + "/shader-cache/launch.marker",
        "marker path is app-private launch.marker");
  check(shader_cache_marker_path("/sdcard").empty() &&
            shader_cache_marker_path(nullptr).empty(),
        "marker path rejects shared storage and null");
  char heal[48] = {};
  std::string entry_file = dir + "/corrupt-pipeline.bin";
  {
    FILE* f = std::fopen(entry_file.c_str(), "wb");
    if (f) {
      std::fputs("corrupt", f);
      std::fclose(f);
    }
  }
  check(shader_cache_launch_begin(tmp.c_str(), dir.c_str(), heal,
                                  sizeof(heal)) == 0 &&
            std::strcmp(heal, "CLEAN") == 0,
        "clean launch begin reports CLEAN");
  check(stat(marker.c_str(), &st) == 0 && S_ISREG(st.st_mode),
        "launch begin writes marker");
  check(shader_cache_launch_end(tmp.c_str(), 1) == 0 &&
            stat(marker.c_str(), &st) != 0,
        "clean launch end removes marker");
  check(shader_cache_launch_begin(tmp.c_str(), dir.c_str(), heal,
                                  sizeof(heal)) == 0,
        "second clean launch begin ok");
  check(shader_cache_launch_end(tmp.c_str(), 0) == 0 &&
            stat(marker.c_str(), &st) == 0,
        "failed launch end keeps marker");
  check(shader_cache_launch_begin(tmp.c_str(), dir.c_str(), heal,
                                  sizeof(heal)) == 1 &&
            std::strcmp(heal, "QUARANTINED") == 0,
        "crash recovery quarantines cache");
  check(stat(entry_file.c_str(), &st) != 0,
        "corrupt cache entry moved out of live cache dir");
  check(stat((dir + ".quarantine/corrupt-pipeline.bin").c_str(), &st) == 0,
        "quarantine dir holds the old cache entry");
  check(stat(dir.c_str(), &st) == 0 && S_ISDIR(st.st_mode),
        "live cache dir recreated after quarantine");
  check(shader_cache_launch_end(tmp.c_str(), 1) == 0,
        "recovery launch ends cleanly");
  check(shader_cache_launch_begin("/sdcard", dir.c_str(), heal,
                                  sizeof(heal)) == -1 &&
            std::strcmp(heal, "BLOCKED") == 0,
        "launch begin rejects shared storage");
  check(shader_cache_launch_begin(tmp.c_str(), "/sdcard/cache", heal,
                                  sizeof(heal)) == -1,
        "launch begin rejects shared cache dir");
  check(shader_cache_launch_end("/sdcard", 1) == -1,
        "launch end rejects shared storage");

  std::error_code ec;
  std::filesystem::remove_all(tmp, ec);
  if (failures != 0) {
    std::fprintf(stderr, "shader_cache_check failed: %d of %d checks\n",
                 failures, checks);
    return 1;
  }
  std::printf("shader_cache_check ok: %d checks\n", checks);
  return 0;
}
