#!/usr/bin/env bash
set -euo pipefail

: "${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to your Android NDK r27+ path}"
: "${SWEETLOADER_INCLUDE_DIR:?Set SWEETLOADER_INCLUDE_DIR to SweetLoader-main/include}"

BUILD_DIR="build-arm64"
DIST_DIR="dist/citematica-caramel"

cmake -B "$BUILD_DIR" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-28 \
  -DCMAKE_BUILD_TYPE=Release \
  -DSWEETLOADER_INCLUDE_DIR="$SWEETLOADER_INCLUDE_DIR"

cmake --build "$BUILD_DIR" -j

rm -rf "$DIST_DIR"
mkdir -p "$DIST_DIR"
cp manifest.json icon.png "$DIST_DIR/"
cp "$BUILD_DIR/libcitematica.so" "$DIST_DIR/"

(cd dist && zip -r ../citematica-caramel-arm64-v8a.zip citematica-caramel)
echo "Packaged: citematica-caramel-arm64-v8a.zip"
