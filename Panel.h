// Native settings window. Placement and drawing use the same client coordinates.
static BOOL panelReady;
static int fade;
static void popup(void);
static void tile(HDC dc,int x,int y,int w,int h,DWORD color) {
    HBRUSH b=CreateSolidBrush(color);
    HGDIOBJ old=SelectObject(dc,b), pen=SelectObject(dc,GetStockObject(8));
    RoundRect(dc,x,y,x+w,y+h,18,18);
    SelectObject(dc,pen);
    SelectObject(dc,old);
    DeleteObject(b);
}
static void label(HDC dc,int x,int y,LPCWSTR s,int height,DWORD color) {
    HFONT font=CreateFontW(-height,0,0,0,height>=18?600:400,0,0,0,1,0,0,5,0,L"Segoe UI");
    HGDIOBJ old=SelectObject(dc,font);
    int n=0;
    while(s[n]) n++;
    SetTextColor(dc,color);
    TextOutW(dc,x,y,s,n);
    SelectObject(dc,old);
    DeleteObject(font);
}
static void paintPanel(HWND h) {
    PAINTSTRUCT ps;
    HDC dc=BeginPaint(h,&ps);
    DWORD mint=RGB(110,234,215), white=RGB(243,246,255), soft=RGB(178,190,220);
    DWORD card=RGB(36,44,68);
    HBRUSH bg=CreateSolidBrush(RGB(16,21,38));
    FillRect(dc,&ps.rcPaint,bg);
    DeleteObject(bg);
    SetBkMode(dc,TRANSPARENT);
    DrawIconEx(dc,26,24,icon.hIcon,32,32,0,NULL,3);
    label(dc,70,22,L"FluidDesk",26,white);
    label(dc,208,31,L"1.0",14,soft);
    label(dc,414,23,L"\x00d7",24,white);
    label(dc,26,78,paused?L"PAUSED":isolate?L"WALLPAPER GLASS":L"LIVE TRANSPARENCY",14,mint);
    label(dc,26,102,L"Click a bar to adjust. Changes save automatically.",15,soft);
    for(int i=0;i<3;i++) {
        int y=139+i*82;
        int value=i==0?opacity:i==1?contrast:saturation;
        int width=i==0?(value-70)*380/25:(value-50)*380/100;
        WCHAR str[5]; int n=0;
        if(value>=100) str[n++]=L'1';
        str[n++]=(WCHAR)(L'0'+value/10%10);
        str[n++]=(WCHAR)(L'0'+value%10);
        str[n++]=L'%';str[n]=0;
        tile(dc,24,y,410,72,card);
        label(dc,40,y+10,i==0?L"Window opacity":i==1?L"Wallpaper contrast":L"Wallpaper saturation",17,white);
        label(dc,371,y+10,str,15,mint);
        tile(dc,40,y+47,380,8,RGB(73,83,114));
        if(width) tile(dc,40,y+47,width,8,mint);
        tile(dc,33+width,y+44,14,14,white);
    }
    tile(dc,24,394,198,46,card);
    tile(dc,234,394,200,46,card);
    label(dc,42,406,isolate?L"Wallpaper   On":L"Wallpaper   Off",17,white);
    label(dc,250,406,activeOnly&&isolate?L"Active window":L"All enabled apps",17,white);
    tile(dc,24,452,198,46,card);
    tile(dc,234,452,200,46,card);
    label(dc,42,464,paused?L"Resume effects":L"Pause effects",17,white);
    label(dc,250,464,L"Apps & startup  ...",17,white);
    label(dc,28,522,L"Reset appearance",15,mint);
    label(dc,298,522,L"Exit and restore",15,soft);
    EndPaint(h,&ps);
}
static void panelClick(int x,int y) {
    if(x>=395 && y<65) {ShowWindow(panel,SW_HIDE);return;}
    if(x<24||x>434) return;
    if(y>=139 && y<385) {
        int row=(y-139)/82;
        if((y-139)%82<31 || (y-139)%82>71) return;
        int pos=x<40?0:x>420?380:x-40;
        if(!row) {
            opacity=levels[(pos*25+190)/380<5?0:pos<190?1:pos<266?2:pos<342?3:4];
            save(SETTINGS,L"Opacity34",opacity);
        } else {
            int value=50+5*((pos+9)/19);
            if(row==1) {contrast=value;save(SETTINGS,L"Contrast",value);}
            else {saturation=value;save(SETTINGS,L"Saturation",value);}
            if(!isolate){isolate=TRUE;save(SETTINGS,L"WallpaperBlend",1);}
            clearMasks();
        }
    } else if(y>=394 && y<440) {
        if(x<222){isolate=!isolate;save(SETTINGS,L"WallpaperBlend",isolate);clearMasks();}
        else if(x>=234){if(!isolate){isolate=TRUE;save(SETTINGS,L"WallpaperBlend",1);}
            activeOnly=!activeOnly;save(SETTINGS,L"ActiveOnly",activeOnly);}
    } else if(y>=452 && y<498) {
        if(x<222) togglePause();
        else if(x>=234) popup();
    } else if(y>=510 && y<555 && x<200) {
        opacity=85;contrast=100;saturation=100;
        save(SETTINGS,L"Opacity34",opacity);
        save(SETTINGS,L"Contrast",contrast);save(SETTINGS,L"Saturation",saturation);
        clearMasks();
    } else if(y>=510 && y<555 && x>=285) {PostMessageW(controller,WM_CLOSE,0,0);return;}
    else return;
    scan();showTray();InvalidateRect(panel,NULL,FALSE);
}
static LRESULT CALLBACK panelProc(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
    switch(msg) {
    case WM_NCHITTEST: {
        POINT p={(short)lp,(short)(lp>>16)};
        ScreenToClient(h,&p);
        if(p.y<65 && p.x<395) return HTCAPTION;
        break;
    }
    case WM_CLOSE: ShowWindow(h,SW_HIDE);return 0;
    case WM_KEYDOWN: if(wp==27) ShowWindow(h,SW_HIDE);return 0;
    case WM_LBUTTONDOWN: panelClick((short)lp,(short)(lp>>16));return 0;
    case WM_PAINT: paintPanel(h);return 0;
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:
        fade+=15;
        if(fade>=245){fade=245;KillTimer(h,2);}
        SetLayeredWindowAttributes(h,0,(BYTE)fade,LWA_ALPHA);
        return 0;
    }
    return DefWindowProcW(h,msg,wp,lp);
}
static void openPanel(void) {
    HINSTANCE mod=GetModuleHandleW(NULL);
    if(!panelReady) {
        WNDCLASSW wc={0};
        wc.lpfnWndProc=panelProc;wc.hInstance=mod;wc.lpszClassName=L"FluidDeskSettings";
        wc.hCursor=LoadCursorW(NULL,IDC_ARROW);
        panelReady=RegisterClassW(&wc)!=0;
    }
    if(!panel) {
        MONITORINFO mi={0};mi.cbSize=sizeof(mi);
        if(!GetMonitorInfoW(MonitorFromWindow(controller,MONITOR_DEFAULTTONEAREST),&mi))return;
        RECT r=mi.rcWork;
        panel=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_LAYERED,L"FluidDeskSettings",L"FluidDesk",
            WS_POPUP|WS_SYSMENU,(r.left+r.right-460)/2,(r.top+r.bottom-568)/2,460,568,NULL,NULL,mod,NULL);
    }
    if(!panel){warn(L"Unable to open settings. Right-click the tray icon for controls.");return;}
    fade=160;
    if(!SetTimer(panel,2,16,NULL))fade=245;
    SetLayeredWindowAttributes(panel,0,(BYTE)fade,LWA_ALPHA);
    ShowWindow(panel,SW_SHOW);SetForegroundWindow(panel);InvalidateRect(panel,NULL,FALSE);
}
