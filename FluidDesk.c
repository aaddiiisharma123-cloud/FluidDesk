// FluidDesk - automatic live transparency for regular Windows 11 app windows.
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <shellapi.h>
#include <dwmapi.h>

#define SETTINGS L"Software\\FluidDesk"
#define RUN_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define MARKER L"FluidDesk.M3.AppliedAlpha"
#define HAD_LAYER 0x100u
#define TRAY_MSG (WM_APP + 11)
#define POPUP_MSG (WM_APP + 12)
#define MOVE_MSG (WM_APP + 14)
static BOOL movePosted;
#define FOCUS_MSG (WM_APP + 13)
#define MAX_WINDOWS 512
#define MAX_APPS 96
#define NAME_LEN 260
#define FLUID_VERSION "1.0.0"
#define WIDE2(x) L##x
#define WIDE(x) WIDE2(x)
#define PRODUCT_TITLE L"FluidDesk " WIDE(FLUID_VERSION)
enum { PAUSE = 1, PROTECT, STARTUP, QUIT, RESET_APPS, ISOLATE, ACTIVE_ONLY, PANEL, OPACITY = 100, MENU_LEVEL = 200, APP = 1000 };
static const int levels[] = {70, 80, 85, 90, 95};
static const int menuLevels[] = {0, 80, 85, 90, 95};
static int menuOpacity = 85;
static LPCWSTR lastMenu = L"Waiting for a popup";
static HWND controller;
static HWND panel;
static NOTIFYICONDATAW icon;
static UINT trayCreated;
static BOOL paused, dirty, menuOpen, protection = TRUE, quitting;
static BOOL isolate = TRUE, activeOnly, focusPending, movePending, movedSinceScan;
static int opacity = 85;
static ULONGLONG lastScan;
static WCHAR apps[MAX_APPS][NAME_LEN];
static int appCount;

typedef struct {
    HWND hwnd;
    DWORD pid;
    RECT rect;
    BOOL visible, candidate, managed, popup;
    WCHAR name[NAME_LEN];
} Window;

static Window windows[MAX_WINDOWS];
static int count;
static BOOL overflow;
static HWND popupChain[12];
static int popupSlot;

static BOOL reportedPopup(HWND h) {
    for (int i=0; i<12; i++) if (popupChain[i] == h) return TRUE;
    return FALSE;
}

static DWORD setting(LPCWSTR key, LPCWSTR name, DWORD fallback) {
    DWORD value, bytes = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_DWORD,
                     NULL, &value, &bytes) == ERROR_SUCCESS) return value;
    return fallback;
}

static void warn(LPCWSTR text) {
    MessageBoxW(NULL, text, L"FluidDesk", MB_OK | MB_ICONWARNING);
}

static void save(LPCWSTR key, LPCWSTR name, DWORD value) {
    if (RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_DWORD, &value,
                        sizeof(value)) != ERROR_SUCCESS)
        warn(L"Could not save this preference for your Windows account.");
}

static BOOL excluded(LPCWSTR name) {
    return setting(SETTINGS L"\\Excluded", name, 0) != 0;
}

static BOOL startupEnabled(void) {
    DWORD size = 0;
    return RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, L"FluidDesk", RRF_RT_REG_SZ,
                        NULL, NULL, &size) == ERROR_SUCCESS;
}

static void toggleStartup(void) {
    if (startupEnabled()) {
        if (RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN_KEY, L"FluidDesk") != ERROR_SUCCESS)
            warn(L"Could not turn off sign-in startup.");
        return;
    }
    WCHAR path[NAME_LEN];
    path[0] = L'"';
    DWORD n = GetModuleFileNameW(NULL, path + 1, NAME_LEN - 3);
    if (n == 0 || n >= NAME_LEN - 3) {
        warn(L"Move FluidDesk.exe to a shorter path first.");
        return;
    }
    path[n+1] = L'"';
    path[n+2] = 0;
    if (RegSetKeyValueW(HKEY_CURRENT_USER, RUN_KEY, L"FluidDesk", REG_SZ,
                        path, (n+3)*sizeof(WCHAR)) != ERROR_SUCCESS)
        warn(L"Windows could not enable sign-in startup.");
}

