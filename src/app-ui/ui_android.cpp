#include "ui_android.h"

#include <android/native_activity.h>
#include <jni.h>
#include <sys/sysinfo.h>
#include <time.h>

#include <cstdio>
#include <cstring>
#include <mutex>

namespace {

JNIEnv* get_env(ANativeActivity* activity, bool* attached) {
  *attached = false;
  if (!activity || !activity->vm) return nullptr;
  JNIEnv* env = nullptr;
  if (activity->vm->GetEnv(reinterpret_cast<void**>(&env),
                           JNI_VERSION_1_6) != JNI_OK) {
    if (activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) {
      return nullptr;
    }
    *attached = true;
  }
  return env;
}

void clear_exc(JNIEnv* env) {
  if (env->ExceptionCheck()) env->ExceptionClear();
}

jobject get_service(JNIEnv* env, jobject activity, const char* name) {
  jclass cls = env->GetObjectClass(activity);
  if (!cls) return nullptr;
  jmethodID mid = env->GetMethodID(cls, "getSystemService",
                                   "(Ljava/lang/String;)Ljava/lang/Object;");
  if (!mid) {
    clear_exc(env);
    env->DeleteLocalRef(cls);
    return nullptr;
  }
  jstring key = env->NewStringUTF(name);
  jobject svc = key ? env->CallObjectMethod(activity, mid, key) : nullptr;
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    svc = nullptr;
  }
  if (key) env->DeleteLocalRef(key);
  env->DeleteLocalRef(cls);
  return svc;
}

int has_transport(JNIEnv* env, jobject caps, jmethodID has, jint transport) {
  jboolean value = env->CallBooleanMethod(caps, has, transport);
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    return 0;
  }
  return value ? 1 : 0;
}

std::mutex g_saf_mutex;
char g_saf_uri[POCKETNT_UI_URI_MAX];
int g_saf_pending = 0;

void call_void_noargs(ANativeActivity* activity, const char* name,
                      const char* sig) {
  if (!activity || !activity->clazz) return;
  bool attached = false;
  JNIEnv* env = get_env(activity, &attached);
  if (!env) return;
  if (env->PushLocalFrame(16) == 0) {
    jobject act = activity->clazz;
    jclass cls = env->GetObjectClass(act);
    jmethodID mid = cls ? env->GetMethodID(cls, name, sig) : nullptr;
    if (mid) {
      env->CallVoidMethod(act, mid);
    }
    clear_exc(env);
    if (cls) env->DeleteLocalRef(cls);
    env->PopLocalFrame(nullptr);
  }
  if (attached) activity->vm->DetachCurrentThread();
}

}  // namespace

