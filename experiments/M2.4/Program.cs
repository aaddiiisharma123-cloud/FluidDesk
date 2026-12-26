using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

internal static class Program
{
    private const int ExtendedStyle = -20;
    private const int Layered = 0x80000;
    private const uint AlphaOnly = 2;
    private const int LiveMinutes = 10;
    private enum Mode { Live, Wallpaper, Opacity, Direct, Hybrid }
    private static readonly string Marker = "FluidDesk." + Guid.NewGuid().ToString("N");
    private static volatile bool stop;

    [STAThread]
    private static void Main(string[] args)
    {
        Console.CancelKeyPress += (_, e) => { e.Cancel = true; stop = true; };
        Application.SetHighDpiMode(HighDpiMode.PerMonitorV2);
        Mode mode = args.FirstOrDefault() switch
        {
            "--opacity" => Mode.Opacity,
            "--direct" => Mode.Direct,
            "--hybrid" => Mode.Hybrid,
            "--wallpaper" => Mode.Wallpaper,
            _ => Mode.Live
        };
        Console.WriteLine($"Windows build {Environment.OSVersion.Version.Build}");
        Console.WriteLine($"FluidDesk M2.4 | {mode}");
        if (mode == Mode.Live)
            Console.WriteLine("Put another app behind Explorer. Keep this terminal open during the test.");
        if (mode == Mode.Wallpaper)
            Console.WriteLine("Move the file list over a bright patch of the desktop picture. Click away to end.");
        Console.WriteLine("Click the Explorer window to test within 8 seconds.");
        try
        {
            for (int i = 8; i > 0 && !stop; i--)
            {
                Console.Write($"\rSelecting in {i} seconds... ");
                Thread.Sleep(1000);
            }
            Console.WriteLine();
            if (stop) return;
            nint window = GetForegroundWindow();
            if (window == 0 || !IsExplorer(window, out uint pid))
            {
                Console.WriteLine("Select an ordinary File Explorer folder window. No change made.");
                return;
            }
            ReportControls(window);
            if (mode == Mode.Direct) TestBackdrop(window, pid);
            else TestOpacity(window, pid, mode);
        }
        catch (Exception error)
        {
            Console.WriteLine(error.Message);
        }
    }

    // Only inspect class names. Explorer's lists can use different UI frameworks by build.
    private static void ReportControls(nint window)
    {
        var classes = new SortedSet<string>(StringComparer.OrdinalIgnoreCase);
        var name = new StringBuilder(256);
        EnumChildWindows(window, (child, _) =>
        {
            if (IsWindowVisible(child) && GetClassNameW(child, name, name.Capacity) > 0)
            {
                string type = name.ToString();
                if (type is "SysListView32" or "DirectUIHWND" or "SHELLDLL_DefView" ||
                    type.Contains("Xaml", StringComparison.OrdinalIgnoreCase))
                    classes.Add(type);
            }
            return true;
        }, 0);
        Console.WriteLine("Explorer controls: " +
            (classes.Count == 0 ? "unidentified" : string.Join(", ", classes)));
    }

    private static bool IsExplorer(nint window, out uint pid)
    {
        var name = new StringBuilder(128);
        GetWindowThreadProcessId(window, out pid);
        if (pid == 0 || GetClassNameW(window, name, name.Capacity) == 0 ||
            name.ToString() is not ("CabinetWClass" or "ExploreWClass")) return false;
        using var process = Process.GetProcessById((int)pid);
        return process.ProcessName.Equals("explorer", StringComparison.OrdinalIgnoreCase);
    }

    private static int ReadStyle(nint window)
    {
        int value = GetWindowLongW(window, ExtendedStyle);
        int error = Marshal.GetLastWin32Error();
        if (value == 0 && error != 0) throw new Win32Exception(error);
        return value;
    }

    private static int WriteStyle(nint window, int value)
    {
        int previous = SetWindowLongW(window, ExtendedStyle, value);
        int error = Marshal.GetLastWin32Error();
        if (previous == 0 && error != 0) throw new Win32Exception(error);
        return previous;
    }

    private static bool Matches(nint window, uint pid)
    {
        GetWindowThreadProcessId(window, out uint current);
        return current == pid && GetPropW(window, Marker) == 1;
    }