static BOOL appName(DWORD pid, WCHAR *name) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return FALSE;
    WCHAR path[1024];
    DWORD n = 1024;
    BOOL ok = QueryFullProcessImageNameW(process, 0, path, &n);
    CloseHandle(process);
    if (!ok || n == 0) return FALSE;
    DWORD start = n;
    while (start && path[start-1] != L'\\') start--;
    if (start == n || n-start >= NAME_LEN) return FALSE;
    lstrcpyW(name, path + start);
    return TRUE;
}

static BOOL same(LPCWSTR a, LPCWSTR b) { return lstrcmpiW(a,b) == 0; }

static BOOL shellSurface(LPCWSTR cls) {
    return same(cls,L"Progman") || same(cls,L"WorkerW") ||
           same(cls,L"Shell_TrayWnd") || same(cls,L"Shell_SecondaryTrayWnd") ||
           same(cls,L"tooltips_class32") || same(cls,L"SysShadow");
}

static BOOL menuClass(LPCWSTR cls) {
    return same(cls,L"#32768") || same(cls,L"Microsoft.UI.Content.PopupWindowSiteBridge") ||
           same(cls,L"Xaml_WindowedPopupClass") || same(cls,L"MozillaDropShadowWindowClass");
}

static BOOL fullScreen(HWND hwnd, const RECT *r) {
    MONITORINFO m = {0};
    m.cbSize = sizeof(m);
    if (IsZoomed(hwnd)) return FALSE;
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &m)) return TRUE;
    return r->left <= m.rcMonitor.left && r->top <= m.rcMonitor.top &&
           r->right >= m.rcMonitor.right && r->bottom >= m.rcMonitor.bottom;
}

static BOOL sameOwner(HWND hwnd, DWORD pid) {
    DWORD current = 0;
    return GetWindowThreadProcessId(hwnd, &current) && current == pid;
}

static BOOL changeStyle(HWND hwnd, LONG style) {
    SetLastError(0);
    return SetWindowLongW(hwnd, GWL_EXSTYLE, style) != 0 || GetLastError() == 0;
}

// A pre-existing global 255 alpha is reversible. Never take over a color key,
// per-pixel composition, or an app's own non-opaque alpha.
static BOOL plainAlpha(HWND hwnd, BYTE expected) {
    BYTE current = 0;
    DWORD flags = 0;
    return GetLayeredWindowAttributes(hwnd, NULL, &current, &flags)
        && flags == LWA_ALPHA && current == expected;
}

// Only revert our own layer. A program that takes control of alpha keeps its changes.
static BOOL restore(HWND hwnd) {
    ULONG_PTR mark = (ULONG_PTR)GetPropW(hwnd, MARKER);
    if (!mark) return TRUE;
    LONG style = GetWindowLongW(hwnd, GWL_EXSTYLE);
    if (style & WS_EX_LAYERED) {
        BYTE alpha = 0;
        DWORD flags = 0;
        if (!GetLayeredWindowAttributes(hwnd, NULL, &alpha, &flags) ||
            flags != LWA_ALPHA || (alpha != (BYTE)mark && alpha != 255)) {
            RemovePropW(hwnd, MARKER);
            return TRUE;
        }
        BOOL reset = SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
        if (mark & HAD_LAYER) {
            if (!reset) return FALSE;
        } else if (!changeStyle(hwnd, style & ~WS_EX_LAYERED)) return FALSE;
        RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
    }
    RemovePropW(hwnd, MARKER);
    return TRUE;
}

static BOOL apply(Window *w, int percent) {
    HWND hwnd = w->hwnd;
    if (!sameOwner(hwnd, w->pid)) return FALSE;
    LONG style = GetWindowLongW(hwnd, GWL_EXSTYLE);
    ULONG_PTR mark = (ULONG_PTR)GetPropW(hwnd, MARKER);
    BYTE desired = (BYTE)((percent*255 + 50)/100);
    BOOL layered = (style & WS_EX_LAYERED) != 0;
    ULONG_PTR original = 0;
    if (layered) {
        if (!plainAlpha(hwnd, mark ? (BYTE)mark : 255)) {
            if (mark) RemovePropW(hwnd, MARKER);
            return FALSE;
        }
        if ((BYTE)mark == desired) return TRUE;
        original = mark ? (mark & HAD_LAYER) : HAD_LAYER;
    }
    if (!SetPropW(hwnd, MARKER, (HANDLE)(original | desired))) return FALSE;
    if (!layered && !changeStyle(hwnd, style | WS_EX_LAYERED)) {
        RemovePropW(hwnd, MARKER);
        return FALSE;
    }
    if (SetLayeredWindowAttributes(hwnd, 0, desired, LWA_ALPHA)) return TRUE;
    if (!layered) {
        LONG current = GetWindowLongW(hwnd,GWL_EXSTYLE);
        changeStyle(hwnd, current & ~WS_EX_LAYERED);
    }
    if (layered && mark) SetPropW(hwnd, MARKER, (HANDLE)mark);
    else RemovePropW(hwnd, MARKER);
    return FALSE;
}

