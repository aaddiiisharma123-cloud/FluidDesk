// Adjust the cached picture once, independent of drag frequency.
static int contrast = 110, saturation = 115;
static int limitChannel(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static void grade(DWORD *pixels, ULONG_PTR n) {
    if (!pixels || (contrast == 100 && saturation == 100)) return;
    for (ULONG_PTR i=0;i<n;i++) {
        DWORD c = pixels[i];
        int b=c&255, g=(c>>8)&255, r=(c>>16)&255;
        int y=(54*r+183*g+19*b)>>8;
        int mid=(y-128)*contrast*100+1280000;
        int k=contrast*saturation;
        r=limitChannel((mid+(r-y)*k+5000)/10000);
        g=limitChannel((mid+(g-y)*k+5000)/10000);
        b=limitChannel((mid+(b-y)*k+5000)/10000);
        pixels[i]=(DWORD)((r<<16)|(g<<8)|b);
    }
}