    private static void WaitForRestore(nint window, uint pid, Mode mode, GlassLayer? layer = null)
    {
        var duration = mode switch
        {
            Mode.Live => TimeSpan.FromMinutes(LiveMinutes),
            Mode.Wallpaper => TimeSpan.FromMinutes(10),
            _ => TimeSpan.FromSeconds(15)
        };
        var elapsed = Stopwatch.StartNew();
        while (!stop && elapsed.Elapsed < duration && Matches(window, pid))
        {
            if (!Console.IsInputRedirected && Console.KeyAvailable)
            {
                ConsoleKey key = Console.ReadKey(true).Key;
                if (key == ConsoleKey.R) break;
                if (mode == Mode.Live && key == ConsoleKey.T)
                {
                    duration += TimeSpan.FromMinutes(LiveMinutes);
                    TimeSpan remaining = duration - elapsed.Elapsed;
                    Console.WriteLine($"Time left: {(int)remaining.TotalMinutes} min {remaining.Seconds} s.");
                }
            }
            if (layer != null && !layer.Follow(window)) break;
            if (layer == null) Thread.Sleep(100);
            else GlassLayer.WaitForMessages();
        }
    }

    private const int SystemBackdrop = 38;
    private const int Acrylic = 3;

    private static int ReadBackdrop(nint window)
    {
        int hr = DwmGetWindowAttribute(window, SystemBackdrop, out int value, sizeof(int));
        if (hr < 0) throw new InvalidOperationException($"Read failed: 0x{hr:X8}");
        return value;
    }

    private static void WriteBackdrop(nint window, int value)
    {
        int hr = DwmSetWindowAttribute(window, SystemBackdrop, ref value, sizeof(int));
        if (hr < 0) throw new InvalidOperationException($"Write failed: 0x{hr:X8}");
    }

    private static void TestBackdrop(nint window, uint pid)
    {
        if (!OperatingSystem.IsWindowsVersionAtLeast(10, 0, 22621))
        {
            Console.WriteLine("Requires Windows 11 build 22621 or newer.");
            return;
        }
        if (!SetPropW(window, Marker, 1)) throw new Win32Exception();
        try
        {
            if (!Matches(window, pid) || !IsExplorer(window, out uint current) || current != pid) return;
            int original = ReadBackdrop(window);
            Console.WriteLine($"Original backdrop: {original}");
            if (original == Acrylic || original is < 0 or > 4)
            {
                Console.WriteLine("Already Acrylic or unrecognized backdrop. No change made.");
                return;
            }
            if (stop || !Matches(window, pid)) return;
            WriteBackdrop(window, Acrylic);
            try
            {
                Console.WriteLine($"Requested Acrylic (3). Read back: {ReadBackdrop(window)}");
                Console.WriteLine("Compare file list and title bar for 15 seconds. R restores early.");
                WaitForRestore(window, pid, Mode.Direct);
            }
            finally
            {
                if (Matches(window, pid)) RestoreBackdrop(window, original);
                else Console.WriteLine("Target closed or replaced.");
            }
        }
        finally
        {
            RemovePropW(window, Marker);
        }
    }

    private static void RestoreBackdrop(nint window, int original)
    {
        try
        {
            WriteBackdrop(window, original);
            Console.WriteLine(ReadBackdrop(window) == original
                ? "Original backdrop restored."
                : "Restore unconfirmed. Close and reopen this folder window.");
        }
        catch (InvalidOperationException error)
        {
            Console.WriteLine($"Restore: {error.Message}. Close and reopen this folder window.");
        }
    }

    [DllImport("dwmapi.dll")]
    private static extern int DwmGetWindowAttribute(nint window, int attribute, out int value, int size);

    [DllImport("dwmapi.dll")]
    private static extern int DwmSetWindowAttribute(nint window, int attribute, ref int value, int size);