static void inspect(Window *w) {
    HWND h = w->hwnd;
    w->candidate = FALSE;
    w->visible = FALSE;
    w->popup = FALSE;
    w->managed = GetPropW(h, MARKER) != NULL;
    if (!GetWindowThreadProcessId(h, &w->pid) ||
        !IsWindowVisible(h) || IsIconic(h) || h == GetShellWindow()) return;
    WCHAR cls[128];
    if (!GetClassNameW(h, cls, 128) || shellSurface(cls)) return;
    if (w->pid == GetCurrentProcessId() && !(menuOpen && same(cls,L"#32768"))) return;
    DWORD cloaked = 0;
    DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    if (cloaked) return;
    RECT *r = &w->rect;
    if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, r, sizeof(*r))) &&
        !GetWindowRect(h,r)) return;
    if (r->right <= r->left || r->bottom <= r->top) return;
    LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
    LONG style = GetWindowLongW(h, GWL_STYLE);
    if (style & WS_CHILD) return;
    BOOL borderlessPopup = (style & WS_POPUP) && !(style & (WS_CAPTION | WS_THICKFRAME));
    w->popup = menuClass(cls) || (borderlessPopup && (reportedPopup(h) ||
               ((ex & WS_EX_NOACTIVATE) && same(cls,L"Chrome_WidgetWin_2"))));
    if (!w->popup && (ex & WS_EX_NOACTIVATE)) return;
    if (!w->popup && (ex & WS_EX_TOOLWINDOW) && !(ex & WS_EX_APPWINDOW)) return;
    w->visible = TRUE;
    // Wallpaper mode never changes the window's rendering style. It can
    // also cover ordinary apps that own their graphics device context.
    if (!isolate && (GetClassLongW(h, GCL_STYLE) & (CS_OWNDC | CS_CLASSDC))) return;
    if ((ex & WS_EX_LAYERED) && !w->managed && !plainAlpha(h,255)) return;
    if (!appName(w->pid, w->name)) return;
    // Native popup windows are often owned, non-activating tool windows.
    if (w->popup) {
        w->candidate = TRUE;
        return;
    }
    BOOL dialog = same(cls,L"#32770") && (style & WS_CAPTION);
    BOOL mainWindow = (ex & WS_EX_APPWINDOW) || IsZoomed(h) ||
        ((style & (WS_CAPTION | WS_THICKFRAME | WS_SYSMENU)) && !GetWindow(h, GW_OWNER));
    if (!mainWindow && !dialog) {
        // Frameless apps may expose only a title and an unowned popup surface.
        if (!borderlessPopup || GetWindow(h,GW_OWNER) || GetWindowTextLengthW(h) <= 0 ||
            r->right-r->left < 160 || r->bottom-r->top < 100) return;
    }
    if (fullScreen(h,r)) return;
    if (same(w->name,L"explorer.exe") && !dialog && !same(cls,L"CabinetWClass") && !same(cls,L"ExploreWClass")) return;
    if (same(w->name,L"ShellExperienceHost.exe") || same(w->name,L"StartMenuExperienceHost.exe") ||
        same(w->name,L"SearchHost.exe") || same(w->name,L"LockApp.exe") ||
        same(w->name,L"TextInputHost.exe") || same(w->name,L"ShellHost.exe")) return;
    w->candidate = TRUE;
}

// Enumerate top to bottom. Ignore touching frame edges on snapped windows.
static BOOL overlapsBelow(int index) {
    RECT intersection;
    for (int j = index+1; j < count; j++) {
        if (windows[j].visible && !windows[j].popup &&
            IntersectRect(&intersection, &windows[index].rect, &windows[j].rect)
            && intersection.right - intersection.left > 2 && intersection.bottom - intersection.top > 2)
            return TRUE;
    }
    return FALSE;
}

