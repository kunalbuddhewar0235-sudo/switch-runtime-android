# SN Landscape-Only UI

SN is locked to landscape at the Android activity level and in all in-app navigation transitions. Launcher, library, homebrew, runtime manager, diagnostics, settings and session preview share the same landscape orientation. Session preview still enables immersive system-bar hiding; ordinary launcher screens retain normal Android system bars.

Input settings explicitly communicate the landscape-only policy and retain the independent touch-controller default. There is no portrait rotation preference.

The landscape lock is a UI policy, not a guarantee of a specific aspect ratio. Layouts must continue to handle different landscape widths, split-screen constraints and display cutouts. Physical validation is still required on target hardware.
