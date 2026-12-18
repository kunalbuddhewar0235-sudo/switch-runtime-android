#!/usr/bin/env bash
set -Eeuo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
OUTPUT_FILE="${OUTPUT_FILE:-/tmp/peanut-adreno810-device-info.txt}"

command -v adb >/dev/null 2>&1 || {
    echo "ERROR: adb is not installed or not on PATH" >&2
    exit 1
}

ADB=(adb)
if [[ -n "${ANDROID_SERIAL:-}" ]]; then
    ADB+=(-s "$ANDROID_SERIAL")
fi

STATE="$("${ADB[@]}" get-state 2>/dev/null || true)"
[[ "$STATE" == "device" ]] || {
    echo "ERROR: no authorized Android device is ready (adb state: ${STATE:-unavailable})" >&2
    exit 1
}

remote() {
    "${ADB[@]}" shell "$1" 2>/dev/null | tr -d '\r' || true
}

mkdir -p "$(dirname "$OUTPUT_FILE")"
{
    echo "Peanut Native GPU — read-only Android graphics inventory"
    echo "Collected: $(date -u +'%Y-%m-%dT%H:%M:%SZ')"
    echo "Device serial: redacted"
    echo

    echo "[Android properties]"
    for property in \
        ro.product.manufacturer \
        ro.product.model \
        ro.product.device \
        ro.product.board \
        ro.build.version.release \
        ro.build.version.sdk \
        ro.build.fingerprint \
        ro.hardware \
        ro.hardware.vulkan \
        ro.hardware.egl \
        ro.hardware.gralloc \
        ro.vendor.vulkan.version; do
        printf '%s: ' "$property"
        remote "getprop $property" | head -n1
    done
    echo

    echo "[KGSL sysfs]"
    remote 'for f in /sys/class/kgsl/kgsl-3d0/gpu_model /sys/class/kgsl/kgsl-3d0/gpu_id /sys/class/kgsl/kgsl-3d0/chip_id /sys/class/kgsl/kgsl-3d0/max_clock /sys/class/kgsl/kgsl-3d0/gpu_available_frequencies /sys/class/kgsl/kgsl-3d0/gpu_busy_percentage; do if [ -r "$f" ]; then printf "%s: " "$f"; cat "$f"; else printf "%s: unavailable or not readable\n" "$f"; fi; done'
    echo

    echo "[KGSL device node]"
    remote 'if [ -e /dev/kgsl-3d0 ]; then ls -l /dev/kgsl-3d0; else echo /dev/kgsl-3d0-not-visible; fi'
    echo

    echo "[Vendor Vulkan HAL candidates]"
    remote 'if [ -d /vendor/lib64/hw ]; then ls -l /vendor/lib64/hw 2>/dev/null | grep -i vulkan || echo no-vulkan-library-entry-visible; else echo /vendor/lib64/hw-unavailable; fi'
    echo

    echo "[SurfaceFlinger graphics summary]"
    remote 'dumpsys SurfaceFlinger 2>/dev/null | grep -iE "GLES:|Vulkan|Adreno|driver" | head -n 20 || true'
    echo
    echo "This report describes the currently installed system graphics stack only."
    echo "It does not prove that the separately built Mesa Turnip library was loaded."
} | tee "$OUTPUT_FILE"

printf '\nSaved read-only inventory to %s\n' "$OUTPUT_FILE"