extern "C" void pocketnt_ui_android_fill_runtime(ANativeActivity* activity,
                                                 PocketntUiDevice* device) {
  if (!device) return;
  time_t now = time(nullptr);
  struct tm tmv {};
  if (localtime_r(&now, &tmv)) {
    device->hour = tmv.tm_hour;
    device->minute = tmv.tm_min;
  }
  struct sysinfo si {};
  if (sysinfo(&si) == 0 && si.mem_unit > 0) {
    unsigned long long unit = si.mem_unit;
    device->ram_total_mb = static_cast<int>(
        static_cast<unsigned long long>(si.totalram) * unit /
        (1024ULL * 1024ULL));
    device->ram_avail_mb = static_cast<int>(
        static_cast<unsigned long long>(si.freeram) * unit /
        (1024ULL * 1024ULL));
  }
  device->battery_pct = -1;
  device->thermal_status = -1;
  device->network_state = -1;
  if (!activity || !activity->clazz) return;

  bool attached = false;
  JNIEnv* env = get_env(activity, &attached);
  if (!env) return;
  jobject act = activity->clazz;
  if (env->PushLocalFrame(48) == 0) {
    jobject bm = get_service(env, act, "batterymanager");
    if (bm) {
      jclass cls = env->GetObjectClass(bm);
      jmethodID prop =
          cls ? env->GetMethodID(cls, "getIntProperty", "(I)I") : nullptr;
      if (prop) {
        jint value = env->CallIntMethod(bm, prop, 4);
        if (env->ExceptionCheck()) {
          env->ExceptionClear();
        } else if (value >= 0 && value <= 100) {
          device->battery_pct = static_cast<int>(value);
        }
      } else {
        clear_exc(env);
      }
      if (cls) env->DeleteLocalRef(cls);
    }

    jobject pm = get_service(env, act, "power");
    if (pm) {
      jclass cls = env->GetObjectClass(pm);
      jmethodID thermal = cls ? env->GetMethodID(cls, "getCurrentThermalStatus",
                                                 "()I")
                              : nullptr;
      if (thermal) {
        jint value = env->CallIntMethod(pm, thermal);
        if (env->ExceptionCheck()) {
          env->ExceptionClear();
        } else if (value >= 0 && value <= 6) {
          device->thermal_status = static_cast<int>(value);
        }
      } else {
        clear_exc(env);
      }
      if (cls) env->DeleteLocalRef(cls);
    }

    jobject cm = get_service(env, act, "connectivity");
    if (cm) {
      jclass cls = env->GetObjectClass(cm);
      jmethodID get_net =
          cls ? env->GetMethodID(cls, "getActiveNetwork",
                                 "()Landroid/net/Network;")
              : nullptr;
      if (get_net) {
        jobject net = env->CallObjectMethod(cm, get_net);
        if (env->ExceptionCheck()) {
          env->ExceptionClear();
          net = nullptr;
        }
        if (net) {
          jmethodID get_caps = env->GetMethodID(
              cls, "getNetworkCapabilities",
              "(Landroid/net/Network;)Landroid/net/NetworkCapabilities;");
          jobject nc = get_caps ? env->CallObjectMethod(cm, get_caps, net)
                                : nullptr;
          if (env->ExceptionCheck()) {
            env->ExceptionClear();
            nc = nullptr;
          }
          if (nc) {
            jclass ncls = env->GetObjectClass(nc);
            jmethodID has =
                ncls ? env->GetMethodID(ncls, "hasTransport", "(I)Z")
                     : nullptr;
            if (has) {
              int wifi = has_transport(env, nc, has, 1);
              int cell = has_transport(env, nc, has, 0);
              int eth = has_transport(env, nc, has, 3);
              int vpn = has_transport(env, nc, has, 4);
              int state = 5;
              if (wifi) state = 1;
              else if (cell) state = 2;
              else if (eth) state = 3;
              else if (vpn) state = 4;
              device->network_state = state;
            } else {
              clear_exc(env);
            }
            if (ncls) env->DeleteLocalRef(ncls);
          } else {
            device->network_state = 0;
          }
        } else {
          device->network_state = 0;
        }
      } else {
        clear_exc(env);
      }
      if (cls) env->DeleteLocalRef(cls);
    }
    env->PopLocalFrame(nullptr);
  }
  if (attached) activity->vm->DetachCurrentThread();
}

extern "C" int pocketnt_ui_android_requested_mode(
    ANativeActivity* activity) {
  if (!activity || !activity->clazz) return 0;
  bool attached = false;
  JNIEnv* env = get_env(activity, &attached);
  if (!env) return 0;
  int smoke = 0;
  if (env->PushLocalFrame(24) == 0) {
    jobject act = activity->clazz;
    jclass cls = env->GetObjectClass(act);
    jmethodID get_intent =
        cls ? env->GetMethodID(cls, "getIntent", "()Landroid/content/Intent;")
            : nullptr;
    jobject intent =
        get_intent ? env->CallObjectMethod(act, get_intent) : nullptr;
    if (env->ExceptionCheck()) {
      env->ExceptionClear();
      intent = nullptr;
    }
    if (intent) {
      jclass icls = env->GetObjectClass(intent);
      jmethodID get_extra =
          icls ? env->GetMethodID(icls, "getStringExtra",
                                  "(Ljava/lang/String;)Ljava/lang/String;")
               : nullptr;
      jstring key = get_extra ? env->NewStringUTF("mode") : nullptr;
      jstring val = (key && get_extra)
                        ? static_cast<jstring>(
                              env->CallObjectMethod(intent, get_extra, key))
                        : nullptr;
      if (env->ExceptionCheck()) {
        env->ExceptionClear();
        val = nullptr;
      }
      if (val) {
        const char* text = env->GetStringUTFChars(val, nullptr);
        if (text) {
          if (std::strcmp(text, "smoke") == 0) smoke = 1;
          env->ReleaseStringUTFChars(val, text);
        }
      }
      if (key) env->DeleteLocalRef(key);
    }
    env->PopLocalFrame(nullptr);
  }
  if (attached) activity->vm->DetachCurrentThread();
  return smoke;
}

