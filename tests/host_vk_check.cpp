#include <cstdio>
#include <dlfcn.h>

static bool write_text(const char* path) {
  FILE* f = std::fopen(path, "wb");
  if (!f) return false;
  std::fputs("not an elf", f);
  std::fclose(f);
  return true;
}

int main(int argc, char** argv) {
  if (argc != 5) {
    std::fprintf(stderr,
                 "usage: %s <libpocketnt_gpu_vk.so> <stub_icd_16k.so> "
                 "<stub_icd_4k.so> <bad_icd.so>\n",
                 argv[0]);
    return 2;
  }
  void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!lib) {
    std::fprintf(stderr, "dlopen %s failed: %s\n", argv[1], dlerror());
    return 3;
  }
  using fn_t = int (*)(const char*);
  auto fn = reinterpret_cast<fn_t>(dlsym(lib, "pocketnt_vk_can_load_icd"));
  if (!fn) {
    std::fprintf(stderr, "dlsym pocketnt_vk_can_load_icd failed: %s\n", dlerror());
    dlclose(lib);
    return 4;
  }

  const char* text_path = "/tmp/pocketnt-bad-icd.txt";
  write_text(text_path);

  const int rc_empty = fn("");
  const int rc_missing = fn("/nonexistent/pocketnt-missing-icd.so");
  const int rc_stub16 = fn(argv[2]);
  const int rc_stub4 = fn(argv[3]);
  const int rc_bad = fn(argv[4]);
  const int rc_text = fn(text_path);
  const int rc_sdcard = fn("/sdcard/pocketnt-evil.so");
  const int rc_storage = fn("/storage/emulated/0/pocketnt-evil.so");
  dlclose(lib);
  std::remove(text_path);

  std::printf("empty=%d (expect -1) missing=%d (expect -2) stub16k=%d (expect 0) "
              "stub4k=%d (expect -4) bad_negotiate=%d (expect 0) text=%d (expect -4) "
              "sdcard=%d (expect -5) storage=%d (expect -5)\n",
              rc_empty, rc_missing, rc_stub16, rc_stub4, rc_bad, rc_text,
              rc_sdcard, rc_storage);

  int fail = 0;
  if (rc_empty != -1) { std::fprintf(stderr, "FAIL: empty path returned %d\n", rc_empty); fail = 1; }
  if (rc_missing != -2) { std::fprintf(stderr, "FAIL: missing ICD returned %d\n", rc_missing); fail = 1; }
  if (rc_stub16 != 0) { std::fprintf(stderr, "FAIL: 16K stub returned %d\n", rc_stub16); fail = 1; }
  if (rc_stub4 != -4) { std::fprintf(stderr, "FAIL: 4K stub returned %d\n", rc_stub4); fail = 1; }
  if (rc_bad != 0) { std::fprintf(stderr, "FAIL: bad-negotiate stub returned %d\n", rc_bad); fail = 1; }
  if (rc_text != -4) { std::fprintf(stderr, "FAIL: text file returned %d\n", rc_text); fail = 1; }
  if (rc_sdcard != -5) { std::fprintf(stderr, "FAIL: /sdcard path returned %d\n", rc_sdcard); fail = 1; }
  if (rc_storage != -5) { std::fprintf(stderr, "FAIL: /storage path returned %d\n", rc_storage); fail = 1; }
  return fail;
}
