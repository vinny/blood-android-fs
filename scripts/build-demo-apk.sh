#!/usr/bin/env bash
# Builds the signed Android demo APK (arm64-v8a) without Gradle.
# Requires: blood, ANDROID_HOME, ANDROID_NDK_HOME, javac, keytool, zip.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEMO="$ROOT/examples/android-permission-demo"
OUT="$ROOT/build/apk"
BLOOD_SO="$ROOT/build/demo_blood/libblood_fs_demo.so"

SDK="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}"
if [ -z "$SDK" ] || [ ! -d "$SDK" ]; then
  echo "error: ANDROID_HOME or ANDROID_SDK_ROOT must point to the Android SDK." >&2
  exit 1
fi

NDK="${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-${NDK_HOME:-${ANDROID_NDK_LATEST_HOME:-}}}}"
if [ -z "$NDK" ] || [ ! -d "$NDK" ]; then
  echo "error: ANDROID_NDK_HOME must point to the Android NDK." >&2
  exit 1
fi

BT="$(find "$SDK/build-tools" -mindepth 1 -maxdepth 1 -type d | sort -V | tail -n 1)"
if [ -z "$BT" ]; then
  echo "error: no build-tools found under $SDK/build-tools." >&2
  exit 1
fi

PLATFORM="$(find "$SDK/platforms" -mindepth 1 -maxdepth 1 -type d -name 'android-*' | sort -V | tail -n 1)"
if [ -z "$PLATFORM" ]; then
  echo "error: no platform found under $SDK/platforms." >&2
  exit 1
fi
ANDROID_JAR="$PLATFORM/android.jar"

STRIP="$(find "$NDK/toolchains/llvm/prebuilt" -name 'llvm-strip' | head -n 1)"
if [ -z "$STRIP" ]; then
  echo "error: llvm-strip not found under $NDK." >&2
  exit 1
fi

mkdir -p "$(dirname "$BLOOD_SO")"
rm -rf "$OUT"
mkdir -p "$OUT/classes" "$OUT/dex" "$OUT/lib/arm64-v8a"

# Ensure Blood picks the NDK clang for android-arm64.
(
  cd "$ROOT"
  env -u BLOOD_CC ANDROID_NDK_HOME="$NDK" \
    blood build blood_fs_demo.main --emit cdylib --target android-arm64 -o "$BLOOD_SO"
)

SO_PATH="$OUT/lib/arm64-v8a/libblood_fs_demo.so"
cp "$BLOOD_SO" "$SO_PATH"
"$STRIP" --strip-unneeded "$SO_PATH"

javac -source 11 -target 11 -cp "$ANDROID_JAR" -d "$OUT/classes" \
  "$DEMO/src/main/java/com/vinny/bloodfs/BloodFsActivity.java"

find "$OUT/classes/com/vinny/bloodfs" -name '*.class' -print0 | \
  xargs -0 "$BT/d8" --min-api 28 --lib "$ANDROID_JAR" --output "$OUT/dex"

"$BT/aapt2" link -I "$ANDROID_JAR" --manifest "$DEMO/AndroidManifest.xml" \
  --min-sdk-version 28 --target-sdk-version 35 \
  --version-code 2 --version-name 0.2.1 \
  -o "$OUT/unsigned.apk"

(
  cd "$OUT/dex"
  zip -u "$OUT/unsigned.apk" classes.dex
)
(
  cd "$OUT"
  zip -0 -u "$OUT/unsigned.apk" lib/arm64-v8a/libblood_fs_demo.so
)

"$BT/zipalign" -f -p 4 "$OUT/unsigned.apk" "$OUT/aligned.apk"

KS="$HOME/.android/debug.keystore"
if [ ! -f "$KS" ]; then
  mkdir -p "$HOME/.android"
  keytool -genkey -v -keystore "$KS" -storepass android -alias androiddebugkey \
    -keypass android -keyalg RSA -keysize 2048 -validity 10000 \
    -dname "CN=Android Debug,O=Android,C=US"
fi

FINAL_APK="$OUT/blood_fs_demo.apk"
"$BT/apksigner" sign --ks "$KS" --ks-pass pass:android --key-pass pass:android \
  --out "$FINAL_APK" "$OUT/aligned.apk"

echo "Built $FINAL_APK ($(wc -c < "$FINAL_APK") bytes, libblood_fs_demo.so stripped: $(wc -c < "$SO_PATH") bytes)"