#include "Appearance.h"
#include "WallpaperMask.h"

static BOOL CALLBACK collect(HWND hwnd, LPARAM unused) {
    (void)unused;
    if (count == MAX_WINDOWS) {
        overflow = TRUE;
        return FALSE;
    }
    Window *w = &windows[count];
    w->hwnd = hwnd;
    inspect(w);
    if (w->managed || w->visible) count++;
    return TRUE;
}

static BOOL CALLBACK resetWindow(HWND hwnd, LPARAM failures) {
    if (!restore(hwnd)) (*(int*)failures)++;
    return TRUE;
}

static int restoreAll(void) {
    clearMasks();
    int failures = 0;
    EnumWindows(resetWindow, (LPARAM)&failures);
    return failures;
}

// Multiple maximized apps need only the top visible wallpaper layer.
// Partly covered apps always get their whole frame, never an overlap crop.
static BOOL behindSolidWindow(int index) {
    for (int i=0; i<index; i++) {
        const Window *top = &windows[i];
        const RECT *a = &top->rect, *b = &windows[index].rect;
        if (top->candidate && !top->popup &&
            a->left <= b->left && a->right >= b->right &&
            a->top <= b->top && a->bottom >= b->bottom) return TRUE;
    }
    return FALSE;
}

static void updateWindow(Window *w, int index) {
    BOOL allowed = !paused && w->candidate && !excluded(w->name);
    if (w->popup) {
        if (!menuOpacity) lastMenu = L"Popup effects off";
        else if (!w->candidate) lastMenu = L"Last popup: incompatible surface";
        else if (!allowed) lastMenu = paused ? L"Paused" : L"Last popup: app excluded";
        else if (isolate && w->pid != GetCurrentProcessId()) {
            BOOL ready = !w->managed || (sameOwner(w->hwnd,w->pid) && restore(w->hwnd));
            lastMenu = ready && placeMask(w,menuOpacity) ? L"Last popup: wallpaper applied" :
                L"Last popup: wallpaper unavailable";
            return;
        } else {
            lastMenu = apply(w,menuOpacity) ? L"Last popup: opacity applied" :
                L"Last popup: Windows or app blocked it";
            return;
        }
    } else if (allowed && isolate) {
        // Undo legacy alpha before blending, including an interrupted M3.2
        // session. Failure must leave the app alone rather than expose text.
        if (w->managed && (!sameOwner(w->hwnd,w->pid) || !restore(w->hwnd))) return;
        BOOL selected = w->hwnd == activeApp;
        if (!selected && (activeOnly || behindSolidWindow(index))) return;
        if (!placeMask(w,opacity))
            wallpaperStatus = wallpaperFailed ? L"Wallpaper unavailable" : L"Some windows could not be blended";
        return;
    } else if (allowed) {
        int percent = (protection && opacity < 92 && overlapsBelow(index)) ? 92 : opacity;
        apply(w,percent);
        return;
    }
    if (w->managed && sameOwner(w->hwnd,w->pid)) restore(w->hwnd);
}

static void scan(void) {
    dirty = FALSE;
    movePending = movedSinceScan = FALSE;
    lastScan = GetTickCount64();
    activeApp = GetForegroundWindow();
    count = 0;
    overflow = FALSE;
    if (!EnumWindows(collect, 0) || overflow) {
        restoreAll();
        return;
    }
    beginMasks();
    wallpaperStatus = NULL;
    int first = -1;
    if (isolate && !paused && activeApp) {
        for (int i=0; i<count; i++) {
            if (windows[i].hwnd == activeApp) {
                first = i;
                updateWindow(&windows[i],i);
                break;
            }
        }
    }
    for (int i=0; i<count; i++)
        if (i != first) updateWindow(&windows[i],i);
    finishMasks();
    if (!wallpaperStatus)
        wallpaperStatus = maskCount ? L"Wallpaper effect active" : L"Waiting for a compatible window";
    if (GetForegroundWindow() != activeApp) dirty = TRUE;
}