extern "C" int pocketnt_ui_android_requested_exe(
    ANativeActivity* activity, char* out, int cap) {
  if (!out || cap <= 0) return 0;
  out[0] = '\0';
  if (!activity || !activity->clazz) return 0;
  bool attached = false;
  JNIEnv* env = get_env(activity, &attached);
  if (!env) return 0;
  int found = 0;
  if (env->PushLocalFrame(24) == 0) {
    jobject act = activity->clazz;
    jclass cls = env->GetObjectClass(act);
    jmethodID get_intent =
        cls ? env->GetMethodID(cls, "getIntent", "()Landroid/content/Intent;")
            : nullptr;
    jobject intent =
        get_intent ? env->CallObjectMethod(act, get_intent) : nullptr;
    if (env->ExceptionCheck()) {
      env->ExceptionClear();
      intent = nullptr;
    }
    if (intent) {
      jclass icls = env->GetObjectClass(intent);
      jmethodID get_extra =
          icls ? env->GetMethodID(icls, "getStringExtra",
                                  "(Ljava/lang/String;)Ljava/lang/String;")
               : nullptr;
      jstring key = get_extra ? env->NewStringUTF("exe") : nullptr;
      jstring val = (key && get_extra)
                        ? static_cast<jstring>(
                              env->CallObjectMethod(intent, get_extra, key))
                        : nullptr;
      if (env->ExceptionCheck()) {
        env->ExceptionClear();
        val = nullptr;
      }
      if (val) {
        const char* text = env->GetStringUTFChars(val, nullptr);
        if (text) {
          if (text[0]) {
            std::snprintf(out, static_cast<size_t>(cap), "%s", text);
            found = 1;
          }
          env->ReleaseStringUTFChars(val, text);
        }
      }
      if (key) env->DeleteLocalRef(key);
    }
    env->PopLocalFrame(nullptr);
  }
  if (attached) activity->vm->DetachCurrentThread();
  return found;
}

extern "C" void pocketnt_ui_android_fill_insets(ANativeActivity* activity,
                                              PocketntUiDevice* device) {
  if (!device) return;
  if (!activity || !activity->clazz) return;
  bool attached = false;
  JNIEnv* env = get_env(activity, &attached);
  if (!env) return;
  if (env->PushLocalFrame(16) == 0) {
    jobject act = activity->clazz;
    jclass cls = env->GetObjectClass(act);
    if (cls) {
      jmethodID top = env->GetMethodID(cls, "getStatusBarInsetPx", "()I");
      if (top) {
        jint v = env->CallIntMethod(act, top);
        if (!env->ExceptionCheck() && v >= 0) {
          device->status_bar_px = static_cast<int>(v);
        }
        clear_exc(env);
      }
      jmethodID bottom = env->GetMethodID(cls, "getNavBarInsetPx", "()I");
      if (bottom) {
        jint v = env->CallIntMethod(act, bottom);
        if (!env->ExceptionCheck() && v >= 0) {
          device->nav_bar_px = static_cast<int>(v);
        }
        clear_exc(env);
      }
      env->DeleteLocalRef(cls);
    }
    env->PopLocalFrame(nullptr);
  }
  if (attached) activity->vm->DetachCurrentThread();
}

extern "C" void pocketnt_ui_android_apply_window_flags(
    ANativeActivity* activity, unsigned int flags) {
  if (!activity || !activity->clazz) return;
  bool attached = false;
  JNIEnv* env = get_env(activity, &attached);
  if (!env) return;
  if (env->PushLocalFrame(16) == 0) {
    jobject act = activity->clazz;
    jclass cls = env->GetObjectClass(act);
    jmethodID mid =
        cls ? env->GetMethodID(cls, "applyWindowFlags", "(ZZZ)V") : nullptr;
    if (mid) {
      env->CallVoidMethod(
          act, mid,
          (flags & POCKETNT_UI_WINDOW_DARK_MENU_BAR) ? JNI_TRUE : JNI_FALSE,
          (flags & POCKETNT_UI_WINDOW_TRANSPARENT_SURFACE) ? JNI_TRUE
                                                           : JNI_FALSE,
          (flags & POCKETNT_UI_WINDOW_CRISP_ICONS) ? JNI_TRUE : JNI_FALSE);
    }
    clear_exc(env);
    if (cls) env->DeleteLocalRef(cls);
    env->PopLocalFrame(nullptr);
  }
  if (attached) activity->vm->DetachCurrentThread();
}

