using PdfiumViewer;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;

namespace PewView.Diagnostics;

public sealed class PdfThumbnailRenderer
{
    private static readonly Color CrimsonAccent = Color.FromArgb(220, 38, 38);
    private static readonly Color CrimsonDark = Color.FromArgb(185, 28, 28);
    private static readonly Color HeaderTint = Color.FromArgb(254, 242, 242);
    private static readonly Color HeaderDivider = Color.FromArgb(254, 202, 202);
    private static readonly Color MutedLabel = Color.FromArgb(153, 27, 27);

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
        var result = new Bitmap(size, size, PixelFormat.Format32bppPArgb);
        using var g = Graphics.FromImage(result);
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.InterpolationMode = InterpolationMode.HighQualityBicubic;
        g.PixelOffsetMode = PixelOffsetMode.HighQuality;
        g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
        g.Clear(Color.Transparent);

        var headerRatio = 0.16f;
        var margin = Math.Max(2f, size * 0.04f);
        var maxCardW = size - margin * 2f;
        var maxCardH = size - margin * 2f;

        // Fit card nicely to page aspect ratio plus the slim PDF header bar
        var pageAspect = (float)page.Width / Math.Max(1, page.Height);
        var cardW = maxCardW;
        var headerH = Math.Max(7f, maxCardH * headerRatio);
        var bodyH = cardW / pageAspect;
        if (headerH + bodyH > maxCardH)
        {
            bodyH = maxCardH - headerH;
            cardW = Math.Max(size * 0.42f, bodyH * pageAspect);
            if (cardW > maxCardW)
            {
                cardW = maxCardW;
            }
        }

        var cardH = headerH + bodyH;
        var cardX = (size - cardW) / 2f;
        var cardY = (size - cardH) / 2f;
        var radius = Math.Max(3f, size * 0.055f);

        using var cardPath = CodeCardThumbnailRenderer.CreateRoundedRectPath(cardX, cardY, cardW, cardH, radius);
        using (var paperBrush = new SolidBrush(Color.White))
        {
            g.FillPath(paperBrush, cardPath);
        }

        var state = g.Save();
        g.SetClip(cardPath);

        // Header bar identifying PDF clearly without overlapping page 1 content
        using (var headerBrush = new SolidBrush(HeaderTint))
        {
            g.FillRectangle(headerBrush, cardX, cardY, cardW, headerH);
        }

        var pageRect = new RectangleF(cardX + 1f, cardY + headerH, cardW - 2f, bodyH - 1f);
        g.DrawImage(page, pageRect);

        using (var dividerPen = new Pen(HeaderDivider, Math.Max(1f, size * 0.008f)))
        {
            g.DrawLine(dividerPen, cardX, cardY + headerH, cardX + cardW, cardY + headerH);
        }

        g.Restore(state);

        // Crimson PDF badge pill inside header
        var pillH = headerH * 0.68f;
        var pillW = Math.Max(pillH * 2.1f, cardW * 0.28f);
        var pillX = cardX + Math.Max(3f, cardW * 0.06f);
        var pillY = cardY + (headerH - pillH) / 2f;
        using var pillPath = CodeCardThumbnailRenderer.CreateRoundedRectPath(pillX, pillY, pillW, pillH, Math.Max(2f, pillH * 0.26f));
        using (var pillBrush = new LinearGradientBrush(
            new PointF(pillX, pillY),
            new PointF(pillX + pillW, pillY + pillH),
            CrimsonAccent,
            CrimsonDark))
        {
            g.FillPath(pillBrush, pillPath);
        }

        if (size >= 64)
        {
            using var font = new Font("Segoe UI", pillH * 0.62f, FontStyle.Bold, GraphicsUnit.Pixel);
            using var sf = new StringFormat(StringFormat.GenericTypographic)
            {
                Alignment = StringAlignment.Center,
                LineAlignment = StringAlignment.Center
            };
            g.DrawString("PDF", font, Brushes.White, new RectangleF(pillX, pillY, pillW, pillH), sf);
        }

        if (size >= 96 && cardW >= size * 0.52f)
        {
            using var pageFont = new Font("Segoe UI", pillH * 0.56f, FontStyle.Bold, GraphicsUnit.Pixel);
            using var pageBrush = new SolidBrush(MutedLabel);
            using var sf = new StringFormat { Alignment = StringAlignment.Far, LineAlignment = StringAlignment.Center };
            g.DrawString("p.1", pageFont, pageBrush,
                new RectangleF(cardX, cardY, cardW - Math.Max(4f, cardW * 0.06f), headerH), sf);
        }

        // Distinct crimson outer border so PDFs never blend in as plain images
        var borderWidth = Math.Max(1.5f, size * 0.018f);
        using (var borderPen = new Pen(CrimsonAccent, borderWidth))
        {
            g.DrawPath(borderPen, cardPath);
        }

        return result;
    }
}
