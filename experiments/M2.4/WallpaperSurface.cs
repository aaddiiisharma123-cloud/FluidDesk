using Microsoft.Win32;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Text;

// Precompute once. During a drag we only copy the part under the Explorer window.
internal sealed class WallpaperSurface : IDisposable
{
    private const uint GetDesktopWallpaper = 0x0073;
    private readonly Bitmap blurred;
    private readonly Rectangle screen;

    public WallpaperSurface(nint explorer)
    {
        screen = Screen.FromHandle(explorer).Bounds;
        using var source = LoadImage();
        using var desktop = Registry.CurrentUser.OpenSubKey(@"Control Panel\Desktop");
        string style = desktop?.GetValue("WallpaperStyle")?.ToString() ?? "10";
        bool tiled = desktop?.GetValue("TileWallpaper")?.ToString() == "1";
        using var preview = MakePreview(source, screen.Size, style, tiled);
        blurred = Resize(preview, screen.Size);
    }

    private static Image LoadImage()
    {
        var path = new StringBuilder(512);
        bool found = SystemParametersInfoW(GetDesktopWallpaper, (uint)path.Capacity, path, 0);
        string cached = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
            "Microsoft", "Windows", "Themes", "TranscodedWallpaper");
        string current = path.ToString();
        if (!found || current.Length == 0)
            throw new InvalidOperationException("Choose a picture wallpaper in Windows Personalization, then retry.");

        foreach (string candidate in new[] { current, cached })
        {
            if (!File.Exists(candidate)) continue;
            try
            {
                using var stream = File.Open(candidate, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
                using var image = Image.FromStream(stream);
                return new Bitmap(image);
            }
            catch (Exception ex) when (ex is IOException or ArgumentException or UnauthorizedAccessException)
            {
                // Windows may still have its own local copy when the original is unavailable.
            }
        }
        throw new InvalidOperationException("Could not read the wallpaper. Try a local JPG or PNG wallpaper.");
    }

    private static Bitmap MakePreview(Image source, Size screen, string style, bool tiled)
    {
        // Resample at a much lower resolution before smoothing. This avoids a full-size blur loop.
        int width = Math.Max(1, screen.Width / 14);
        int height = Math.Max(1, screen.Height / 14);
        using var small = new Bitmap(width, height, PixelFormat.Format32bppRgb);
        using (var canvas = Graphics.FromImage(small))
        {
            canvas.Clear(SystemColors.Desktop);
            canvas.InterpolationMode = InterpolationMode.HighQualityBicubic;
            canvas.PixelOffsetMode = PixelOffsetMode.Half;
            canvas.ScaleTransform((float)width / screen.Width, (float)height / screen.Height);
            if (tiled)
            {
                using var brush = new TextureBrush(source, WrapMode.Tile);
                canvas.FillRectangle(brush, 0, 0, screen.Width, screen.Height);
            }
            else
            {
                float sx = (float)screen.Width / source.Width;
                float sy = (float)screen.Height / source.Height;
                float scale = style switch
                {
                    "0" => 1f,                   // Center
                    "6" => Math.Min(sx, sy),    // Fit
                    _ => Math.Max(sx, sy)       // Fill
                };
                float w = style == "2" ? screen.Width : source.Width * scale;
                float h = style == "2" ? screen.Height : source.Height * scale;
                canvas.DrawImage(source, (screen.Width - w) / 2, (screen.Height - h) / 2, w, h);
            }
        }
        using var horizontal = Smooth(small, true);
        return Smooth(horizontal, false);
    }

    private static Bitmap Smooth(Bitmap input, bool horizontal)
    {
        int[] weights = [1, 4, 6, 4, 1];
        var output = new Bitmap(input.Width, input.Height, PixelFormat.Format32bppRgb);
        for (int y = 0; y < input.Height; y++)
        {
            for (int x = 0; x < input.Width; x++)
            {
                int red = 0, green = 0, blue = 0;
                for (int i = -2; i <= 2; i++)
                {
                    int px = horizontal ? Math.Clamp(x + i, 0, input.Width - 1) : x;
                    int py = horizontal ? y : Math.Clamp(y + i, 0, input.Height - 1);
                    Color sample = input.GetPixel(px, py);
                    red += weights[i + 2] * sample.R;
                    green += weights[i + 2] * sample.G;
                    blue += weights[i + 2] * sample.B;
                }
                output.SetPixel(x, y, Color.FromArgb(red / 16, green / 16, blue / 16));
            }
        }
        return output;
    }

    private static Bitmap Resize(Image source, Size size)
    {
        var result = new Bitmap(size.Width, size.Height, PixelFormat.Format32bppRgb);
        using var canvas = Graphics.FromImage(result);
        using var edges = new ImageAttributes();
        edges.SetWrapMode(WrapMode.TileFlipXY);
        canvas.InterpolationMode = InterpolationMode.HighQualityBicubic;
        canvas.PixelOffsetMode = PixelOffsetMode.Half;
        canvas.DrawImage(source, new Rectangle(Point.Empty, size),
            0, 0, source.Width, source.Height, GraphicsUnit.Pixel, edges);
        return result;
    }

    public void Paint(nint handle, Rectangle bounds)
    {
        using var canvas = Graphics.FromHwnd(handle);
        canvas.CompositingMode = CompositingMode.SourceCopy;
        canvas.DrawImageUnscaled(blurred, screen.X - bounds.X, screen.Y - bounds.Y);
    }

    public void Dispose() => blurred.Dispose();

    [DllImport("user32.dll", ExactSpelling = true, CharSet = CharSet.Unicode)]
    private static extern bool SystemParametersInfoW(uint action, uint size, StringBuilder value, uint flags);
}
