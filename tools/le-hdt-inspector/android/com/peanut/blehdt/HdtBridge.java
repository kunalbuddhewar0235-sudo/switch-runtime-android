package com.peanut.blehdt;

import android.Manifest;
import android.app.Activity;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattServer;
import android.bluetooth.BluetoothGattServerCallback;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.BluetoothStatusCodes;
import android.bluetooth.le.AdvertiseCallback;
import android.bluetooth.le.AdvertiseData;
import android.bluetooth.le.AdvertiseSettings;
import android.bluetooth.le.BluetoothLeAdvertiser;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanFilter;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanSettings;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.ParcelUuid;

import java.util.Collections;
import java.util.UUID;

/**
 * Android framework callback shim. No application UI is implemented here;
 * all UI and capability decisions remain in Rust.
 */
public final class HdtBridge {
    private static final UUID SERVICE_UUID =
            UUID.fromString("cdb4ef01-2eaa-4b0e-b1d9-7e8cd2d9b3c1");
    private static final UUID CAPABILITY_UUID =
            UUID.fromString("cdb4ef02-2eaa-4b0e-b1d9-7e8cd2d9b3c1");
    private static final int REQUEST_CODE = 0x4844;
    private static final int WIRE_SIZE = 12;
    private static final int FLAG_HDT_PHY = 1 << 0;

    private static volatile Activity activity;
    private static volatile byte[] localCapabilities = new byte[WIRE_SIZE];
    private static volatile byte[] remoteCapabilities;
    private static volatile String status = "Idle";
    private static volatile String phyStatus = "Not requested";

    private static BluetoothManager manager;
    private static BluetoothAdapter adapter;
    private static BluetoothGattServer gattServer;
    private static BluetoothGatt clientGatt;
    private static BluetoothGattCharacteristic capabilityCharacteristic;
    private static BluetoothLeAdvertiser advertiser;
    private static BluetoothLeScanner scanner;
    private static AdvertiseCallback advertiseCallback;
    private static ScanCallback scanCallback;
    private static boolean connecting;

    private HdtBridge() {}

    public static synchronized String startPeripheral(Activity host, byte[] local) {
        stop();
        activity = host;
        if (!validRecord(local)) return setStatus("Local capability record is invalid");
        localCapabilities = local.clone();
        if (!ensurePermissions(host)) return status;

        if (!initializeAdapter(host)) return status;
        if (!adapter.isEnabled()) return setStatus("Bluetooth is disabled");
        advertiser = adapter.getBluetoothLeAdvertiser();
        if (advertiser == null) return setStatus("BLE advertising is unavailable on this adapter");

        gattServer = manager.openGattServer(host, serverCallback);
        if (gattServer == null) return setStatus("Could not open the local GATT server");

        BluetoothGattService service =
                new BluetoothGattService(SERVICE_UUID, BluetoothGattService.SERVICE_TYPE_PRIMARY);
        capabilityCharacteristic = new BluetoothGattCharacteristic(
                CAPABILITY_UUID,
                BluetoothGattCharacteristic.PROPERTY_READ | BluetoothGattCharacteristic.PROPERTY_WRITE,
                BluetoothGattCharacteristic.PERMISSION_READ | BluetoothGattCharacteristic.PERMISSION_WRITE);
        capabilityCharacteristic.setValue(localCapabilities.clone());
        service.addCharacteristic(capabilityCharacteristic);

        if (!gattServer.addService(service)) {
            gattServer.close();
            gattServer = null;
            return setStatus("Could not register the peer capability GATT service");
        }
        return setStatus("Peripheral starting: advertising the standard LE GATT service");
    }

