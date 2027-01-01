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
JAVAC_BIN="${JAVAC:-}"
if [ -z "$JAVAC_BIN" ]; then
  if [ -n "${JAVA_HOME:-}" ] && [ -x "$JAVA_HOME/bin/javac" ]; then
    JAVAC_BIN="$JAVA_HOME/bin/javac"
  elif command -v javac >/dev/null 2>&1; then
    JAVAC_BIN="$(command -v javac)"
  fi
fi
if [ -z "$JAVAC_BIN" ] || [ ! -x "$JAVAC_BIN" ]; then
  echo "javac not found (set JAVA_HOME or JAVAC); needed for app Java sources" >&2
  exit 1
fi
if [ ! -x "$BT/d8" ]; then
  echo "d8 not found in build-tools $BT_VERSION" >&2
  exit 1
fi
export PATH="$(dirname "$JAVAC_BIN"):$PATH"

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
  "$BUILD_DIR/native/libpocketnt_session.so" \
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

CLASSES_DIR="$BUILD_DIR/classes"
DEX_DIR="$BUILD_DIR/dex"
rm -rf "$CLASSES_DIR" "$DEX_DIR"
mkdir -p "$CLASSES_DIR" "$DEX_DIR"
"$JAVAC_BIN" -source 8 -target 8 -encoding UTF-8 \
  -bootclasspath "$ANDROID_JAR" -classpath "$ANDROID_JAR" \
  -d "$CLASSES_DIR" app/java/com/pocketnt/lab/*.java
"$BT/d8" --lib "$ANDROID_JAR" --min-api 29 --output "$DEX_DIR" \
  "$CLASSES_DIR"/com/pocketnt/lab/*.class
if [ ! -s "$DEX_DIR/classes.dex" ]; then
  echo "d8 did not produce classes.dex" >&2
  exit 1
fi
cp "$DEX_DIR/classes.dex" "$STAGE/classes.dex"
mkdir -p "$STAGE/assets/config"
cp config/get-programs.json "$STAGE/assets/config/get-programs.json"
cp config/runtime-manifest.json "$STAGE/assets/config/runtime-manifest.json"

"$BT/aapt2" compile --dir app/res -o "$BUILD_DIR/res.zip"
"$BT/aapt2" link -o "$BUILD_DIR/unsigned.apk" \
  -I "$ANDROID_JAR" --manifest app/AndroidManifest.xml "$BUILD_DIR/res.zip"
(cd "$STAGE" && zip -q -0 -r "../unsigned.apk" "lib" && zip -q -r "../unsigned.apk" classes.dex assets)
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