// While dragging, update the selected surface without re-enumerating every
// application for every move. Periodic scans pick up newly uncovered windows.
static void followMovement(void) {
    movePending = FALSE;
    movedSinceScan = TRUE;
    for (int i=0; i<maskCount; i++) {
        if (masks[i].target != activeApp) continue;
        Window w = {0};
        w.hwnd = activeApp;
        // Reuse the eligible process identity from the last full scan.
        // No executable path lookup or preference reads on each move.
        w.pid = masks[i].pid;
        if (sameOwner(w.hwnd,w.pid) && IsWindowVisible(w.hwnd) && !IsIconic(w.hwnd) &&
            !FAILED(DwmGetWindowAttribute(w.hwnd,DWMWA_EXTENDED_FRAME_BOUNDS,
                                          &w.rect,sizeof(w.rect))) &&
            !fullScreen(w.hwnd,&w.rect) && placeMask(&w,opacity)) return;
        break;
    }
    dirty = TRUE;
}

static BOOL hotkeyReady, menuKeyReady;
static BOOL hasTray;

static HICON makeIcon(void) {
    static DWORD pixels[32*32];
    BYTE mask[128] = {0};
    for (int y=0; y<32; y++) {
        for (int x=0; x<32; x++) {
            DWORD color = 0;
            int dx=x<8?8-x:x>23?x-23:0;
            int dy=y<8?8-y:y>23?y-23:0;
            if(dx*dx+dy*dy<=49) {
                color=0xff000000u | ((50+3*y)<<16) | ((215-4*y)<<8) | 242;
                if((x>=8 && x<=11 && y>=7 && y<=24) ||
                   (x>=11 && x<=24 && y>=7 && y<=10 && x+y<=31) ||
                   (x>=11 && x<=21 && y>=14 && y<=17 && x+y<=35)) color=0xff101526u;
            }
            int row = 31-y;
            pixels[32*row+x] = color;
            if (!color) mask[row*4+x/8] |= (BYTE)(128 >> (x%8));
        }
    }
    return CreateIcon(GetModuleHandleW(NULL),32,32,1,32,mask,(const BYTE*)pixels);
}

static BOOL showTray(void) {
    LPCWSTR tip = protection ? L"FluidDesk - Overlap protection on" : L"FluidDesk - Live transparency";
    if (isolate) tip = activeOnly ? L"FluidDesk - Active window only" : L"FluidDesk - Wallpaper on all apps";
    if(panel) InvalidateRect(panel,NULL,FALSE);
    lstrcpyW(icon.szTip,paused ? L"FluidDesk - Paused" : tip);
    if (hasTray && Shell_NotifyIconW(NIM_MODIFY,&icon)) return TRUE;
    hasTray = Shell_NotifyIconW(NIM_ADD,&icon);
    return hasTray;
}

static void firstRunTip(void) {
    if (setting(SETTINGS,L"SeenTip100",0)) return;
    MessageBoxW(NULL, menuKeyReady ?
        L"FluidDesk is running in the system tray. Press Ctrl+Alt+M for settings." :
        L"FluidDesk is running. Open the blue F icon near the clock for settings.",
        PRODUCT_TITLE, MB_OK);
    save(SETTINGS,L"SeenTip100",1);
}

static void togglePause(void) {
    paused = !paused;
    if (paused) restoreAll();
    else scan();
    showTray();
}

static HMENU appMenu(void) {
    HMENU menu = CreatePopupMenu();
    appCount = 0;
    for (int i=0; i<count && appCount<MAX_APPS; i++) {
        Window *w = &windows[i];
        if (!w->candidate || w->popup) continue;
        int j = 0;
        while (j<appCount && !same(w->name,apps[j])) j++;
        if (j<appCount) continue;
        lstrcpyW(apps[appCount], w->name);
        AppendMenuW(menu, excluded(w->name) ? MF_UNCHECKED : MF_CHECKED,
                    APP+appCount, apps[appCount]);
        appCount++;
    }
    if (!appCount) AppendMenuW(menu, MF_GRAYED,0,L"No compatible windows visible");
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    AppendMenuW(menu,0,RESET_APPS,L"Clear all exclusions");
    return menu;
}

#include "Panel.h"

