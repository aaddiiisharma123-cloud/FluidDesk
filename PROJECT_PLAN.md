# FluidDesk 1.0.0 release checks

The initial feature set is packaged. This is a release candidate until Windows testing passes.

## Completed locally

- Cross-built x64 GUI application, settings panel, tray icon, saved app rules, startup, optional update launcher and release workflow.
- Simulated window tests for full frames, focus, move, popup handling, failure cleanup and restoration.
- Colour math tests across the full range of contrast and saturation controls.

## Verify on Windows 11 before distribution

1. Exit the old version. Launch the preview. Check first launch, tray icon, panel, Escape and both shortcuts.
2. Overlap Explorer with a browser and VS Code. Switch focus, resize, snap, maximize and minimize. Check that rear text stays hidden.
3. Adjust each bar. Test app exclusions, menu opacity, pause, exit and saved values after relaunch.
4. Check rapid movement at native display refresh and on mixed-DPI monitors. Record any lag. No measured frame rate is claimed.
5. Verify sign-in startup and disable it for the uninstall test. Test the optional launcher offline, on a checksum failure and with a newer trusted release in a separate folder.
6. Publish v1.0.0 only after review. Verify the GitHub Windows build and its published assets.
