using PdfiumViewer;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;

namespace PewView.Diagnostics;

public sealed class PdfThumbnailRenderer
{
    public Bitmap Render(string filePath, int requestedSize)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(filePath);
        if (!File.Exists(filePath))
        {
            throw new FileNotFoundException("The PDF file could not be found.", filePath);
        }

        var size = Math.Clamp(requestedSize, 32, 1024);
        using var document = PdfDocument.Load(filePath);
        using var page = document.Render(0, size, size, PdfRenderFlags.Annotations);
        return Compose(page, size);
    }

    private static Bitmap Compose(Image page, int size)
    {
        var result = new Bitmap(size, size, PixelFormat.Format32bppArgb);
        using var graphics = Graphics.FromImage(result);
        graphics.SmoothingMode = SmoothingMode.HighQuality;
        graphics.InterpolationMode = InterpolationMode.HighQualityBicubic;
        graphics.Clear(Color.Transparent);

        var target = new Rectangle(0, 0, size, size);
        var scale = Math.Min((double)target.Width / page.Width, (double)target.Height / page.Height);
        var pageSize = new Size((int)(page.Width * scale), (int)(page.Height * scale));
        var pageBounds = new Rectangle(
            target.X + (target.Width - pageSize.Width) / 2,
            target.Y + (target.Height - pageSize.Height) / 2,
            pageSize.Width,
            pageSize.Height);

        graphics.DrawImage(page, pageBounds);
        return result;
    }
}