static void popup(void) {
    if (menuOpen || quitting) return;
    menuOpen = TRUE;
    scan();
    POINT point;
    GetCursorPos(&point);
    HMENU menu = CreatePopupMenu();
    HMENU strength = CreatePopupMenu();
    const WCHAR *labels[] = {L"70%", L"80%", L"85% (recommended)", L"90%", L"95%"};
    for (int i=0; i<5; i++)
        AppendMenuW(strength, levels[i] == opacity ? MF_CHECKED : 0, OPACITY+i, labels[i]);
    HMENU menuStrength = CreatePopupMenu();
    const WCHAR *menuLabels[] = {L"Off",L"80%",L"85%",L"90%",L"95%"};
    for (int i=0; i<5; i++)
        AppendMenuW(menuStrength,menuLevels[i] == menuOpacity ? MF_CHECKED : 0,
                    MENU_LEVEL+i,menuLabels[i]);
    AppendMenuW(menuStrength,MF_SEPARATOR,0,NULL);
    AppendMenuW(menuStrength,MF_GRAYED,0,lastMenu);
    AppendMenuW(menu,MF_GRAYED,0,PRODUCT_TITLE);
    AppendMenuW(menu,0,PANEL,L"Appearance settings");
    LPCWSTR action = paused ? L"Resume" : L"Pause and restore";
    if (hotkeyReady) action = paused ? L"Resume\tCtrl+Alt+F" : L"Pause and restore\tCtrl+Alt+F";
    AppendMenuW(menu,0,PAUSE,action);
    AppendMenuW(menu,isolate ? MF_CHECKED : 0,ISOLATE,L"Wallpaper only behind apps");
    if (isolate) {
        AppendMenuW(menu,activeOnly ? MF_CHECKED : 0,ACTIVE_ONLY,L"Active window only");
        if (!paused) AppendMenuW(menu,MF_GRAYED,0,wallpaperStatus);
    } else AppendMenuW(menu,protection ? MF_CHECKED : 0,PROTECT,L"Keep overlapping windows readable");
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)strength,L"Window opacity");
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)menuStrength,L"Right-click menu opacity");
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)appMenu(),L"Enabled apps");
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    AppendMenuW(menu,startupEnabled() ? MF_CHECKED : 0,STARTUP,L"Start with Windows");
    AppendMenuW(menu,0,QUIT,L"Exit and restore");
    SetForegroundWindow(controller);
    int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
                                point.x,point.y,0,controller,NULL);
    PostMessageW(controller,WM_NULL,0,0);
    DestroyMenu(menu);
    menuOpen = FALSE;
    dirty = TRUE;
    if (quitting || !choice) return;
    if (choice == PANEL) { openPanel(); return; }
    if (choice == QUIT) { PostMessageW(controller,WM_CLOSE,0,0); return; }
    if (choice == PAUSE) { togglePause(); return; }
    if (choice == STARTUP) { toggleStartup(); return; }
    if (choice == ISOLATE) {
        isolate = !isolate;
        clearMasks();
        save(SETTINGS,L"WallpaperBlend",isolate);
    } else if (choice == ACTIVE_ONLY) {
        activeOnly = !activeOnly;
        save(SETTINGS,L"ActiveOnly",activeOnly);
    } else if (choice == PROTECT) {
        protection = !protection;
        save(SETTINGS,L"OverlapProtection",protection);
    } else if (choice >= OPACITY && choice < OPACITY+5) {
        opacity = levels[choice-OPACITY];
        save(SETTINGS,L"Opacity34",opacity);
    } else if (choice >= MENU_LEVEL && choice < MENU_LEVEL+5) {
        menuOpacity = menuLevels[choice-MENU_LEVEL];
        save(SETTINGS,L"MenuOpacity",menuOpacity);
        lastMenu = menuOpacity ? L"Waiting for a popup" : L"Popup effects off";
    } else if (choice >= APP && choice < APP+appCount) {
        LPCWSTR name = apps[choice-APP];
        save(SETTINGS L"\\Excluded",name,!excluded(name));
    } else if (choice == RESET_APPS) {
        LSTATUS result = RegDeleteTreeW(HKEY_CURRENT_USER,SETTINGS L"\\Excluded");
        if (result != ERROR_SUCCESS && result != ERROR_FILE_NOT_FOUND)
            warn(L"Could not clear app exclusions.");
    }
    scan();
    showTray();
}

