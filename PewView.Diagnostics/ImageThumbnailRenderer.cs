using ImageMagick;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

namespace PewView.Diagnostics;

public sealed class ImageThumbnailRenderer
{
    private static readonly object MagickInitLock = new();
    private static bool _magickConfigured;

    private static readonly HashSet<string> FastGdiExtensions = new(StringComparer.OrdinalIgnoreCase)
    {
        ".png", ".jpg", ".jpeg", ".jpe", ".jfif", ".bmp", ".dib", ".gif", ".tif", ".tiff"
    };

    public Bitmap Render(string filePath, int requestedSize)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(filePath);
        if (!File.Exists(filePath))
        {
            throw new FileNotFoundException("The image file could not be found.", filePath);
        }

        var size = Math.Clamp(requestedSize, 32, 1024);
        var ext = Path.GetExtension(filePath);

        if (FastGdiExtensions.Contains(ext))
        {
            try
            {
                return RenderWithGdi(filePath, size);
            }
            catch
            {
                // Fall back to Magick.NET for CMYK JPEGs, non-standard encodings, or misnamed files.
            }
        }

        return RenderWithMagick(filePath, size, ext);
    }

    private static Bitmap RenderWithGdi(string filePath, int size)
    {
        using var image = Image.FromFile(filePath, useEmbeddedColorManagement: false);
        ApplyExifOrientation(image);
        return ComposeFitted(image, size);
    }

    private static Bitmap RenderWithMagick(string filePath, int size, string ext)
    {
        EnsureMagickResourceLimits();

        var settings = new MagickReadSettings();
        if (string.Equals(ext, ".jpg", StringComparison.OrdinalIgnoreCase)
            || string.Equals(ext, ".jpeg", StringComparison.OrdinalIgnoreCase))
        {
            settings.SetDefine(MagickFormat.Jpeg, "size", $"{size * 2}x{size * 2}");
        }
        else if (string.Equals(ext, ".svg", StringComparison.OrdinalIgnoreCase)
            || string.Equals(ext, ".svgz", StringComparison.OrdinalIgnoreCase))
        {
            settings.BackgroundColor = MagickColors.Transparent;
            settings.Density = new Density(144);
        }

        IMagickImage<byte> selectedFrame;
        MagickImageCollection? collection = null;
        try
        {
            if (string.Equals(ext, ".ico", StringComparison.OrdinalIgnoreCase)
                || string.Equals(ext, ".cur", StringComparison.OrdinalIgnoreCase))
            {
                collection = new MagickImageCollection();
                collection.Read(filePath, settings);
                selectedFrame = collection
                    .OrderByDescending(f => (long)f.Width * f.Height)
                    .First();
            }
            else
            {
                // Read only frame [0] for animated GIF/WebP/JXL or multi-layer PSD/TIFF to minimize RAM.
                var single = new MagickImage();
                try
                {
                    single.Read($"{filePath}[0]", settings);
                }
                catch
                {
                    single.Read(filePath, settings);
                }
                selectedFrame = single;
            }

            selectedFrame.AutoOrient();
            if (selectedFrame.Width > size || selectedFrame.Height > size)
            {
                selectedFrame.Thumbnail((uint)size, (uint)size);
            }

            using var bitmap = MagickToBitmap(selectedFrame);
            if (selectedFrame is not null && collection is null)
            {
                selectedFrame.Dispose();
            }

            return ComposeFitted(bitmap, size);
        }
        finally
        {
            collection?.Dispose();
        }
    }

    private static void EnsureMagickResourceLimits()
    {
        if (_magickConfigured)
        {
            return;
        }

        lock (MagickInitLock)
        {
            if (_magickConfigured)
            {
                return;
            }

            ResourceLimits.Memory = 128UL * 1024 * 1024;
            ResourceLimits.MaxMemoryRequest = 64UL * 1024 * 1024;
            _magickConfigured = true;
        }
    }

    private static Bitmap MagickToBitmap(IMagickImage<byte> image)
    {
        var width = (int)Math.Max(1u, image.Width);
        var height = (int)Math.Max(1u, image.Height);
        var bgra = image.GetPixelsUnsafe().ToByteArray(PixelMapping.BGRA)
            ?? throw new InvalidOperationException("Failed to extract image pixels.");

        var bitmap = new Bitmap(width, height, PixelFormat.Format32bppArgb);
        var rect = new Rectangle(0, 0, width, height);
        var data = bitmap.LockBits(rect, ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
        try
        {
            var rowBytes = width * 4;
            for (var y = 0; y < height; y++)
            {
                var destRow = IntPtr.Add(data.Scan0, y * data.Stride);
                Marshal.Copy(bgra, y * rowBytes, destRow, rowBytes);
            }
        }
        finally
        {
            bitmap.UnlockBits(data);
        }

        return bitmap;
    }

    private static Bitmap ComposeFitted(Image source, int size)
    {
        var result = new Bitmap(size, size, PixelFormat.Format32bppPArgb);
        using var g = Graphics.FromImage(result);
        g.SmoothingMode = SmoothingMode.HighQuality;
        g.InterpolationMode = InterpolationMode.HighQualityBicubic;
        g.PixelOffsetMode = PixelOffsetMode.HighQuality;
        g.Clear(Color.Transparent);

        var scale = Math.Min((double)size / Math.Max(1, source.Width), (double)size / Math.Max(1, source.Height));
        var targetW = Math.Max(1, (int)Math.Round(source.Width * scale));
        var targetH = Math.Max(1, (int)Math.Round(source.Height * scale));
        var x = (size - targetW) / 2;
        var y = (size - targetH) / 2;

        g.DrawImage(source, x, y, targetW, targetH);
        return result;
    }

    private static void ApplyExifOrientation(Image image)
    {
        const int orientationTag = 0x0112;
        if (!image.PropertyIdList.Contains(orientationTag))
        {
            return;
        }

        var prop = image.GetPropertyItem(orientationTag);
        if (prop?.Value is null || prop.Value.Length < 2)
        {
            return;
        }

        var orientation = BitConverter.ToUInt16(prop.Value, 0);
        var flip = orientation switch
        {
            2 => RotateFlipType.RotateNoneFlipX,
            3 => RotateFlipType.Rotate180FlipNone,
            4 => RotateFlipType.Rotate180FlipX,
            5 => RotateFlipType.Rotate90FlipX,
            6 => RotateFlipType.Rotate90FlipNone,
            7 => RotateFlipType.Rotate270FlipX,
            8 => RotateFlipType.Rotate270FlipNone,
            _ => RotateFlipType.RotateNoneFlipNone
        };

        if (flip != RotateFlipType.RotateNoneFlipNone)
        {
            image.RotateFlip(flip);
        }
    }
}
