# FluidDesk | Windows 11 desktop customization

**Startup fix** · M3.3 failed to launch on the user machine. Corrected the portable callback address and added confirmation after startup. Windows retest pending.

**M3.4** · The 30 fps recording shows trailing wallpaper while dragging. Coalesce moves immediately, reuse eligibility and increase default app opacity to 85%. Test drag latency and colour on Windows. Actual FPS unmeasured.

**Current milestone** · M3.4 Windows x64 tray preview. The source is native Win32 C. Early C# prototypes remain under experiments/M2.4.

**Latest observation** · On Windows build 26300, browser text was visible through Downloads in M3.2. Desktop icons also showed through the browser. The required effect covers the whole selected window. It should show only the desktop wallpaper mixed with that app. Every other app must remain usable outside that rectangle. Enable it for all compatible windows by default.

**Implementation** · Keep ordinary apps opaque and blend a screen-aligned crop of the desktop picture over each. Handle focus, clipping, move, resize, minimize and supported popups. Wallpaper only behind apps is on by default. Active window only is an optional narrower scope. Live see-through opacity is opt-in.

**Next test** · Exit and restore in the older build. Launch M3.3, open Downloads over a browser with text, then click each exposed window in turn. Verify that no rear text, desktop icons or filenames show through the front app. Drag and resize, maximize, minimize, test a third app, then check right-click menus, pause and exit. Verify FPS and input on Windows before marking visual behavior as passed.

**M3.3 test record** · Simulations passed for the 1920×1200 example in both stacking orders, full window bounds, zero changes to ordinary app alpha in wallpaper mode, 500 focus and position changes, dragging, context menus, exclusions, failed drawing and cleanup. Windows visual verification is pending.

**Test record** · Windows build 26300. M1 opacity and restore passed. M2 upper bars showed Acrylic, file list opaque. M2.1 stayed grey. M2.2 lagged. M2.3 used a wallpaper layer. M2.4 showed actual windows behind Explorer. M3.1 passed simulated window tests for overlap, maximization, dialogs, native and XAML popup classes, exclusions and restore, plus Windows executable structure checks. M3.2 simulated overlap checks passed for the supplied Firefox and Downloads geometry, two separate covered regions, resize, minimize and fallback. Windows verification and full-content blur remain open.

## What we are building

Windows 11 par everyday desktop ko OriginOS-inspired fluid glass look dena hai. User normally File Explorer, Notepad aur VS Code khole aur supported effects unhi windows mein dikhein. Desktop use karne ke liye FluidDesk panel kholna zaroori na ho.

Own design, source and GitHub repository. Use Windows APIs and standard SDKs. Keep the old launcher separately as a prototype. Start the new project from scratch. A widget, launcher, mock desktop or screenshot alone cannot complete a milestone for existing windows.

## Visual acceptance test

Open two Explorer windows over a wallpaper with a bright and a dark area. Put a colorful window behind one of them. Move the front window across both areas.

- Final glass target: soft wallpaper colours visible across the content area, with rear applications and desktop icons hidden, including behind the file list. File names, toolbar icons, selection and cursor stay crisp. A transparent title bar alone is insufficient.
- Use subtle edges, consistent rounded corners where supported, readable contrast and restrained highlights. Check light and dark modes.
- Motion target: smooth opening, closing, minimize, restore and maximize. Test rapid reversals. No ghost images, stuck focus, extra clicks or input lag. Respect disabled system animations.
- Controls: per-app enable, opacity, tint and supported blur options, motion speed, global pause, restore and exit.
- Keep the first approved reference image in docs/reference/ when available. Record its filename here. Visual reference pending.

## Development order and pass criteria