    private static void TestOpacity(nint window, uint pid, Mode mode)
    {
        if (!SetPropW(window, Marker, 1)) throw new Win32Exception();
        bool changed = false;
        try
        {
            if (!Matches(window, pid) || !IsExplorer(window, out uint current) || current != pid) return;
            int style = ReadStyle(window);
            if ((style & Layered) != 0)
            {
                Console.WriteLine("Window already uses layered rendering. Skipped.");
                return;
            }
            using WallpaperSurface? wallpaper = mode == Mode.Wallpaper ? new WallpaperSurface(window) : null;
            // Live mode lets Windows composite the actual windows beneath Explorer.
            using GlassLayer? layer = mode is Mode.Wallpaper or Mode.Hybrid
                ? new GlassLayer(wallpaper)
                : null;
            if (stop || !Matches(window, pid)) return;
            if (layer != null)
            {
                if (mode == Mode.Hybrid)
                {
                    layer.ExtendGlass();
                    WriteBackdrop(layer.Handle, Acrylic);
                    Console.WriteLine($"Helper backdrop readback: {ReadBackdrop(layer.Handle)}");
                }
                if (!layer.Follow(window) || !Matches(window, pid)) return;
            }
            style = ReadStyle(window);
            if ((style & Layered) != 0 || !Matches(window, pid)) return;
            int previous = WriteStyle(window, style | Layered);
            if ((previous & Layered) != 0) return;
            changed = true;
            byte alpha = mode switch
            {
                Mode.Live or Mode.Wallpaper => 179,
                Mode.Hybrid => 184,
                _ => 217
            };
            if (!SetLayeredWindowAttributes(window, 0, alpha, AlphaOnly))
                throw new Win32Exception();
            Console.WriteLine(mode switch
            {
                Mode.Live => $"70% opacity for {LiveMinutes} minutes. Switch apps freely. Here: T adds {LiveMinutes} min, R restores.",
                Mode.Wallpaper => "10 min | Blur pauses during drag and resumes at rest. Click away to restore.",
                Mode.Hybrid => "72% opacity + Acrylic for 15 s. Click away to restore.",
                _ => "85% opacity for 15 seconds. Return here and press R to restore early."
            });
            WaitForRestore(window, pid, mode, layer);
            if (layer != null && mode == Mode.Wallpaper)
                Console.WriteLine($"Blur pauses: {layer.Pauses}");
        }
        finally
        {
            try
            {
                if (changed && Matches(window, pid))
                {
                    int style = ReadStyle(window);
                    if ((style & Layered) != 0)
                    {
                        SetLayeredWindowAttributes(window, 0, 255, AlphaOnly);
                        WriteStyle(window, style & ~Layered);
                        RedrawWindow(window, 0, 0, 0x0485);
                    }
                    Console.WriteLine((ReadStyle(window) & Layered) == 0
                        ? "Original opacity restored."
                        : "Restore unconfirmed. Close and reopen this folder window.");
                }
                else if (changed) Console.WriteLine("Target closed or changed. Test ended.");
            }
            catch (Win32Exception error)
            {
                Console.WriteLine($"Restore failed: {error.Message}. Close and reopen this folder window.");
            }
            finally
            {
                RemovePropW(window, Marker);
            }
        }
    }

    private delegate bool ChildVisitor(nint window, nint data);
    [DllImport("user32.dll")] private static extern bool EnumChildWindows(nint parent, ChildVisitor visit, nint data);
    [DllImport("user32.dll")] private static extern bool IsWindowVisible(nint window);
    [DllImport("user32.dll")] private static extern nint GetForegroundWindow();
    [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(nint window, out uint pid);
    [DllImport("user32.dll", ExactSpelling = true, CharSet = CharSet.Unicode)]
    private static extern int GetClassNameW(nint window, StringBuilder name, int count);
    [DllImport("user32.dll", SetLastError = true, ExactSpelling = true)]
    private static extern int GetWindowLongW(nint window, int index);
    [DllImport("user32.dll", SetLastError = true, ExactSpelling = true)]
    private static extern int SetWindowLongW(nint window, int index, int value);
    [DllImport("user32.dll", SetLastError = true)]
    private static extern bool SetLayeredWindowAttributes(nint window, uint key, byte alpha, uint flags);
    [DllImport("user32.dll")] private static extern bool RedrawWindow(nint window, nint rect, nint region, uint flags);
    [DllImport("user32.dll", ExactSpelling = true, CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool SetPropW(nint window, string name, nint value);
    [DllImport("user32.dll", ExactSpelling = true, CharSet = CharSet.Unicode)]
    private static extern nint GetPropW(nint window, string name);
    [DllImport("user32.dll", ExactSpelling = true, CharSet = CharSet.Unicode)]
    private static extern nint RemovePropW(nint window, string name);
}
