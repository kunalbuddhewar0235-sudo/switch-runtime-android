# LE HDT Manager in this repository

This is a standalone Rust-native Android utility for checking the local Bluetooth controller's Bluetooth LE High Data Throughput capability.

## No Termux required

The GitHub Actions workflow `.github/workflows/le-hdt-inspector-android.yml` assembles the source archive, runs Rust unit tests, builds an ARM64 Android debug APK, verifies its APK signature, and uploads it as the artifact `le-hdt-manager-arm64-apk`.

After the workflow succeeds:
1. Open the repository's **Actions** tab.
2. Open **LE HDT Manager Android Build** and select the successful run.
3. Download the **le-hdt-manager-arm64-apk** artifact.
4. Extract the ZIP on the phone and install `le-hdt-manager-arm64.apk`.
5. Launch **LE HDT Manager** and tap **Refresh controller capability**.

The APK is debug-signed for testing, not Play Store distribution. Android may ask you to allow installation from the browser or file manager you used to download it.

## Scope of this first build

The app performs a read-only capability check using Android's public API. It does not request Bluetooth scanning or connection permissions, and it does not scan, pair, connect, transfer files, alter controller firmware, or unlock unsupported radio features. A supported result only establishes local controller capability; a second HDT-capable peer is still required for an actual HDT link.
