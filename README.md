# FluidDesk 1.0.0

**Wallpaper glass for Windows 11 x64** · [Download the latest release](https://github.com/aaddiiisharma123-cloud/FluidDesk/releases/latest) · [Builds](https://github.com/aaddiiisharma123-cloud/FluidDesk/actions)

FluidDesk blends the desktop picture into compatible windows. When Downloads covers a browser, the file list picks up the wallpaper colours while the browser text stays hidden. You can still click the exposed part of the browser.

## Quick start

1. If another FluidDesk is running, press **Ctrl+Alt+M** and choose **Exit and restore**. Keep the same file path if startup is already enabled.
2. Save **FluidDesk.exe** in a permanent folder and double-click it. A first-run message and appearance panel should open. The portable app needs no console.
3. Left-click the blue **F** near the clock for appearance settings. Right-click for the menu. Closing the panel leaves the tray app running.

| Control | What changes |
|---|---|
| Window opacity | 70–95%. Start at 85% for text or choose 70% for more wallpaper. |
| Wallpaper contrast and saturation | 50–150%. Start at 110% and 115%. Reset returns both to neutral 100% and window opacity to 85%. |
| Wallpaper only behind apps | Enabled by default. Turning it off allows real see-through opacity and may expose other windows. |
| Active window only | Off by default. Enable to restrict wallpaper blending to the focused window. |
| Enabled apps | Uncheck a visible executable to exclude its windows and supported menus. |
| Right-click menu opacity | Independent control for supported popups. Menus drawn inside an app share its settings. |
| Ctrl+Alt+F | Pause and restore or resume, if the shortcut is available. |
| Ctrl+Alt+M | Open the tray menu, if the shortcut is available. |
| Start with Windows | Launch the portable executable at sign-in. |

## Updating

The standalone app operates offline. For manual updates, exit and replace it with the latest release. To opt into automatic updates at launch, save **UpdateAndRun.ps1** alongside **FluidDesk.exe** in a separate user-controlled folder. With the app closed, right-click the script and select **Run with PowerShell** if your local policy permits. Use this launcher each time you want a check. Normal sign-in startup launches the EXE directly.

The optional launcher checks this repository's latest GitHub release. It downloads a newer EXE, compares it with the release SHA-256 file, saves the previous executable as a .bak and launches the app. On network failure it uses the existing copy. Only use it if you trust this publisher. Both files come from the same release. The preview is unsigned. Keep the launcher outside your Git checkout to avoid updating tracked files.

## How it works

A click-through layer above each supported opaque window draws a screen-aligned crop of the Windows desktop picture. Colour adjustments run on the cached picture. Movement events are combined so the next update reads the latest position. FluidDesk does not capture app pixels. Window text and icons also receive the tint.

Designed for static wallpapers. Protected windows, custom transparent surfaces, some popups, full-screen games and animated wallpaper players may behave differently. Rectangular bounds can leave small corner differences. The panel uses a translucent background and fade. Full system animation replacement, live blur and guaranteed frame rates are outside this build.

## Remove

Disable **Start with Windows**, choose **Exit and restore**, then remove the files. Preferences remain under HKCU\Software\FluidDesk. Startup uses the current account's Run key.

## Build and publish

From a Visual Studio x64 Native Tools prompt with the Windows SDK installed, run

    rc.exe FluidDesk.rc
    cl.exe /nologo /std:c11 /W4 /O2 /MT FluidDesk.c FluidDesk.res user32.lib shell32.lib advapi32.lib dwmapi.lib gdi32.lib /link /SUBSYSTEM:WINDOWS

The workflow builds on main for changes to the native sources, icon, updater or workflow. It runs the colour test and publishes the EXE, checksum and optional launcher. Increment FLUID_VERSION in FluidDesk.c before each new release. Published tags are never overwritten. The bundled executable is a cross-built preview. The GitHub build uses MSVC and adds the Explorer file icon. The earlier C# experiments are archived separately.

See [release checks](PROJECT_PLAN.md) for test coverage and remaining Windows checks.
