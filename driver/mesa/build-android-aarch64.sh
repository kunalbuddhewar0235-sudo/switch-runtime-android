#!/usr/bin/env bash
set -Eeuo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
WORK_DIR="${WORK_DIR:-$SCRIPT_DIR/.work}"
OUTPUT_DIR="${OUTPUT_DIR:-$SCRIPT_DIR/out}"
MESA_REPO="https://gitlab.freedesktop.org/mesa/mesa.git"
MESA_COMMIT="959338a325b2ef29977b68cd67fd34df39a97093"
A810_SUPPORT_COMMIT="f560760b273ecd60c4de344578abcacc04103101"
MESA_VERSION_EXPECTED="26.3.2"
ANDROID_API_LEVEL="${ANDROID_API_LEVEL:-34}"
NINJA_JOBS="${NINJA_JOBS:-$(nproc)}"

log() { printf '\n==> %s\n' "$*"; }
die() { printf '\nERROR: %s\n' "$*" >&2; exit 1; }

ANDROID_NDK_ROOT="${ANDROID_NDK_ROOT:-${ANDROID_NDK_HOME:-}}"
[[ -n "$ANDROID_NDK_ROOT" ]] || die "Set ANDROID_NDK_ROOT to the installed Android NDK directory"
[[ -d "$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin" ]] || die "Expected Linux x86_64 NDK toolchain under $ANDROID_NDK_ROOT"
[[ "$ANDROID_API_LEVEL" =~ ^[0-9]+$ ]] || die "ANDROID_API_LEVEL must be numeric"

NDK_BIN="$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin"
CC="$NDK_BIN/aarch64-linux-android${ANDROID_API_LEVEL}-clang"
CXX="$NDK_BIN/aarch64-linux-android${ANDROID_API_LEVEL}-clang++"
for tool in "$CC" "$CXX" "$NDK_BIN/llvm-ar" "$NDK_BIN/llvm-strip" "$NDK_BIN/ld.lld" "$NDK_BIN/llvm-readelf"; do
    [[ -x "$tool" ]] || die "Required NDK tool is missing: $tool"
done

for tool in git python3 meson ninja flex bison pkg-config glslangValidator; do
    command -v "$tool" >/dev/null 2>&1 || die "Missing host dependency: $tool"
done
python3 -c 'import mako, packaging, yaml' || die "Missing Python modules; install Mako, packaging and PyYAML"

mkdir -p "$WORK_DIR" "$OUTPUT_DIR"
WORK_DIR="$(cd "$WORK_DIR" && pwd)"
OUTPUT_DIR="$(cd "$OUTPUT_DIR" && pwd)"
SOURCE_DIR="$WORK_DIR/mesa"
BUILD_DIR="$WORK_DIR/build-android-aarch64"
INSTALL_DIR="$WORK_DIR/install"
CROSS_FILE="$WORK_DIR/android-aarch64.ini"

rm -f "$OUTPUT_DIR/libvulkan_freedreno.so" "$OUTPUT_DIR/mesa-build-info.txt" "$OUTPUT_DIR/sha256sum.txt"
rm -rf "$SOURCE_DIR" "$BUILD_DIR" "$INSTALL_DIR"

log "Fetch pinned upstream Mesa commit $MESA_COMMIT"
git init -q "$SOURCE_DIR"
git -C "$SOURCE_DIR" remote add origin "$MESA_REPO"
git -C "$SOURCE_DIR" fetch --depth=1 origin "$MESA_COMMIT"
git -C "$SOURCE_DIR" -c advice.detachedHead=false checkout --quiet --detach FETCH_HEAD

ACTUAL_COMMIT="$(git -C "$SOURCE_DIR" rev-parse HEAD)"
[[ "$ACTUAL_COMMIT" == "$MESA_COMMIT" ]] || die "Mesa commit mismatch: expected $MESA_COMMIT, got $ACTUAL_COMMIT"
MESA_VERSION="$(tr -d '[:space:]' < "$SOURCE_DIR/VERSION")"
[[ "$MESA_VERSION" == "$MESA_VERSION_EXPECTED" ]] || die "Mesa version mismatch: expected $MESA_VERSION_EXPECTED, got $MESA_VERSION"

