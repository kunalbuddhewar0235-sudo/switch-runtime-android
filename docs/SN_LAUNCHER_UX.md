# SN Launcher and Settings UX

## Reference projects

- uLaunch: a homebrew-oriented HOME-menu replacement with a movable grid, folders, resizing and theming.
- Ultrahand Overlay: a hotkey/edge-invoked overlay with nested settings, touch gestures, configurable shortcuts and quick access.
- Homebrew Menu: controller and touch navigation, theme configuration and system status presentation.
- sys-clk: separates a persistent per-title profile manager from an in-session overlay.

## Android adaptation

SN adopts the interaction concepts, not Switch-specific implementation assumptions:
- Console-style horizontal game collection and a persistent bottom navigation rail.
- A global edge-swipe quick panel on non-session screens.
- A session edge drawer for session controls.
- A settings hub with user-reorderable sections.
- Persistent appearance, library sorting/density and session-default preferences.
- A strict distinction between preferences that work in the Android shell and settings that require a future guest runtime or renderer.

## Compatibility and licensing boundary

The referenced projects are separately licensed. This repository uses them as product-design and behavior references; it does not copy their source files or link their Switch-specific libraries. Any future source-code reuse requires a separate license and dependency review before integration.