static void CALLBACK onEvent(HWINEVENTHOOK hook, DWORD event, HWND h, LONG object,
                             LONG child, DWORD thread, DWORD time) {
    (void)hook; (void)thread; (void)time;
    if (!h || quitting) return;
    if (event == EVENT_SYSTEM_MENUPOPUPSTART || event == EVENT_SYSTEM_MENUPOPUPEND) {
        PostMessageW(controller,POPUP_MSG,event,(LPARAM)h);
        return;
    }
    if (event == EVENT_SYSTEM_FOREGROUND) {
        dirty = TRUE;
        if (!focusPending && !paused && !menuOpen)
            focusPending = PostMessageW(controller,FOCUS_MSG,0,0);
        return;
    }
    if (object == OBJID_WINDOW && child == 0) {
        if (event == EVENT_OBJECT_LOCATIONCHANGE && h == activeApp && isolate) {
            movePending = TRUE;
            // Coalesce queued moves. Use the latest bounds when dispatched.
            if (!movePosted && hasTray && !paused && !menuOpen)
                movePosted = PostMessageW(controller,MOVE_MSG,0,0);
            return;
        }
        dirty = TRUE;
        if (event == EVENT_OBJECT_SHOW || event == EVENT_OBJECT_HIDE || event == EVENT_OBJECT_DESTROY)
            PostMessageW(controller,POPUP_MSG,event,(LPARAM)h);
    }
}

static void popupEvent(HWND h, DWORD event) {
    dirty = TRUE;
    if (event == EVENT_SYSTEM_MENUPOPUPEND || event == EVENT_OBJECT_HIDE || event == EVENT_OBJECT_DESTROY) {
        for (int i=0; i<12; i++) if (popupChain[i] == h) popupChain[i] = NULL;
        return;
    }
    if (paused || !menuOpacity || !hasTray) return;
    if (event == EVENT_SYSTEM_MENUPOPUPSTART && !reportedPopup(h)) {
        popupChain[popupSlot] = h;
        popupSlot = (popupSlot + 1) % 12;
    }
    Window w = {0};
    w.hwnd = h;
    inspect(&w);
    if (w.popup) {
        // Opening our own menu should preserve the diagnostic for the user's last popup.
        if (w.pid == GetCurrentProcessId()) {
            if (w.candidate) apply(&w,menuOpacity);
        } else if (!isolate) updateWindow(&w,-1);
        else if (!menuOpen && !focusPending) focusPending = PostMessageW(controller,FOCUS_MSG,0,0);
    }
}

static LRESULT CALLBACK windowProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (trayCreated && msg == trayCreated) {
        hasTray = FALSE;
        if (!showTray()) { paused = TRUE; restoreAll(); }
        return 0;
    }
    switch (msg) {
        case TRAY_MSG:
            if (lp == WM_LBUTTONUP) openPanel();
            else if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) popup();
            return 0;
        case MOVE_MSG:
            movePosted = FALSE;
            if (movePending && !paused && !quitting && !menuOpen && hasTray &&
                isolate && !dirty && activeApp == GetForegroundWindow())
                followMovement();
            return 0;
        case FOCUS_MSG:
            focusPending = FALSE;
            if (!paused && hasTray && !menuOpen && !quitting && dirty) scan();
            return 0;
        case POPUP_MSG:
            if (!quitting) popupEvent((HWND)lp,(DWORD)wp);
            return 0;
        case WM_HOTKEY:
            if (wp == 2) popup();
            else if (wp == 1 && !menuOpen && !quitting) togglePause();
            return 0;
        case WM_TIMER:
            if (quitting || menuOpen) return 0;
            if (!hasTray) { showTray(); return 0; }
            if (paused) return 0;
            if (dirty || GetForegroundWindow() != activeApp ||
                GetTickCount64()-lastScan >= ((movePending || movedSinceScan) ? 100u : 2000u)) scan();
            else if (movePending) followMovement();
            return 0;
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:
            clearMasks();
            dirty = TRUE;
            return 0;
        case WM_QUERYENDSESSION:
            return TRUE;
        case WM_ENDSESSION:
            if (wp) { quitting = TRUE; restoreAll(); }
            return 0;
        case WM_CLOSE:
            if (quitting) return 0;
            quitting = TRUE;
            KillTimer(h,1);
            if (hotkeyReady) UnregisterHotKey(h,1);
            if (menuKeyReady) UnregisterHotKey(h,2);
            Shell_NotifyIconW(NIM_DELETE,&icon);
            if (restoreAll()) warn(L"Some windows could not be restored. Reopen the affected apps.");
            DestroyWindow(h);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(h,msg,wp,lp);
}

