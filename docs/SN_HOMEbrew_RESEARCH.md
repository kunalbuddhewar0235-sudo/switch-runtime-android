# SN Homebrew Systems Research and Android Adaptation

## Research scope

Reviewed the upstream uLaunch, Atmosphère, Ultrahand Overlay, nx-ovlloader, Hekate and sys-clk project descriptions and documentation on 2 December 2026. These projects target Nintendo Switch hardware and Horizon OS. Their architecture and interaction patterns are references only; Switch-specific privileged APIs, sysmodules, boot stages and services are not portable to Android.

## Findings

- **uLaunch** is a replacement HOME menu with a custom grid, movable entries, nested folders, theme support and direct homebrew launch concepts. Adopt the library grid/folder model, cover art, clear focus states and user-configurable organization. Do not copy its source or imply its applet launch mechanisms work on Android.
- **Atmosphère** is modular: Fusée handles early loading, Exosphère the secure monitor, Thermosphère emuNAND-related functionality and Stratosphère system modules. Adopt strict subsystem boundaries, versioned interfaces and capability-gated activation. Android cannot reproduce Switch boot-chain or TrustZone roles from an ordinary app.
- **Ultrahand/Tesla** separates an in-session overlay from the main HOME menu. Ultrahand adds touch gestures, tabbed overlay/package management, per-overlay controls and live progress. Adopt SN Quick Panel as an independent session overlay; keep it lightweight and avoid rebuilding the launcher when it opens.
- **nx-ovlloader** provides a separate overlay loader and serializes overlay loading. Adopt single-owner overlay lifecycle, bounded resource use and clean dismissal. Its NRO mapping and Horizon process relaunch are Switch-specific.
- **Hekate/Nyx** provides explicit boot entries and hardware diagnostics. Adopt clear device/runtime readiness and diagnostic screens, not bootloader controls.
- **sys-clk** separates a background system module from its per-title frontend/configuration. Adopt per-title profiles and telemetry-first tuning. Android app CPU/GPU clock control is not assumed or exposed; thermal and frame-time observations should guide conservative policy.

## SN design decisions

1. Launcher owns library metadata, folders, artwork, search and navigation.
2. Runtime Manager owns package import, integrity verification, compatibility metadata and rollback state.
3. Session owns only session UI, input preview, quick panel and future per-game runtime resources.
4. Quick Panel remains separate from launcher navigation and never claims guest pause/save-state support before guest execution exists.
5. Runtime bundles remain inert after import. Installed file hashes are rechecked before being listed as valid.
6. Artwork is decoded off the UI thread and downsampled to bounded dimensions.
7. Edge gestures begin inside the Android system-back gesture strip to reduce conflicts; physical-device validation is still required.
8. CPU, Horizon and graphics execution remain disabled until their complete safety and correctness gates pass.

## Sources

- uLaunch: https://github.com/XorTroll/uLaunch
- Atmosphère: https://github.com/Atmosphere-NX/Atmosphere
- Ultrahand Overlay: https://github.com/ppkantorski/Ultrahand-Overlay
- nx-ovlloader: https://github.com/ppkantorski/nx-ovlloader
- Hekate: https://github.com/CTCaer/hekate
- sys-clk: https://github.com/retronx-team/sys-clk
