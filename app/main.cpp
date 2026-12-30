#include <android/log.h>
#include <android_native_app_glue.h>
#include "page_guard.hpp"

extern "C" int pocketnt_vk_can_load_icd(const char* icd_path);

namespace {
void handle_cmd(android_app* app, int32_t cmd) {
  (void)app;
  if (cmd == APP_CMD_INIT_WINDOW) {
    const auto page = pocketnt::shim::query_page_info();
    const int rc = pocketnt_vk_can_load_icd("");
    __android_log_print(ANDROID_LOG_INFO, "PocketNT",
                        "host_page=%ld requires_16k_shim=%d vk_probe=%d",
                        page.host_page_bytes, page.requires_16k_translation ? 1 : 0, rc);
  }
}
}

void android_main(android_app* app) {
  app->onAppCmd = handle_cmd;
  while (!app->destroyRequested) {
    android_poll_source* source = nullptr;
    int events = 0;
    while (ALooper_pollOnce(-1, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0) {
      if (source) source->process(app, source);
    }
  }
}
