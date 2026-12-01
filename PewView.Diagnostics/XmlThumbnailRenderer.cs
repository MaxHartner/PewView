using PewView.Core;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;

namespace PewView.Diagnostics;

public sealed class XmlThumbnailRenderer
{
    private static readonly Color CardTopColor = Color.FromArgb(24, 32, 48);
    private static readonly Color CardBottomColor = Color.FromArgb(15, 23, 42);
    private static readonly Color CardBorderColor = Color.FromArgb(51, 65, 85);
    private static readonly Color HeaderFillColor = Color.FromArgb(30, 41, 59);
    private static readonly Color BadgeStartColor = Color.FromArgb(249, 115, 22);
    private static readonly Color BadgeEndColor = Color.FromArgb(234, 88, 12);
    private static readonly Color BracketColor = Color.FromArgb(124, 142, 166);
    private static readonly Color CommentColor = Color.FromArgb(148, 163, 184);
    private static readonly Color DeclarationColor = Color.FromArgb(192, 132, 252);
    private static readonly Color CloseRootColor = Color.FromArgb(217, 155, 38);

    private static readonly Color[] TagPalette =
    [
        Color.FromArgb(251, 191, 36), // 0: Root - amber gold
        Color.FromArgb(56, 189, 248), // 1: Child 1 - sky cyan
        Color.FromArgb(52, 211, 153), // 2: Child 2 - emerald mint
        Color.FromArgb(251, 113, 133) // 3: Child 3 - coral rose
    ];

    public Bitmap Render(string filePath, int requestedSize)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(filePath);
        if (!File.Exists(filePath))
        {
            throw new FileNotFoundException("The XML file could not be found.", filePath);
        }

