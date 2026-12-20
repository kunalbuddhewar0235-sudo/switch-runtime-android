# LE HDT Manager

A Rust-native Android utility for local LE HDT capability discovery and peer-to-peer feature-capability exchange.

## Current milestone

- Android API 37+ local HDT status query.
- Rust capability model for HDT PHY, HDT Packet Format 0, EKS, TAK and CIS parameter-update (IPU).
- Strict 12-byte versioned GATT capability record; validates magic, version, length, reserved bits, known flags and supported-subset-of-known.
- A Central/Peripheral flow exchanges capability records over standard LE GATT.
- Rust computes the intersection of only mutually known and positively supported features.
- Unknown local features remain Unknown even when the peer advertises them.

## Two-device operation

Install the same debug APK on two phones. Start **Peripheral** on one and **Central** on the other. Grant the requested Bluetooth Scan, Connect and Advertise permissions on both. The Central finds the service, connects, reads the Peripheral record and writes its own record. Both sides then show mutual capability state.

## Activation boundary

This build exchanges application-level capability metadata only. It does not activate the HDT PHY, set a preferred PHY, perform Link Layer HDT configuration, activate EKS/TAK security procedures, establish a CIS or execute IPU. Those remain future platform-integration tasks. On the Nothing Phone (3a), a local result of HDT unsupported remains known-unsupported; software cannot add the missing radio PHY.

## Build

The `LE HDT Manager Android Build` workflow runs host Rust regression tests, compiles Rust for Android ARM64, builds the NativeActivity APK, compiles the thin Java callback shim into DEX, aligns and debug-signs the APK, verifies its signature and uploads `le-hdt-manager-arm64-apk`.
