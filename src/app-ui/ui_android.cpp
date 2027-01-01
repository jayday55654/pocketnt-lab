#include "ui_android.h"

#include <android/native_activity.h>
#include <jni.h>
#include <sys/sysinfo.h>
#include <time.h>

#include <cstring>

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
