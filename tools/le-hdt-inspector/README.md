# LE HDT Manager v0.3.0

Rust-native Android LE HDT capability inspector and peer-to-peer capability exchange utility.

## What it does

- Queries Android API 37+ `BluetoothAdapter.isLeHighDataThroughputPhySupported()` and maps the documented status values without treating unknown errors as unsupported.
- Uses the Rust capability model to represent HDT PHY, HDT Packet Format 0, EKS, TAK and CIS parameter-update (IPU) flags.
- Exchanges a versioned, bounded capability record between two phones over a custom GATT service using normal Bluetooth LE discovery, connection, read and write.
- Computes the mutual feature intersection in Rust. Unknown local capabilities remain unknown; a peer claiming support cannot make an unverified local feature supported.
- Shows current TX/RX PHY callbacks as passive status only.
- Uses Rust + egui + Android NativeActivity for the application UI. A small Java class contains Android's asynchronous BLE callback subclasses only.

## Two-device capability exchange

1. Install the same APK on two Android devices.
2. On the first device, grant Bluetooth Scan, Connect and Advertise permissions, then choose **Start as Peripheral**.
3. On the second device, grant the same permissions, then choose **Start as Central**.
4. The Central scans for the app's standard LE service UUID, connects, reads the Peripheral's capability record, then writes its own record.
5. Both sides display the Rust-computed mutual capability states.

Use two phones for the actual peer exchange. This GATT record is application metadata, not a Bluetooth SIG controller capability negotiation. It is not authenticated by this demo and must not be used for security or trust decisions.

## Feature and activation boundary

Android API 37 currently supplies an authoritative local HDT PHY support result. The other local flags—Packet Format 0, EKS, TAK and CIS/IPU—remain Unknown until an Android/platform interface supplies authoritative controller or host capability data. A peer's claim alone never upgrades an Unknown local result.

This milestone only discovers and exchanges capabilities. It does **not** issue an HDT PHY preference, switch the active PHY, perform HDT Link Layer configuration, negotiate EKS keys, establish TAK authentication, create CIS streams or run IPU procedures. Those are separate controller/host platform integrations. The 7.5 Mbps HDT mode is not enabled by application software on a controller that reports HDT unsupported.

## Android permissions and build

The app targets Android API 37. It requests Bluetooth Connect when checking the local controller, then requests Scan (with `neverForLocation`) and Advertise only when the user starts Central/Peripheral mode. It does not request location permission.

GitHub Actions builds and debug-signs the ARM64 APK; no Termux setup or release keystore is required. Download the `le-hdt-manager-arm64-apk` artifact from a successful **LE HDT Manager Android Build** workflow.

## Target device

The Nothing Phone (3a), model A059, runs Android 17 / API 37. Its local Android controller result remains the source of truth. If the query reports HDT unsupported, the Rust record advertises known-unsupported HDT and this build keeps the peer exchange on standard LE.