log "Verify upstream Adreno 810 device-table entry (support commit $A810_SUPPORT_COMMIT)"
python3 - "$SOURCE_DIR/src/freedreno/common/freedreno_devices.py" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text(encoding="utf-8")
marker = 'GPUId(chip_id=0xffff44010000, name="Adreno (TM) 810")'
index = source.find(marker)
if index < 0:
    raise SystemExit("Pinned Mesa source is missing the expected Adreno 810 chip-ID entry")
entry = source[index:index + 1800]
if "CHIP.A8XX" not in entry:
    raise SystemExit("Adreno 810 entry does not select the expected A8XX device class")
print("Adreno 810 chip-ID and A8XX device-class entry verified")
PY

log "Write Meson Android ARM64 cross file (API $ANDROID_API_LEVEL)"
cat > "$CROSS_FILE" <<CROSS
[constants]
ndk_bin = '$NDK_BIN'

[binaries]
ar = ndk_bin / 'llvm-ar'
c = [ndk_bin / 'aarch64-linux-android${ANDROID_API_LEVEL}-clang']
cpp = [ndk_bin / 'aarch64-linux-android${ANDROID_API_LEVEL}-clang++', '-fno-exceptions', '-fno-unwind-tables', '-fno-asynchronous-unwind-tables', '--start-no-unused-arguments', '-static-libstdc++', '--end-no-unused-arguments']
c_ld = ndk_bin / 'ld.lld'
cpp_ld = ndk_bin / 'ld.lld'
strip = ndk_bin / 'llvm-strip'

[host_machine]
system = 'android'
cpu_family = 'aarch64'
cpu = 'armv8'
endian = 'little'

[properties]
needs_exe_wrapper = true
CROSS

log "Configure Mesa Turnip for Android + KGSL"
meson setup "$BUILD_DIR" "$SOURCE_DIR" \
    --cross-file "$CROSS_FILE" \
    --prefix "$INSTALL_DIR" \
    -Dbuildtype=release \
    -Dstrip=true \
    -Dplatforms=android \
    -Dplatform-sdk-version="$ANDROID_API_LEVEL" \
    -Dandroid-stub=true \
    -Dandroid-libbacktrace=disabled \
    -Degl=disabled \
    -Dgallium-drivers= \
    -Dvideo-codecs= \
    -Dvulkan-drivers=freedreno \
    -Dfreedreno-kmds=kgsl

log "Compile Mesa Turnip"
meson compile -C "$BUILD_DIR" -j "$NINJA_JOBS"

log "Install to private staging prefix"
meson install -C "$BUILD_DIR"

LIBRARY_PATH="$(find "$INSTALL_DIR" -type f -name libvulkan_freedreno.so -print -quit)"
[[ -n "$LIBRARY_PATH" && -f "$LIBRARY_PATH" ]] || die "Build completed but libvulkan_freedreno.so was not installed"

log "Verify ELF architecture"
"$NDK_BIN/llvm-readelf" --file-header "$LIBRARY_PATH" > "$WORK_DIR/elf-header.txt"
grep -Eiq 'Machine:.*(AArch64|ARM64)' "$WORK_DIR/elf-header.txt" || die "Output library is not AArch64"
install -m 0644 "$LIBRARY_PATH" "$OUTPUT_DIR/libvulkan_freedreno.so"

NDK_REVISION="$(sed -n 's/^Pkg.Revision *= *//p' "$ANDROID_NDK_ROOT/source.properties" | head -n1)"
MESON_VERSION="$(meson --version)"
PYTHON_VERSION="$(python3 --version 2>&1)"

cat > "$OUTPUT_DIR/mesa-build-info.txt" <<INFO
Mesa version: $MESA_VERSION
Mesa commit: $ACTUAL_COMMIT
Adreno 810 support commit: $A810_SUPPORT_COMMIT
Mesa repository: $MESA_REPO
Android NDK revision: $NDK_REVISION
Android API compile level: $ANDROID_API_LEVEL
Target ABI: arm64-v8a
Meson version: $MESON_VERSION
Python: $PYTHON_VERSION
Vulkan driver: freedreno (Turnip)
Kernel backend: kgsl
Downstream Mesa patches: none
ELF machine: AArch64
Hardware validation: NOT PERFORMED
INFO

(
    cd "$OUTPUT_DIR"
    sha256sum libvulkan_freedreno.so > sha256sum.txt
)

log "Build complete"
cat "$OUTPUT_DIR/mesa-build-info.txt"
cat "$OUTPUT_DIR/sha256sum.txt"