extern "C" void pocketnt_ui_android_start_saf_picker(
    ANativeActivity* activity) {
  call_void_noargs(activity, "startSafFolderPicker", "()V");
}

extern "C" void pocketnt_ui_android_request_own_window(
    ANativeActivity* activity) {
  call_void_noargs(activity, "requestOwnWindow", "()V");
}

extern "C" void pocketnt_ui_android_request_pin_shortcut(
    ANativeActivity* activity) {
  call_void_noargs(activity, "requestPinShortcut", "()V");
}

extern "C" int pocketnt_ui_android_take_saf_result(char* out_uri, int cap) {
  if (!out_uri || cap <= 0) return 0;
  std::lock_guard<std::mutex> lock(g_saf_mutex);
  if (!g_saf_pending) return 0;
  std::snprintf(out_uri, static_cast<size_t>(cap), "%s", g_saf_uri);
  g_saf_pending = 0;
  return 1;
}

extern "C" JNIEXPORT void JNICALL
Java_com_pocketnt_lab_PocketntActivity_nativeSafTreeResult(JNIEnv* env,
                                                            jclass,
                                                            jstring juri) {
  char tmp[POCKETNT_UI_URI_MAX];
  tmp[0] = '\0';
  if (env && juri) {
    const char* text = env->GetStringUTFChars(juri, nullptr);
    if (text) {
      std::snprintf(tmp, sizeof(tmp), "%s", text);
      env->ReleaseStringUTFChars(juri, text);
    }
  }
  std::lock_guard<std::mutex> lock(g_saf_mutex);
  std::snprintf(g_saf_uri, sizeof(g_saf_uri), "%s", tmp);
  g_saf_pending = 1;
}

extern "C" int pocketnt_ui_android_requested_screen(
    ANativeActivity* activity) {
  if (!activity || !activity->clazz) return -1;
  bool attached = false;
  JNIEnv* env = get_env(activity, &attached);
  if (!env) return -1;
  int result = -1;
  if (env->PushLocalFrame(24) == 0) {
    jobject act = activity->clazz;
    jclass cls = env->GetObjectClass(act);
    jmethodID get_intent =
        cls ? env->GetMethodID(cls, "getIntent", "()Landroid/content/Intent;")
            : nullptr;
    jobject intent =
        get_intent ? env->CallObjectMethod(act, get_intent) : nullptr;
    if (env->ExceptionCheck()) {
      env->ExceptionClear();
      intent = nullptr;
    }
    if (intent) {
      jclass icls = env->GetObjectClass(intent);
      jmethodID get_extra =
          icls ? env->GetMethodID(icls, "getStringExtra",
                                  "(Ljava/lang/String;)Ljava/lang/String;")
               : nullptr;
      jstring key = get_extra ? env->NewStringUTF("screen") : nullptr;
      jstring val = (key && get_extra)
                        ? static_cast<jstring>(
                              env->CallObjectMethod(intent, get_extra, key))
                        : nullptr;
      if (env->ExceptionCheck()) {
        env->ExceptionClear();
        val = nullptr;
      }
      if (val) {
        const char* text = env->GetStringUTFChars(val, nullptr);
        if (text) {
          if (std::strcmp(text, "ui") == 0 ||
              std::strcmp(text, "home") == 0) {
            result = POCKETNT_UI_SCREEN_HOME;
          } else if (std::strcmp(text, "setup") == 0) {
            result = POCKETNT_UI_SCREEN_SETUP;
          } else if (std::strcmp(text, "desktop") == 0) {
            result = POCKETNT_UI_SCREEN_DESKTOP;
          }
          env->ReleaseStringUTFChars(val, text);
        }
      }
      if (key) env->DeleteLocalRef(key);
    }
    env->PopLocalFrame(nullptr);
  }
  if (attached) activity->vm->DetachCurrentThread();
  return result;
}
