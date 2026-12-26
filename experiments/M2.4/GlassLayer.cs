using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Windows.Forms;

internal sealed class GlassLayer : NativeWindow, IDisposable
{
    private const int Popup = unchecked((int)0x80000000);
    private const int ToolWindow = 0x80;
    private const int NoActivate = 0x08000000;
    private const uint ShowWithoutActivation = 0x0040 | 0x0010;
    private const uint VisibleBounds = 9;
    private const uint NextWindow = 2;
    private const int PaintMessage = 0x000F;
    private readonly WallpaperSurface? wallpaper;
    private Rectangle previous;
    private Rectangle observed;
    private long resumeAt;
    private bool paused;
    public int Pauses { get; private set; }

    public static void WaitForMessages()
    {
        // Wake for pending window messages or the next position check.
        MsgWaitForMultipleObjectsEx(0, 0, 8, 0x04FF, 0x0004);
    }

    public GlassLayer(WallpaperSurface? wallpaper)
    {
        this.wallpaper = wallpaper;
        CreateHandle(new CreateParams
        {
            Caption = "FluidDesk",
            Style = Popup,
            ExStyle = ToolWindow | NoActivate,
            Width = 1, Height = 1
        });
    }

    protected override void WndProc(ref Message message)
    {
        base.WndProc(ref message);
        if (!paused && message.Msg == PaintMessage && Handle != 0 && !previous.IsEmpty)
            wallpaper?.Paint(Handle, previous);
    }

    public void ExtendGlass()
    {
        var margins = new Frame { Left = -1, Right = -1, Top = -1, Bottom = -1 };
        Marshal.ThrowExceptionForHR(DwmExtendFrameIntoClientArea(Handle, ref margins));
    }

    public bool Follow(nint explorer)
    {
        Application.DoEvents();
        if (Handle == 0 || GetForegroundWindow() != explorer || IsIconic(explorer)) return false;
        int result = DwmGetWindowAttribute(explorer, VisibleBounds, out var bounds, Marshal.SizeOf<Bounds>());
        Marshal.ThrowExceptionForHR(result);
        Rectangle area = Rectangle.FromLTRB(bounds.Left, bounds.Top, bounds.Right, bounds.Bottom);
        if (area.Width <= 0 || area.Height <= 0) return false;
        if (wallpaper != null && area != observed)
        {
            // Let Windows move Explorer alone. Repaint the cached crop once after settling.
            if (!observed.IsEmpty)
            {
                if (!paused)
                {
                    paused = true;
                    Pauses++;
                    ShowWindow(Handle, 0);
                }
                resumeAt = Environment.TickCount64 + 130;
            }
            observed = area;
        }
        if (paused && Environment.TickCount64 < resumeAt) return true;
        if (paused || area != previous || GetWindow(explorer, NextWindow) != Handle)
        {
            if (!SetWindowPos(Handle, explorer, area.X, area.Y, area.Width, area.Height, ShowWithoutActivation))
                throw new Win32Exception();
            paused = false;
            previous = area;
            wallpaper?.Paint(Handle, area);
        }
        return true;
    }

    public void Dispose()
    {
        if (Handle != 0) DestroyHandle();
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct Frame { public int Left, Right, Top, Bottom; }
    [StructLayout(LayoutKind.Sequential)]
    private struct Bounds { public int Left, Top, Right, Bottom; }

    [DllImport("user32.dll")]
    private static extern bool ShowWindow(nint window, int command);
    [DllImport("user32.dll")]
    private static extern uint MsgWaitForMultipleObjectsEx(uint count, nint handles, uint timeout, uint mask, uint flags);
    [DllImport("dwmapi.dll")]
    private static extern int DwmExtendFrameIntoClientArea(nint hwnd, ref Frame frame);
    [DllImport("dwmapi.dll")]
    private static extern int DwmGetWindowAttribute(nint hwnd, uint attribute, out Bounds bounds, int size);
    [DllImport("user32.dll")]
    private static extern bool IsIconic(nint hwnd);
    [DllImport("user32.dll")]
    private static extern nint GetForegroundWindow();
    [DllImport("user32.dll")]
    private static extern nint GetWindow(nint hwnd, uint command);
    [DllImport("user32.dll", SetLastError = true)]
    private static extern bool SetWindowPos(nint hwnd, nint after, int x, int y, int width, int height, uint flags);
}
