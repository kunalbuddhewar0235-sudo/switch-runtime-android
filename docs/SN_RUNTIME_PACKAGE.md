# SN Runtime Package Format (v1)

SN is one Android application with separately versioned runtime bundles stored in app-private storage. The app owns installation, validation, selection, updates, rollback, and launch orchestration. A runtime bundle is not a second emulator application.

## User flow

1. Install the SN APK.
2. Open Runtime Manager and import an SN runtime ZIP through Android's document picker.
3. SN validates the manifest, ARM64 ABI, safe archive paths, required files, and SHA-256 digests.
4. Select a compatible installed runtime for a game profile.
5. Add a legally obtained game dump and required user-provided firmware/keys.
6. Launch only when the runtime advertises the required capabilities and the corresponding execution/graphics gates are enabled.

## Archive layout

```
sn-runtime-example.zip
├── manifest.json
├── cpu/
│   └── libsn_cpu.so
├── horizon/
│   └── libsn_horizon.so
├── graphics/
│   └── libsn_graphics.so
└── assets/
    └── ...
```

## Manifest schema v1

```json
{
  "schemaVersion": 1,
  "id": "sn-runtime",
  "name": "SN Runtime",
  "version": "0.1.0",
  "abi": "arm64-v8a",
  "apiVersion": 1,
  "files": [
    {
      "path": "cpu/libsn_cpu.so",
      "sha256": "<64 lowercase hexadecimal characters>"
    }
  ],
  "capabilities": ["runtime-import"]
}
```

Every file listed in `files` must exist in the archive and match its SHA-256 digest. Paths must be relative and may not traverse outside the package root. The importer imposes compressed and expanded size limits. The digest protects against accidental corruption; it is not a publisher signature or proof of trusted origin.

## Security and activation boundary

- Import to a temporary directory; publish only after all validation passes.
- Keep bundles in app-private storage. Do not request broad storage access.
- Never load native libraries merely because a package was imported.
- Future activation must verify package provenance, ABI, API compatibility, dependency versions, and native entry points before `System.load`/JNI loading.
- Use an explicit active-runtime pointer and preserve the previous working version for rollback.
- Firmware, keys, and game content are user supplied and are not bundled or downloaded by SN.

## Current implementation boundary

The first Runtime Manager increment implements ZIP import, path traversal protection, manifest validation, ARM64 ABI validation, artifact existence checks, SHA-256 verification, and app-private installation. It does not execute or activate the libraries. SN still lacks a game-capable CPU context boundary, Horizon service layer, NVN/Maxwell translation, and Vulkan renderer. The Play action must remain disabled until those components pass device tests.
