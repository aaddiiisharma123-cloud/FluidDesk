// Private to FluidDesk.c. For an opaque window W and desktop picture P,
// displaying P at (1-a) over W gives a*W + (1-a)*P. Windows below W are
// never inputs to that blend. No window capture or application hooks.
#define MASK_CLASS L"FluidDeskWallpaperBlend"
typedef struct {
    HWND surface, target;
    DWORD pid;
    RECT area;
    BYTE strength;
    BOOL used, topmost;
} Mask;

static Mask masks[MAX_WINDOWS];
static int maskCount;
static HWND activeApp;
static LPCWSTR wallpaperStatus = L"Click a window to try the effect";
static HDC desktopDC;
static HBITMAP wallpaperBitmap;
static HGDIOBJ originalBitmap;
static RECT desktopArea;
static BOOL maskClassReady, wallpaperFailed;

static void dropMask(Mask *m) {
    if (m->surface) DestroyWindow(m->surface);
    m->surface = NULL;
    m->target = NULL;
    m->strength = 0;
    m->used = FALSE;
}

static void clearMasks(void) {
    for (int i=0; i<maskCount; i++) dropMask(&masks[i]);
    maskCount = 0;
    if (desktopDC && originalBitmap) SelectObject(desktopDC,originalBitmap);
    if (wallpaperBitmap) DeleteObject(wallpaperBitmap);
    if (desktopDC) DeleteDC(desktopDC);
    desktopDC = NULL;
    originalBitmap = NULL;
    wallpaperBitmap = NULL;
    wallpaperFailed = FALSE;
}

static BOOL cacheWallpaper(void) {
    if (desktopDC) return TRUE;
    if (!maskClassReady || wallpaperFailed) return FALSE;
    int x = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int w = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int h = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (w <= 0 || h <= 0) return FALSE;
    desktopArea.left=x; desktopArea.top=y;
    desktopArea.right=x+w; desktopArea.bottom=y+h;
    HDC screen = GetDC(NULL);
    if (!screen) return FALSE;
    desktopDC = CreateCompatibleDC(screen);
    BITMAPINFO info = {0};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void *bits = NULL;
    wallpaperBitmap = CreateDIBSection(screen,&info,DIB_RGB_COLORS,&bits,NULL,0);
    ReleaseDC(NULL,screen);
    if (desktopDC && wallpaperBitmap)
        originalBitmap = SelectObject(desktopDC,wallpaperBitmap);
    // PaintDesktop draws the Windows desktop background into a memory DC.
    // Never copy the screen or any application's contents.
    if (!originalBitmap || !SetViewportOrgEx(desktopDC,-x,-y,NULL) ||
        !PaintDesktop(desktopDC) || !SetViewportOrgEx(desktopDC,0,0,NULL)) {
        clearMasks();
        wallpaperFailed = TRUE;
        return FALSE;
    }
    GdiFlush();
    grade((DWORD*)bits,(ULONG_PTR)w*h);
    return TRUE;
}

// Keep a local callback address in the class, even on cross builds.
static LRESULT CALLBACK wallpaperProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    return DefWindowProcW(h,msg,wp,lp);
}

static void registerMaskClass(HINSTANCE instance) {
    WNDCLASSW wc = {0};
    wc.hInstance = instance;
    wc.lpfnWndProc = wallpaperProc;
    wc.lpszClassName = MASK_CLASS;
    maskClassReady = RegisterClassW(&wc) != 0;
}

// Keep a compact list. The active app is processed first, even if a
// non-activating tool or menu precedes it in the desktop stacking order.
static Mask *maskFor(const Window *w) {
    for (int i=0; i<maskCount; i++)
        if (masks[i].target == w->hwnd && masks[i].pid == w->pid) return &masks[i];
    if (maskCount == MAX_WINDOWS) return NULL;
    Mask *m = &masks[maskCount++];
    m->target = w->hwnd;
    m->pid = w->pid;
    m->surface = NULL;
    m->strength = 0;
    m->used = FALSE;
    return m;
}

// Only move our own click-through surface. Keep foreign windows, modal
// dialogs, other topmost windows and context menus in their original order.
static BOOL stackMask(Mask *m, BOOL fresh) {
    HWND before = GetWindow(m->target,GW_HWNDPREV);
    if (before == m->surface && !fresh) return TRUE;
    UINT flags = SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOMOVE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER;
    if (before == m->surface) flags |= SWP_NOZORDER;
    else if (m->topmost) {
        if (!before) before = HWND_TOPMOST;
    } else if (!before || (GetWindowLongW(before,GWL_EXSTYLE) & WS_EX_TOPMOST)) {
        before = HWND_TOP;
    }
    if (!SetWindowPos(m->surface,before,0,0,0,0,flags)) return FALSE;
    return GetWindow(m->target,GW_HWNDPREV) == m->surface;
}

static BOOL placeMask(const Window *w, int percent) {
    RECT area;
    if (!cacheWallpaper() || !sameOwner(w->hwnd,w->pid) ||
        !IntersectRect(&area,&w->rect,&desktopArea)) return FALSE;
    Mask *m = maskFor(w);
    if (!m) return FALSE;
    BOOL topmost = (GetWindowLongW(w->hwnd,GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    if (m->surface && m->topmost != topmost) {
        dropMask(m);
        m->target = w->hwnd;
        m->pid = w->pid;
    }
    BOOL fresh = !m->surface;
    if (fresh) {
        DWORD ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT;
        m->topmost = topmost;
        if (topmost) ex |= WS_EX_TOPMOST;
        m->surface = CreateWindowExW(ex,MASK_CLASS,L"",WS_POPUP,0,0,0,0,
                                     NULL,NULL,GetModuleHandleW(NULL),NULL);
        if (!m->surface) return FALSE;
    }
    BYTE strength = (BYTE)(255-(percent*255+50)/100);
    if (fresh || m->strength != strength || !EqualRect(&area,&m->area)) {
        POINT dest = {area.left,area.top};
        POINT src = {area.left-desktopArea.left,area.top-desktopArea.top};
        SIZE size = {area.right-area.left,area.bottom-area.top};
        BLENDFUNCTION blend = {AC_SRC_OVER,0,strength,0};
        if (!UpdateLayeredWindow(m->surface,NULL,&dest,&size,desktopDC,&src,0,&blend,ULW_ALPHA))
            goto failed;
        m->strength = strength;
        m->area = area;
    }
    if (!sameOwner(w->hwnd,w->pid) || !stackMask(m,fresh)) goto failed;
    m->used = TRUE;
    return TRUE;
failed:
    dropMask(m);
    return FALSE;
}

static void beginMasks(void) {
    for (int i=0; i<maskCount; i++) masks[i].used = FALSE;
}

static void finishMasks(void) {
    int kept = 0;
    for (int i=0; i<maskCount; i++) {
        if (!masks[i].used) { dropMask(&masks[i]); continue; }
        if (kept != i) masks[kept] = masks[i];
        kept++;
    }
    maskCount = kept;
}
