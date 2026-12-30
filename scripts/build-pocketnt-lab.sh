#!/usr/bin/env bash
set -euo pipefail
BUILD_DIR="${1:-build/arm64-v8a}"
ABI="${ABI:-arm64-v8a}"
PLATFORM="${PLATFORM:-android-29}"
NDK_PATH="${NDK_DIR:-${ANDROID_NDK_HOME:-}}"
if [ -z "$NDK_PATH" ] || [ ! -f "$NDK_PATH/build/cmake/android.toolchain.cmake" ]; then
  echo "NDK not found; running host CMake check..."
  cmake -S . -B "build/host-check" -G Ninja 2>/dev/null || cmake -S . -B "build/host-check"
  cmake --build "build/host-check"
  exit 0
fi
cmake -S . -B "$BUILD_DIR" \
  -DCMAKE_TOOLCHAIN_FILE="$NDK_PATH/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI="$ABI" -DANDROID_PLATFORM="$PLATFORM" -G Ninja
cmake --build "$BUILD_DIR" -j