        var size = Math.Clamp(requestedSize, 32, 1024);
        var maxInnerTags = size < 110 ? 2 : 3;
        var model = XmlPreviewBuilder.BuildFromFile(filePath, maxInnerTags);
        return RenderModel(model, size);
    }

    public Bitmap RenderModel(XmlPreviewModel model, int size)
    {
        var result = new Bitmap(size, size, PixelFormat.Format32bppArgb);
        using var g = Graphics.FromImage(result);
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.PixelOffsetMode = PixelOffsetMode.HighQuality;
        g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
        g.Clear(Color.Transparent);

        var cardW = size * 0.90f;
        var cardH = size * 0.92f;
        var cardX = (size - cardW) / 2f;
        var cardY = (size - cardH) / 2f;
        var radius = Math.Max(3f, size * 0.08f);

        using var cardPath = CreateRoundedRectPath(cardX, cardY, cardW, cardH, radius);
        using (var bgBrush = new LinearGradientBrush(
            new PointF(cardX, cardY),
            new PointF(cardX, cardY + cardH),
            CardTopColor,
            CardBottomColor))
        {
            g.FillPath(bgBrush, cardPath);
        }

        var headerH = cardH * 0.22f;
        DrawHeader(g, cardPath, cardX, cardY, cardW, headerH, size);

        using (var borderPen = new Pen(CardBorderColor, Math.Max(1f, size * 0.014f)))
        {
            g.DrawPath(borderPen, cardPath);
        }

        var bodyRect = new RectangleF(
            cardX + cardW * 0.08f,
            cardY + headerH + cardH * 0.06f,
            cardW * 0.84f,
            cardH - headerH - cardH * 0.12f);

        if (size < 64)
        {
            DrawCompactSyntaxBars(g, model, bodyRect);
        }
        else
        {
            DrawSyntaxLines(g, model, bodyRect);
        }

        return result;
    }

    private static void DrawHeader(
        Graphics g,
        GraphicsPath cardPath,
        float cardX,
        float cardY,
        float cardW,
        float headerH,
        int size)
    {
        var state = g.Save();
        g.SetClip(cardPath);
        using (var headerBrush = new SolidBrush(HeaderFillColor))
        {
            g.FillRectangle(headerBrush, cardX, cardY, cardW, headerH);
        }

        using (var dividerPen = new Pen(CardBorderColor, Math.Max(1f, size * 0.01f)))
        {
            g.DrawLine(dividerPen, cardX, cardY + headerH, cardX + cardW, cardY + headerH);
        }
        g.Restore(state);

        // XML pill badge
        var pillH = headerH * 0.62f;
        var pillW = Math.Max(pillH * 1.9f, cardW * 0.28f);
        var pillX = cardX + cardW * 0.08f;
        var pillY = cardY + (headerH - pillH) / 2f;
        using var pillPath = CreateRoundedRectPath(pillX, pillY, pillW, pillH, Math.Max(2f, pillH * 0.28f));
        using (var pillBrush = new LinearGradientBrush(
            new PointF(pillX, pillY),
            new PointF(pillX + pillW, pillY + pillH),
            BadgeStartColor,
            BadgeEndColor))
        {
            g.FillPath(pillBrush, pillPath);
        }

        if (size >= 64)
        {
            using var badgeFont = new Font("Segoe UI", pillH * 0.62f, FontStyle.Bold, GraphicsUnit.Pixel);
            using var sf = new StringFormat(StringFormat.GenericTypographic)
            {
                Alignment = StringAlignment.Center,
                LineAlignment = StringAlignment.Center
            };
            g.DrawString("XML", badgeFont, Brushes.White, new RectangleF(pillX, pillY, pillW, pillH), sf);
        }

        // Subtle </> hint on the right side of header
        if (size >= 80)
        {
            using var glyphFont = new Font("Consolas", pillH * 0.60f, FontStyle.Bold, GraphicsUnit.Pixel);
            using var glyphBrush = new SolidBrush(BracketColor);
            using var sf = new StringFormat { Alignment = StringAlignment.Far, LineAlignment = StringAlignment.Center };
            g.DrawString("</>", glyphFont, glyphBrush,
                new RectangleF(cardX, cardY, cardW - cardW * 0.08f, headerH), sf);
        }
    }

    private static void DrawCompactSyntaxBars(Graphics g, XmlPreviewModel model, RectangleF bodyRect)
    {
        var count = Math.Clamp(model.Lines.Count, 2, 4);
        var rowH = bodyRect.Height / count;
        var barH = Math.Max(2f, rowH * 0.45f);
        for (var i = 0; i < count; i++)
        {
            var line = i < model.Lines.Count ? model.Lines[i] : model.Lines[^1];
            var indent = line.IndentLevel * (bodyRect.Width * 0.14f);
            var barW = Math.Max(bodyRect.Width * 0.28f, bodyRect.Width * (0.78f - line.IndentLevel * 0.14f));
            var y = bodyRect.Y + i * rowH + (rowH - barH) / 2f;
            var color = GetTagColor(line);
            using var brush = new SolidBrush(color);
            using var barPath = CreateRoundedRectPath(bodyRect.X + indent, y, Math.Min(barW, bodyRect.Width - indent), barH, barH / 2f);
            g.FillPath(brush, barPath);
        }
    }

    private static void DrawSyntaxLines(Graphics g, XmlPreviewModel model, RectangleF bodyRect)
    {
        var lines = model.Lines;
        var lineCount = lines.Count;
        var baseFontSize = Math.Min(
            bodyRect.Height / (Math.Max(lineCount, 2.6f) * 1.45f),
            bodyRect.Height * 0.26f);

        using var sf = new StringFormat(StringFormat.GenericTypographic)
        {
            FormatFlags = StringFormatFlags.MeasureTrailingSpaces | StringFormatFlags.NoWrap
        };

        var fontSize = FitFontSize(g, lines, bodyRect.Width * 0.96f, baseFontSize, sf);
        using var font = CreateMonospaceFont(fontSize);

        var lineHeight = fontSize * 1.42f;
        var totalHeight = lineHeight * lineCount;
        var startY = bodyRect.Y + Math.Max(0f, (bodyRect.Height - totalHeight) / 2f);
        var indentUnit = g.MeasureString("  ", font, 1000, sf).Width;

        for (var i = 0; i < lineCount; i++)
        {
            var line = lines[i];
            var x = bodyRect.X + line.IndentLevel * indentUnit;
            var y = startY + i * lineHeight;

            if (model.IsEmpty && lineCount == 1)
            {
                var width = g.MeasureString(line.Text, font, 1000, sf).Width;
                x = bodyRect.X + Math.Max(0f, (bodyRect.Width - width) / 2f);
            }

            DrawHighlightedLine(g, line, font, x, y, sf);
        }
    }

    private static float FitFontSize(
        Graphics g,
        IReadOnlyList<XmlPreviewLine> lines,
        float maxWidth,
        float startingSize,
        StringFormat sf)
    {
        var size = startingSize;
        var minSize = Math.Max(6.5f, startingSize * 0.42f);

        while (size > minSize)
        {
            using var font = CreateMonospaceFont(size);
            var indentUnit = g.MeasureString("  ", font, 1000, sf).Width;
            var fitsAll = true;

            foreach (var line in lines)
            {
                var width = line.IndentLevel * indentUnit + MeasureHighlightedLineWidth(g, line, font, sf);
                if (width > maxWidth)
                {
                    fitsAll = false;
                    break;
                }
            }

            if (fitsAll)
            {
                return size;
            }

            size -= 0.75f;
        }

        return minSize;
    }

    private static float MeasureHighlightedLineWidth(Graphics g, XmlPreviewLine line, Font font, StringFormat sf) =>
        line.Kind switch
        {
            XmlPreviewLineKind.OpenTag =>
                g.MeasureString("<", font, 1000, sf).Width +
                g.MeasureString(line.Text, font, 1000, sf).Width +
                g.MeasureString(">", font, 1000, sf).Width,
            XmlPreviewLineKind.CloseTag =>
                g.MeasureString("</", font, 1000, sf).Width +
                g.MeasureString(line.Text, font, 1000, sf).Width +
                g.MeasureString(">", font, 1000, sf).Width,
            XmlPreviewLineKind.SelfClosingTag =>
                g.MeasureString("<", font, 1000, sf).Width +
                g.MeasureString(line.Text, font, 1000, sf).Width +
                g.MeasureString("/>", font, 1000, sf).Width,
            _ => g.MeasureString(line.Text, font, 1000, sf).Width
        };

    private static void DrawHighlightedLine(
        Graphics g,
        XmlPreviewLine line,
        Font font,
        float startX,
        float y,
        StringFormat sf)
    {
        var x = startX;
        switch (line.Kind)
        {
            case XmlPreviewLineKind.OpenTag:
                x = DrawSegment(g, "<", font, BracketColor, x, y, sf);
                x = DrawSegment(g, line.Text, font, GetTagColor(line), x, y, sf);
                DrawSegment(g, ">", font, BracketColor, x, y, sf);
                break;

            case XmlPreviewLineKind.CloseTag:
                x = DrawSegment(g, "</", font, BracketColor, x, y, sf);
                x = DrawSegment(g, line.Text, font, CloseRootColor, x, y, sf);
                DrawSegment(g, ">", font, BracketColor, x, y, sf);
                break;

            case XmlPreviewLineKind.SelfClosingTag:
                x = DrawSegment(g, "<", font, BracketColor, x, y, sf);
                x = DrawSegment(g, line.Text, font, GetTagColor(line), x, y, sf);
                DrawSegment(g, "/>", font, BracketColor, x, y, sf);
                break;

            case XmlPreviewLineKind.Declaration:
                DrawSegment(g, line.Text, font, DeclarationColor, x, y, sf);
                break;

            case XmlPreviewLineKind.Comment:
                DrawSegment(g, line.Text, font, CommentColor, x, y, sf);
                break;
        }
    }

    private static float DrawSegment(
        Graphics g,
        string text,
        Font font,
        Color color,
        float x,
        float y,
        StringFormat sf)
    {
        using var brush = new SolidBrush(color);
        g.DrawString(text, font, brush, x, y, sf);
        return x + g.MeasureString(text, font, 1000, sf).Width;
    }

    private static Color GetTagColor(XmlPreviewLine line)
    {
        if (line.Kind == XmlPreviewLineKind.Comment)
        {
            return CommentColor;
        }

        if (line.Kind == XmlPreviewLineKind.Declaration)
        {
            return DeclarationColor;
        }

        if (line.Kind == XmlPreviewLineKind.CloseTag)
        {
            return CloseRootColor;
        }

        return TagPalette[Math.Abs(line.ColorIndex) % TagPalette.Length];
    }

    private static Font CreateMonospaceFont(float pixelSize)
    {
        try
        {
            return new Font("Consolas", pixelSize, FontStyle.Bold, GraphicsUnit.Pixel);
        }
        catch
        {
            return new Font(FontFamily.GenericMonospace, pixelSize, FontStyle.Bold, GraphicsUnit.Pixel);
        }
    }

    private static GraphicsPath CreateRoundedRectPath(float x, float y, float w, float h, float r)
    {
        var path = new GraphicsPath();
        var d = Math.Min(r * 2f, Math.Min(w, h));
        path.AddArc(x, y, d, d, 180, 90);
        path.AddArc(x + w - d, y, d, d, 270, 90);
        path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
        path.AddArc(x, y + h - d, d, d, 90, 90);
        path.CloseFigure();
        return path;
    }
}