static int run(void) {
    HANDLE instance = CreateMutexW(NULL,FALSE,L"Local\\FluidDesk.Live.v3");
    if (!instance || GetLastError() == ERROR_ALREADY_EXISTS) {
        warn(L"FluidDesk is already running or unavailable. Check the hidden icons near the clock.");
        return 1;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HINSTANCE module = GetModuleHandleW(NULL);
    registerMaskClass(module);
    if (!maskClassReady) { warn(L"Unable to register the wallpaper layer."); return 1; }
    WNDCLASSW wc = {0};
    wc.hInstance = module;
    wc.lpszClassName = L"FluidDeskControllerV3";
    wc.lpfnWndProc = windowProc;
    if (!RegisterClassW(&wc)) { warn(L"Unable to register the tray controller."); return 1; }
    controller = CreateWindowExW(WS_EX_TOOLWINDOW,wc.lpszClassName,L"FluidDesk",WS_POPUP,
                                 0,0,0,0,NULL,NULL,module,NULL);
    if (!controller) { warn(L"Unable to create the tray controller."); return 1; }
    trayCreated = RegisterWindowMessageW(L"TaskbarCreated");
    icon.cbSize = sizeof(icon);
    icon.uID = 1;
    icon.hWnd = controller;
    icon.uCallbackMessage = TRAY_MSG;
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    icon.hIcon = makeIcon();
    if (!icon.hIcon || !SetTimer(controller,1,16,NULL)) {
        warn(L"Unable to start the FluidDesk tray.");
        return 1;
    }
    for (int i=0; i<10 && !showTray(); i++) Sleep(500);
    if (!hasTray) { warn(L"Unable to add the tray icon. Try again after Explorer starts."); return 1; }
    DWORD c = setting(SETTINGS,L"Contrast",110), sat = setting(SETTINGS,L"Saturation",115);
    if(c>=50 && c<=150) contrast=(int)c;
    if(sat>=50 && sat<=150) saturation=(int)sat;
    DWORD saved = setting(SETTINGS,L"Opacity34",85);
    for (int i=0; i<5; i++) if ((DWORD)levels[i] == saved) opacity = levels[i];
    DWORD savedMenu = setting(SETTINGS,L"MenuOpacity",90);
    for (int i=0; i<5; i++) if ((DWORD)menuLevels[i] == savedMenu) menuOpacity = menuLevels[i];
    if (!menuOpacity) lastMenu = L"Popup effects off";
    protection = setting(SETTINGS,L"OverlapProtection",1) != 0;
    isolate = setting(SETTINGS,L"WallpaperBlend",1) != 0;
    activeOnly = setting(SETTINGS,L"ActiveOnly",0) != 0;
    hotkeyReady = RegisterHotKey(controller,1,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,'F');
    menuKeyReady = RegisterHotKey(controller,2,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,'M');
    HWINEVENTHOOK menus = SetWinEventHook(EVENT_SYSTEM_MENUPOPUPSTART, EVENT_SYSTEM_MENUPOPUPEND,
        NULL,onEvent,0,0,WINEVENT_OUTOFCONTEXT);
    HWINEVENTHOOK focus = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
        NULL,onEvent,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    HWINEVENTHOOK visibility = SetWinEventHook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_HIDE,
        NULL,onEvent,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    HWINEVENTHOOK movement = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE,
        NULL,onEvent,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    scan();
    showTray();
    firstRunTip();
    if (!setting(SETTINGS,L"Opened100",0)) {save(SETTINGS,L"Opened100",1);openPanel();}
    MSG msg;
    while (GetMessageW(&msg,NULL,0,0)>0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (menus) UnhookWinEvent(menus);
    if (focus) UnhookWinEvent(focus);
    if (visibility) UnhookWinEvent(visibility);
    if (movement) UnhookWinEvent(movement);
    restoreAll();
    if(panel) DestroyWindow(panel);
    DestroyIcon(icon.hIcon);
    CloseHandle(instance);
    return 0;
}

#ifdef FLUIDDESK_CROSS
void start(void) { ExitProcess(run()); }
#else
int WINAPI wWinMain(HINSTANCE module, HINSTANCE previous, PWSTR args, int show) {
    (void)module; (void)previous; (void)args; (void)show;
    return run();
}
#endif
