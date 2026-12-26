# FluidDesk M3.4

Movement events now queue a single update using the latest frame coordinates. The timer remains a fallback. M3.4 starts with 85% app colour and 15% wallpaper, independent of older window opacity settings. Existing menu preferences are retained. First launch shows a confirmation after the initial scan.

FluidDesk is a portable Windows 11 x64 tray app. It blends each compatible window with the desktop wallpaper. When File Explorer covers a browser, you should see the file list and the wallpaper. The browser text should stay hidden under Explorer. The exposed part of the browser stays usable.

## Start

1. If an older FluidDesk is running, open its blue tray icon and choose **Exit and restore**. Replace the executable at the old path if you use **Start with Windows**. If you plan to change the path, turn off startup in the old version first.
2. Double-click **FluidDesk.exe** from the extracted ZIP or the standalone download. Run it as your normal user. There is no console or countdown.
3. In the tray menu, keep **Wallpaper only behind apps** checked and **Active window only** unchecked to cover all supported apps. These are the M3.4 defaults. Press **Ctrl+Alt+M** to open the menu if the shortcut is available.

### Check the effect

Place Downloads over a browser with text on the page. The entire Downloads frame should have a wallpaper tint, including the part where it covers the browser and the part where it covers desktop icons. Click the exposed area of the browser to bring it forward, then reverse the order. The wallpaper should stay aligned with the desktop. No app should be closed, repositioned or minimized by FluidDesk.

If you want only the selected app to have the effect, check **Active window only**. If an app seems unaffected, check **Enabled apps** for saved exclusions and try **Window opacity → 70%**. Select **Pause and restore** to compare the original appearance.

## Controls

| Tray item | Effect |
|---|---|
| Pause and restore / Resume | Remove the effects or turn them back on. Ctrl+Alt+F also works if available. |
| Wallpaper only behind apps | Enabled by default. Mix the whole visible window with the desktop picture. Turn this off to use the older see-through mode, which may reveal text behind the window. |
| Active window only | Off by default. Turn on to follow the focused app. Menus have their own setting. |
| Keep overlapping windows readable | In the older see-through mode, raise opacity to at least 92% over other applications. |
| Window opacity | 70%, 80%, 85% (default), 90% or 95%. Higher values keep more of the app and less wallpaper. |
| Right-click menu opacity | 90% on fresh installs. Select 80%, 85%, 90%, 95% or Off. The submenu shows the last detected popup status. |
| Enabled apps | Check a running app to include it. Exclusions apply to all windows and supported popups with that executable name. |
| Start with Windows | Enable or disable automatic sign-in startup for your account. |
| Exit and restore | Remove the effects and close the tray app. |

## How it works

In wallpaper mode, FluidDesk leaves an ordinary app opaque. It places a non-activating, click-through layer immediately above that window. At 70% window opacity the result is approximately 70% app and 30% desktop picture. The app covers the windows underneath in the usual way. FluidDesk never samples another app's pixels. The effect includes text, icons and toolbars. This is a simulated glass effect, without a live background blur.

FluidDesk draws the Windows desktop background into memory once and copies a screen-aligned crop per visible window. It uses the full visible frame even when no other window overlaps. Changes in focus refresh stacking order. Movement and resizing update the crop. The app skips windows completely hidden by one other supported app and reuses unchanged images. If it cannot create the wallpaper layer, it leaves the ordinary window at its original opacity.

Preferences are stored under HKCU\Software\FluidDesk. The optional startup toggle stores the executable path in the current user's Run key. Turn off startup before uninstalling and use **Exit and restore**. If an older see-through session was forcibly stopped, reopen FluidDesk and use **Exit and restore**.

## Compatibility and testing

- Designed for standard desktop picture wallpapers, ordinary opaque app windows, maximized windows, many frameless windows and standard dialogs. A browser's tabs share a single window.
- Some system windows, protected apps, full-screen games and custom transparent surfaces may be skipped. An app's own transparency or acrylic can still affect its appearance. Animated wallpaper players may differ from the Windows picture. Rectangular frame bounds can leave small differences at rounded corners.
- Separate standard and some WinUI popup windows have independent opacity. In-app menus share the parent surface. Check both **Show more options** in Explorer and a browser context menu. A positive status means Windows accepted the change in the detected popup.
- The included executable is an unsigned x64 preview. Simulations covered a 1920×1200 desktop, browser and Explorer stacking, 500 focus and position changes, menu settings, minimized and maximized windows, failure handling and cleanup. Real Windows 11 appearance, mouse behavior and frame pacing are still unverified.

## Publish from GitHub

Put the extracted contents at the repository root on **main**. Include **.github/workflows/release.yml** and **FluidDesk.c** and **WallpaperMask.h**. Uploading the ZIP alone does not start a workflow. With GitHub Actions enabled and release write access, the workflow compiles from source on a Windows runner and attaches **FluidDesk.exe** and **SHA256SUMS.txt** to a release. Subsequent changes to FluidDesk.c on main trigger a new build. The workflow also supports manual runs from Actions on main.

Substitute your account and repository in the latest release link below.

    https://github.com/OWNER/REPO/releases/latest/download/FluidDesk.exe

The bundled executable is a cross-compiled preview. Releases are independent MSVC builds. For future versions use the latest release asset. Rebuild the repository copy if you distribute a new source ZIP.

## Build locally

Run the following in a Visual Studio x64 Native Tools command prompt with the Windows SDK installed.

    cl /nologo /std:c11 /O2 /MT /W4 /Fe:FluidDesk.exe FluidDesk.c user32.lib shell32.lib advapi32.lib dwmapi.lib gdi32.lib /link /SUBSYSTEM:WINDOWS

The archived C# prototype in experiments/M2.4 is separate from the tray app.
