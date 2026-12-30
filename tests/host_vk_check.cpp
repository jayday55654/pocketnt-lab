#include <cstdio>
#include <dlfcn.h>

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: %s <libpocketnt_gpu_vk.so> <stub_icd.so>\n", argv[0]);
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

  const int rc_missing = fn("/nonexistent/pocketnt-missing-icd.so");
  const int rc_empty = fn("");
  const int rc_stub = fn(argv[2]);
  dlclose(lib);

  std::printf("missing_icd=%d (expect -2) empty_path=%d (expect -1) stub_icd=%d (expect 0)\n",
              rc_missing, rc_empty, rc_stub);

  int fail = 0;
  if (rc_missing != -2) { std::fprintf(stderr, "FAIL: missing ICD returned %d\n", rc_missing); fail = 1; }
  if (rc_empty != -1) { std::fprintf(stderr, "FAIL: empty path returned %d\n", rc_empty); fail = 1; }
  if (rc_stub != 0) { std::fprintf(stderr, "FAIL: stub ICD returned %d\n", rc_stub); fail = 1; }
  return fail;
}
