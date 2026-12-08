#!/usr/bin/env bash
# Cross-compile libmain.so + libSDL3.so (arm64-v8a) for Android with NDK 27 + Cranelift ARM64 JIT.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SDK="${ANDROID_SDK:-/sdk}"
NDK="${ANDROID_NDK_HOME:-$SDK/ndk/27.3.13750724}"
CMAKE="$SDK/cmake/3.31.6/bin/cmake"
NINJA="$SDK/cmake/3.31.6/bin/ninja"
JIT_LIB="$ROOT/jit/target/aarch64-linux-android/release/libfomjit.a"

if [ ! -f "$JIT_LIB" ]; then
    echo "ERROR: $JIT_LIB missing — run cargo build --release --target aarch64-linux-android --lib in jit/" >&2
    exit 1
fi

if [ ! -f "$ROOT/third_party/SDL3-3.4.8/CMakeLists.txt" ]; then
    bash "$ROOT/tools/fetch_deps.sh"
fi

BD="$ROOT/build/android-arm64"
mkdir -p "$BD"

"$CMAKE" -S "$ROOT/android/native" -B "$BD" -G Ninja \
    -DCMAKE_MAKE_PROGRAM="$NINJA" \
    -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a \
    -DANDROID_PLATFORM=android-29 \
    -DANDROID_STL=c++_static \
    -DCMAKE_BUILD_TYPE=Release \
    -DFOM_JIT_LIB="$JIT_LIB"

"$NINJA" -C "$BD" -j"${JOBS:-12}" main SDL3-shared

JNI_DIR="$ROOT/android/app/src/main/jniLibs/arm64-v8a"
mkdir -p "$JNI_DIR"
STRIP="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
"$STRIP" --strip-unneeded -o "$JNI_DIR/libmain.so" "$BD/libmain.so"
"$STRIP" --strip-unneeded -o "$JNI_DIR/libSDL3.so" "$(find "$BD" -name 'libSDL3.so' | head -n 1)"

# Verify 16-KiB ELF LOAD segment alignment (p_align >= 0x4000)
READELF="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-readelf"
for so in "$JNI_DIR/libmain.so" "$JNI_DIR/libSDL3.so"; do
    echo "=== ELF alignment check: $(basename "$so") ==="
    "$READELF" -l "$so" | grep -E "LOAD" || true
done
ls -lh "$JNI_DIR"