| Stage | Deliverable | Pass before marking complete |
|---|---|---|
| M0 | Scope and baseline | Record earlier prototype, visual goal, constraints and next action. |
| M1 | Existing Explorer opacity and restore | Select one normal Explorer window. Change its entire opacity from 100% to 85% and back. The second Explorer window, desktop and taskbar stay normal. Test close, relaunch and restore. |
| M2 | Frosted glass feasibility | Test whether a supported integration can expose the backdrop behind the Explorer content area while preserving text. Compare before/after at the same location. Record full glass, partial, opacity only or unsupported. |
| M3 | App compatibility | Test Explorer, Notepad, VS Code and a browser separately. Match new windows to enabled app rules. Check tabs, dialogs, resize, maximize and restart. Track results below. |
| M4 | Background service for the signed-in user | Run as a normal user tray app. Add global pause, restore all and exit, saved per-app rules and optional start at sign-in. Verify after sign-out and restart. |
| M5 | Taskbar and desktop | Test native taskbar styling first. Target translucent floating appearance, live app icons, active indicators and hover feedback. Check Start, tray, clock, auto-hide, multiple monitors and full-screen apps. |
| M6 | Shell surfaces | Evaluate Start, search, quick settings, notifications, context menus and desktop icon hover individually. Record native support and limitations for each. Ask before replacing a system surface with a custom one. |
| M7 | Motion | Test existing window transitions separately from FluidDesk-owned animations. Record which actions support custom timing. Check snapping, task switching and reduced motion. |
| M8 | Settings and optional extras | Build settings for verified features. Add profiles, reset, light/dark themes, optional control center, clock, weather, battery and animated wallpaper after the desktop milestones. |
| M9 | Release | Compare idle CPU, RAM, GPU and interaction smoothness with effects off/on. Test restart, uninstall, DPI changes and recovery. Publish tested source, setup instructions, compatibility table and release package to the user's GitHub repo. |

## Technical decisions

- The tray controller uses the Windows SDK in C. Keep the earlier .NET 10 prototypes for comparison. Apply only compatible changes to ordinary windows.
- M1 is a reversible experiment. Whole-window alpha also fades text and icons. It does not prove background blur. Start with a single explicitly selected window. Skip already layered, elevated, protected, shell and full-screen windows for this experiment.
- Identify the selected window by handle, process and window class. Recheck identity before changes. Preserve existing styles, undo only FluidDesk changes and handle failed calls. Restore on normal exit. Test recovery after forced termination before enabling automatic rules.
- For M2, investigate DWM and supported application-specific options. Opaque app content can hide the backdrop. A successful API call or solid grey output is insufficient evidence. If blocked, document the exact Windows build and limitation. Discuss any change of approach before changing the goal.
- Monitor window events instead of continuously repainting the desktop. Avoid permanent shell changes during development. Keep settings and recovery accessible even when an effect fails.

## Compatibility log

| Surface | Whole opacity | Background blur with crisp text | Motion | Restore |
|---|---|---|---|---|
| File Explorer | Verified | M2 upper bars only, M2.4 live opacity verified | M2.2 lag reported | M1 and M2 confirmed |
| Right-click menus | M3.1 simulation passed, Windows check pending | Pending | Pending | Simulation only |
| Notepad | Pending | Pending | Pending | Pending |
| VS Code | Pending | Pending | Pending | Pending |
| Browser | M3.2 rear text leaked. M3.3 simulation passed | Pending | Pending | Simulation only |
| Windows taskbar | Pending | Pending | Pending | Pending |

## Working agreement for future sessions

1. Read this file before proposing changes. Resume the current milestone. Explain in Hinglish, 2–3 actions at a time. Supply complete changed files together or one ZIP.
2. After each test update the current milestone, last verified result, next action and affected compatibility cells. Record failures too. A build alone cannot verify visual behavior.
3. Commit this plan with the source at each milestone. Keep build folders, personal information and unreviewed screenshots out of Git. GitHub remote and publication status are unconfirmed.
4. For a new chat, attach the latest plan and source or share the accessible repository. Ask to resume from Current milestone.

### Test record template

Date / Windows build / app version / effect / expected / observed / restore result / next action / commit

## Microsoft references

- [Layered window opacity and restoration](https://learn.microsoft.com/en-us/windows/win32/winmsg/using-windows#using-layered-windows)
- [Windows 11 system backdrops](https://learn.microsoft.com/en-us/windows/apps/develop/ui/system-backdrops)

- [Acrylic fallback on inactive windows](https://learn.microsoft.com/en-us/windows/apps/design/style/acrylic#usability-and-adaptability)
- [SystemParametersInfoW and SPI_GETDESKWALLPAPER](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-systemparametersinfow)

- [Win32 popup menus](https://learn.microsoft.com/en-us/windows/win32/winauto/pop-up-menu)
- [WinEvent constants](https://learn.microsoft.com/en-us/windows/win32/winauto/event-constants)

- [Windows wallpaper drawing](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-paintdesktop)
- [Layer updates](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-updatelayeredwindow)
- [Constant alpha blending](https://learn.microsoft.com/en-us/windows/win32/api/wingdi/ns-wingdi-blendfunction)
- [Window position and stacking order](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowpos)
