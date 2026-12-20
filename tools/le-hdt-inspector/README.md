# LE HDT Manager v0.2.0

A Rust-native Android application for the Nothing Phone (3a) that queries Android's Bluetooth stack for the local controller's Bluetooth LE High Data Throughput (HDT) PHY capability.

## What this build does

- Reads device model, hardware identifier, Android release and API level.
- On API 37+, calls `BluetoothAdapter.isLeHighDataThroughputPhySupported()` through JNI at runtime.
- Builds against the published Android API 36 SDK, while retaining the API 37 runtime capability check.
- Distinguishes supported, unsupported, not configured, Bluetooth disabled, API too old, adapter unavailable and unknown status results.
- Displays LE 2M PHY, LE Coded PHY and Extended Advertising capability context where available.
- Uses Rust + egui + Android NativeActivity. No Kotlin or Java application UI.
- Makes read-only capability queries. It does not scan, pair, connect, change the active PHY, transfer files, flash firmware or alter regulatory settings.

## No-Termux route

The repository workflow builds the ARM64 APK remotely using GitHub Actions. Open **Actions → LE HDT Manager Android Build → successful run → Artifacts**, download `le-hdt-manager-arm64-apk`, extract it and install the APK on the phone.

## Target device

- Nothing Phone (3a), model A059
- Snapdragon 7s Gen 3
- Android 17 / API 37
- ARM64

The public SoC product brief documents Bluetooth 5.4 but does not explicitly confirm HDT. The phone's Android controller-capability API is the source of truth.

## First milestone

Only after the local API reports `FEATURE_SUPPORTED` should peer discovery, GATT connection and PHY preference negotiation be added. A PHY preference request is not proof of a successful HDT link; the active PHY must be verified from the callback.