    public static synchronized String startCentral(Activity host, byte[] local) {
        stop();
        activity = host;
        if (!validRecord(local)) return setStatus("Local capability record is invalid");
        localCapabilities = local.clone();
        if (!ensurePermissions(host)) return status;

        if (!initializeAdapter(host)) return status;
        if (!adapter.isEnabled()) return setStatus("Bluetooth is disabled");
        scanner = adapter.getBluetoothLeScanner();
        if (scanner == null) return setStatus("BLE scanning is unavailable on this adapter");

        ScanFilter filter = new ScanFilter.Builder()
                .setServiceUuid(new ParcelUuid(SERVICE_UUID))
                .build();
        ScanSettings settings = new ScanSettings.Builder()
                .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY)
                .build();
        scanCallback = new ScanCallback() {
            @Override
            public void onScanResult(int callbackType, ScanResult result) {
                connectToPeripheral(result.getDevice());
            }

            @Override
            public void onScanFailed(int errorCode) {
                setStatus("BLE scan failed (code " + errorCode + ")");
            }
        };

        try {
            scanner.startScan(Collections.singletonList(filter), settings, scanCallback);
            return setStatus("Central scanning for the LE HDT Manager GATT service");
        } catch (SecurityException error) {
            return setStatus("Bluetooth scan permission is not granted");
        }
    }

    public static synchronized String getStatus() {
        return status;
    }

    public static synchronized String getPhyStatus() {
        return phyStatus;
    }

    public static synchronized byte[] getRemoteCapabilities() {
        return remoteCapabilities == null ? null : remoteCapabilities.clone();
    }

    public static synchronized void stop() {
        try {
            if (scanner != null && scanCallback != null) scanner.stopScan(scanCallback);
        } catch (Exception ignored) {}
        try {
            if (advertiser != null && advertiseCallback != null) advertiser.stopAdvertising(advertiseCallback);
        } catch (Exception ignored) {}
        try {
            if (clientGatt != null) {
                clientGatt.disconnect();
                clientGatt.close();
            }
        } catch (Exception ignored) {}
        try {
            if (gattServer != null) gattServer.close();
        } catch (Exception ignored) {}

        scanner = null;
        scanCallback = null;
        advertiser = null;
        advertiseCallback = null;
        clientGatt = null;
        gattServer = null;
        capabilityCharacteristic = null;
        remoteCapabilities = null;
        connecting = false;
        phyStatus = "Not requested";
        status = "Stopped";
    }

    private static synchronized String setStatus(String value) {
        status = value;
        return value;
    }

    private static boolean initializeAdapter(Activity host) {
        manager = (BluetoothManager) host.getSystemService(Activity.BLUETOOTH_SERVICE);
        if (manager == null) {
            setStatus("Android Bluetooth service is unavailable");
            return false;
        }
        adapter = manager.getAdapter();
        if (adapter == null) {
            setStatus("Bluetooth adapter is unavailable");
            return false;
        }
        return true;
    }

    private static boolean ensurePermissions(Activity host) {
        String[] required = new String[] {
                Manifest.permission.BLUETOOTH_SCAN,
                Manifest.permission.BLUETOOTH_CONNECT,
                Manifest.permission.BLUETOOTH_ADVERTISE
        };
        java.util.ArrayList<String> missing = new java.util.ArrayList<>();
        for (String permission : required) {
            if (host.checkSelfPermission(permission) != PackageManager.PERMISSION_GRANTED) {
                missing.add(permission);
            }
        }
        if (missing.isEmpty()) return true;

        host.requestPermissions(missing.toArray(new String[0]), REQUEST_CODE);
        setStatus("Grant Bluetooth scan, connect and advertise permissions, then press Start again");
        return false;
    }

    private static boolean validRecord(byte[] bytes) {
        if (bytes == null || bytes.length != WIRE_SIZE) return false;
        if (bytes[0] != 'P' || bytes[1] != 'H' || bytes[2] != 'C' || bytes[3] != '1') return false;
        if (bytes[4] != 1 || (bytes[5] & 0xff) != WIRE_SIZE) return false;
        int known = (bytes[6] & 0xff) | ((bytes[7] & 0xff) << 8);
        int supported = (bytes[8] & 0xff) | ((bytes[9] & 0xff) << 8);
        if ((known & ~0x001f) != 0 || (supported & ~0x001f) != 0) return false;
        if ((supported & ~known) != 0) return false;
        return bytes[10] == 0 && bytes[11] == 0;
    }

    private static boolean mutuallySupportsHdt(byte[] peer) {
        if (!validRecord(peer) || !validRecord(localCapabilities)) return false;
        int localKnown = (localCapabilities[6] & 0xff) | ((localCapabilities[7] & 0xff) << 8);
        int localSupported = (localCapabilities[8] & 0xff) | ((localCapabilities[9] & 0xff) << 8);
        int peerKnown = (peer[6] & 0xff) | ((peer[7] & 0xff) << 8);
        int peerSupported = (peer[8] & 0xff) | ((peer[9] & 0xff) << 8);
        return (localKnown & peerKnown & FLAG_HDT_PHY) != 0
                && (localSupported & peerSupported & FLAG_HDT_PHY) != 0;
    }

    private static void requestHdtIfMutual(BluetoothGatt gatt, BluetoothDevice peer) {
        if (Build.VERSION.SDK_INT < 37 || !mutuallySupportsHdt(remoteCapabilities)) {
            setStatus("Capabilities exchanged; HDT is not mutually confirmed, keeping standard LE");
            return;
        }
        try {
            gatt.setPreferredPhy(
                    BluetoothDevice.PHY_LE_HDT_MASK,
                    BluetoothDevice.PHY_LE_HDT_MASK,
                    BluetoothDevice.PHY_OPTION_NO_PREFERRED);
            setStatus("Mutual HDT support confirmed; HDT PHY preference requested (awaiting callback)");
        } catch (SecurityException error) {
            setStatus("Capability exchange succeeded, but Bluetooth connect permission is unavailable");
        }
    }

    private static void requestHdtIfMutual(BluetoothGattServer server, BluetoothDevice peer) {
        if (Build.VERSION.SDK_INT < 37 || !mutuallySupportsHdt(remoteCapabilities)) {
            setStatus("Capabilities exchanged; HDT is not mutually confirmed, keeping standard LE");
            return;
        }
        try {
            server.setPreferredPhy(
                    peer,
                    BluetoothDevice.PHY_LE_HDT_MASK,
                    BluetoothDevice.PHY_LE_HDT_MASK,
                    BluetoothDevice.PHY_OPTION_NO_PREFERRED);
            setStatus("Mutual HDT support confirmed; HDT PHY preference requested (awaiting callback)");
        } catch (SecurityException error) {
            setStatus("Capability exchange succeeded, but Bluetooth connect permission is unavailable");
        }
    }

    private static synchronized void connectToPeripheral(BluetoothDevice device) {
        if (connecting || clientGatt != null || device == null) return;
        connecting = true;
        try {
            if (scanner != null && scanCallback != null) scanner.stopScan(scanCallback);
            setStatus("Found peer; connecting over standard LE");
            clientGatt = device.connectGatt(activity, false, clientCallback, BluetoothDevice.TRANSPORT_LE);
            if (clientGatt == null) {
                connecting = false;
                setStatus("Could not create the GATT client connection");
            }
        } catch (SecurityException error) {
            connecting = false;
            setStatus("Bluetooth connect permission is not granted");
        }
    }

    private static final BluetoothGattServerCallback serverCallback = new BluetoothGattServerCallback() {
        @Override
        public void onServiceAdded(int statusCode, BluetoothGattService service) {
            if (statusCode != BluetoothGatt.GATT_SUCCESS) {
                setStatus("GATT service registration failed (code " + statusCode + ")");
                return;
            }
            Activity host = activity;
            if (host == null || advertiser == null) return;

            AdvertiseSettings settings = new AdvertiseSettings.Builder()
                    .setAdvertiseMode(AdvertiseSettings.ADVERTISE_MODE_LOW_LATENCY)
                    .setConnectable(true)
                    .setTimeout(0)
                    .setTxPowerLevel(AdvertiseSettings.ADVERTISE_TX_POWER_MEDIUM)
                    .build();
            AdvertiseData data = new AdvertiseData.Builder()
                    .addServiceUuid(new ParcelUuid(SERVICE_UUID))
                    .setIncludeDeviceName(false)
                    .build();
            advertiseCallback = new AdvertiseCallback() {
                @Override
                public void onStartSuccess(AdvertiseSettings settingsInEffect) {
                    setStatus("Peripheral advertising; waiting for a central peer on standard LE");
                }

                @Override
                public void onStartFailure(int errorCode) {
                    setStatus("BLE advertising failed (code " + errorCode + ")");
                }
            };
            try {
                advertiser.startAdvertising(settings, data, advertiseCallback);
            } catch (SecurityException error) {
                setStatus("Bluetooth advertise permission is not granted");
            }
        }

        @Override
        public void onConnectionStateChange(BluetoothDevice device, int statusCode, int newState) {
            if (newState == BluetoothProfile.STATE_CONNECTED && statusCode == BluetoothGatt.GATT_SUCCESS) {
                setStatus("Peer connected; waiting for its capability record");
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                setStatus("Peer disconnected");
                remoteCapabilities = null;
                phyStatus = "Disconnected";
            }
        }

        @Override
        public void onCharacteristicReadRequest(
                BluetoothDevice device, int requestId, int offset, BluetoothGattCharacteristic characteristic) {
            if (!CAPABILITY_UUID.equals(characteristic.getUuid())) return;
            byte[] value = localCapabilities.clone();
            if (offset < 0 || offset > value.length) {
                gattServer.sendResponse(device, requestId, BluetoothGatt.GATT_INVALID_OFFSET, offset, null);
                return;
            }
            byte[] slice = java.util.Arrays.copyOfRange(value, offset, value.length);
            gattServer.sendResponse(device, requestId, BluetoothGatt.GATT_SUCCESS, offset, slice);
        }

        @Override
        public void onCharacteristicWriteRequest(
                BluetoothDevice device, int requestId, BluetoothGattCharacteristic characteristic,
                boolean preparedWrite, boolean responseNeeded, int offset, byte[] value) {
            int response = BluetoothGatt.GATT_SUCCESS;
            if (!CAPABILITY_UUID.equals(characteristic.getUuid()) || preparedWrite || offset != 0
                    || !validRecord(value)) {
                response = BluetoothGatt.GATT_INVALID_ATTRIBUTE_LENGTH;
            } else {
                remoteCapabilities = value.clone();
                setStatus("Peer capability record received; mutual feature set computed in Rust");
            }
            if (responseNeeded) gattServer.sendResponse(device, requestId, response, 0, null);
            if (response == BluetoothGatt.GATT_SUCCESS) requestHdtIfMutual(gattServer, device);
        }

        @Override
        public void onPhyUpdate(BluetoothDevice device, int txPhy, int rxPhy, int statusCode) {
            phyStatus = formatPhy(statusCode, txPhy, rxPhy);
            setStatus("Peripheral PHY callback: " + phyStatus);
        }
    };

    private static final BluetoothGattCallback clientCallback = new BluetoothGattCallback() {
        @Override
        public void onConnectionStateChange(BluetoothGatt gatt, int statusCode, int newState) {
            if (statusCode != BluetoothGatt.GATT_SUCCESS) {
                setStatus("GATT connection failed (code " + statusCode + ")");
                return;
            }
            if (newState == BluetoothProfile.STATE_CONNECTED) {
                setStatus("Connected over standard LE; discovering peer capability service");
                gatt.discoverServices();
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                setStatus("Peer disconnected");
                remoteCapabilities = null;
                phyStatus = "Disconnected";
                connecting = false;
            }
        }

        @Override
        public void onServicesDiscovered(BluetoothGatt gatt, int statusCode) {
            if (statusCode != BluetoothGatt.GATT_SUCCESS) {
                setStatus("GATT service discovery failed (code " + statusCode + ")");
                return;
            }
            BluetoothGattService service = gatt.getService(SERVICE_UUID);
            BluetoothGattCharacteristic characteristic =
                    service == null ? null : service.getCharacteristic(CAPABILITY_UUID);
            if (characteristic == null) {
                setStatus("Peer does not expose the LE HDT Manager capability service");
                return;
            }
            if (!gatt.readCharacteristic(characteristic)) {
                setStatus("Could not read the peer capability characteristic");
            }
        }

        @Override
        public void onCharacteristicRead(
                BluetoothGatt gatt, BluetoothGattCharacteristic characteristic, int statusCode) {
            handleCapabilityRead(gatt, characteristic, characteristic.getValue(), statusCode);
        }

        @Override
        public void onCharacteristicRead(
                BluetoothGatt gatt, BluetoothGattCharacteristic characteristic, byte[] value, int statusCode) {
            handleCapabilityRead(gatt, characteristic, value, statusCode);
        }

        private void handleCapabilityRead(
                BluetoothGatt gatt, BluetoothGattCharacteristic characteristic, byte[] value, int statusCode) {
            if (!CAPABILITY_UUID.equals(characteristic.getUuid()) || statusCode != BluetoothGatt.GATT_SUCCESS
                    || !validRecord(value)) {
                setStatus("Peer capability read failed or returned an invalid record");
                return;
            }
            remoteCapabilities = value.clone();
            setStatus("Peer capabilities read; sending local capability record");
            writeLocalCapabilities(gatt, characteristic);
        }

        private void writeLocalCapabilities(
                BluetoothGatt gatt, BluetoothGattCharacteristic characteristic) {
            if (Build.VERSION.SDK_INT >= 33) {
                int result = gatt.writeCharacteristic(
                        characteristic, localCapabilities.clone(), BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
                if (result != BluetoothStatusCodes.SUCCESS) {
                    setStatus("Could not write local capabilities (code " + result + ")");
                }
            } else {
                characteristic.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
                characteristic.setValue(localCapabilities.clone());
                if (!gatt.writeCharacteristic(characteristic)) {
                    setStatus("Could not write local capability record");
                }
            }
        }

        @Override
        public void onCharacteristicWrite(
                BluetoothGatt gatt, BluetoothGattCharacteristic characteristic, int statusCode) {
            if (!CAPABILITY_UUID.equals(characteristic.getUuid())) return;
            if (statusCode != BluetoothGatt.GATT_SUCCESS) {
                setStatus("Peer capability write failed (code " + statusCode + ")");
                return;
            }
            setStatus("Bidirectional capability exchange complete; Rust computes the intersection");
            requestHdtIfMutual(gatt, gatt.getDevice());
        }

        @Override
        public void onPhyUpdate(BluetoothGatt gatt, int txPhy, int rxPhy, int statusCode) {
            phyStatus = formatPhy(statusCode, txPhy, rxPhy);
            setStatus("Central PHY callback: " + phyStatus);
        }
    };

    private static String formatPhy(int statusCode, int txPhy, int rxPhy) {
        if (statusCode != BluetoothGatt.GATT_SUCCESS) return "Update failed (GATT status " + statusCode + ")";
        return "TX " + phyName(txPhy) + " / RX " + phyName(rxPhy);
    }

    private static String phyName(int phy) {
        if (phy == BluetoothDevice.PHY_LE_HDT) return "HDT";
        if (phy == BluetoothDevice.PHY_LE_2M) return "LE 2M";
        if (phy == BluetoothDevice.PHY_LE_CODED) return "LE Coded";
        if (phy == BluetoothDevice.PHY_LE_1M) return "LE 1M";
        return "Unknown (" + phy + ")";
    }
}
