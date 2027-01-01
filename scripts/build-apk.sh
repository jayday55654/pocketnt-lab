#!/usr/bin/env bash
set -euo pipefail
BUILD_DIR="${1:-build/apk}"
ABI="${ABI:-arm64-v8a}"
PLATFORM="${PLATFORM:-android-29}"
SDK="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}"
NDK_PATH="${NDK_DIR:-${ANDROID_NDK_HOME:-}}"
BT_VERSION="${BUILD_TOOLS_VERSION:-35.0.0}"
API_LEVEL="${API_LEVEL:-35}"

if [ -z "$NDK_PATH" ] || [ ! -f "$NDK_PATH/build/cmake/android.toolchain.cmake" ]; then
  echo "Android NDK not found" >&2
  exit 1
fi
BT="$SDK/build-tools/$BT_VERSION"
ANDROID_JAR="$SDK/platforms/android-$API_LEVEL/android.jar"
if [ -z "$SDK" ] || [ ! -d "$BT" ] || [ ! -f "$ANDROID_JAR" ]; then
  echo "Android SDK not found: need build-tools $BT_VERSION and platforms;android-$API_LEVEL" >&2
  exit 1
fi

TARGETS="pocketnt_app pocketnt_gpu_vk pocketnt_probe"
case "$ABI" in
  arm64-v8a) TARGETS="$TARGETS main_hook hook_impl" ;;
  x86_64) TARGETS="$TARGETS pocketnt_bad_icd pocketnt_bad_icd_4k" ;;
esac

cmake -S . -B "$BUILD_DIR/native" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$NDK_PATH/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI="$ABI" -DANDROID_PLATFORM="$PLATFORM"
cmake --build "$BUILD_DIR/native" -j --target $TARGETS
cp "$BUILD_DIR/native/pocketnt_probe" "$BUILD_DIR/pocketnt_probe"
cp "$BUILD_DIR/native/libpocketnt_gpu_vk.so" "$BUILD_DIR/libpocketnt_gpu_vk.so"
if [ "$ABI" = "x86_64" ]; then
  cp "$BUILD_DIR/native/libpocketnt_bad_icd.so" "$BUILD_DIR/libpocketnt_bad_icd.so"
  cp "$BUILD_DIR/native/libpocketnt_bad_icd_4k.so" "$BUILD_DIR/libpocketnt_bad_icd_4k.so"
fi

STAGE="$BUILD_DIR/stage"
rm -rf "$STAGE"
mkdir -p "$STAGE/lib/$ABI"
cp "$BUILD_DIR/native/libpocketnt_app.so" "$BUILD_DIR/native/libpocketnt_gpu_vk.so" \
  "$BUILD_DIR/native/libpocketnt_m3_bootstrap.so" \
  "$BUILD_DIR/native/libpocketnt_ui.so" "$STAGE/lib/$ABI/"
if [ "$ABI" = "arm64-v8a" ]; then
  for hook in libmain_hook.so libhook_impl.so; do
    if [ ! -f "$BUILD_DIR/native/adrenohooks/$hook" ]; then
      echo "missing adrenotools hook: $hook" >&2
      exit 1
    fi
    cp "$BUILD_DIR/native/adrenohooks/$hook" "$STAGE/lib/$ABI/"
    cp "$BUILD_DIR/native/adrenohooks/$hook" "$BUILD_DIR/$hook"
  done
fi

"$BT/aapt2" compile --dir app/res -o "$BUILD_DIR/res.zip"
"$BT/aapt2" link -o "$BUILD_DIR/unsigned.apk" \
  -I "$ANDROID_JAR" --manifest app/AndroidManifest.xml "$BUILD_DIR/res.zip"
(cd "$STAGE" && zip -q -0 -r "../unsigned.apk" "lib")
"$BT/zipalign" -P 16 -f 4 "$BUILD_DIR/unsigned.apk" "$BUILD_DIR/aligned.apk"

KS="$BUILD_DIR/debug.keystore"
if [ ! -f "$KS" ]; then
  keytool -genkeypair -keystore "$KS" -storepass android -keypass android \
    -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 \
    -dname "CN=Android Debug,O=Android,C=US" >/dev/null
fi
"$BT/apksigner" sign --ks "$KS" --ks-pass pass:android --key-pass pass:android \
  --out "$BUILD_DIR/pocketnt-lab-debug.apk" "$BUILD_DIR/aligned.apk"
"$BT/zipalign" -c -P 16 4 "$BUILD_DIR/pocketnt-lab-debug.apk"
echo "APK: $BUILD_DIR/pocketnt-lab-debug.apk"
