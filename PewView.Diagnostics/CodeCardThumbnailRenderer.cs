using PewView.Core;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;

namespace PewView.Diagnostics;

public sealed record CodeCardTheme(
    string BadgeText,
    string HeaderGlyph,
    Color CardTopColor,
    Color CardBottomColor,
    Color CardBorderColor,
    Color HeaderFillColor,
    Color BadgeStartColor,
    Color BadgeEndColor,
    Color BracketColor,
    Color CommentColor,
    Color DeclarationColor,
    Color CloseRootColor,
    Color HeadlineColor,
    Color[] TagPalette);

public static class CodeCardThumbnailRenderer
{
    public static Bitmap Render(
        CodeCardTheme theme,
        IReadOnlyList<XmlPreviewLine> lines,
        bool isEmpty,
        string? headline,
        int size)
    {
        var result = new Bitmap(size, size, PixelFormat.Format32bppPArgb);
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
            theme.CardTopColor,
            theme.CardBottomColor))
        {
            g.FillPath(bgBrush, cardPath);
        }

        var headerH = cardH * 0.22f;
        DrawHeader(g, theme, cardPath, cardX, cardY, cardW, headerH, size);

        using (var borderPen = new Pen(theme.CardBorderColor, Math.Max(1f, size * 0.014f)))
        {
            g.DrawPath(borderPen, cardPath);
        }

        var bodyRect = new RectangleF(
            cardX + cardW * 0.08f,
            cardY + headerH + cardH * 0.05f,
            cardW * 0.84f,
            cardH - headerH - cardH * 0.10f);

        if (size < 64)
        {
            DrawCompactSyntaxBars(g, theme, lines, bodyRect);
        }
        else
        {
            DrawBody(g, theme, lines, isEmpty, headline, bodyRect);
        }

        return result;
    }

    public static void DrawHeader(
        Graphics g,
        CodeCardTheme theme,
        GraphicsPath cardPath,
        float cardX,
        float cardY,
        float cardW,
        float headerH,
        int size)
    {
        var state = g.Save();
        g.SetClip(cardPath);
        using (var headerBrush = new SolidBrush(theme.HeaderFillColor))
        {
            g.FillRectangle(headerBrush, cardX, cardY, cardW, headerH);
        }

        using (var dividerPen = new Pen(theme.CardBorderColor, Math.Max(1f, size * 0.01f)))
        {
            g.DrawLine(dividerPen, cardX, cardY + headerH, cardX + cardW, cardY + headerH);
        }
        g.Restore(state);

        var pillH = headerH * 0.62f;
        var pillW = Math.Max(pillH * (theme.BadgeText.Length > 3 ? 2.25f : 1.9f), cardW * (theme.BadgeText.Length > 3 ? 0.34f : 0.28f));
        var pillX = cardX + cardW * 0.08f;
        var pillY = cardY + (headerH - pillH) / 2f;
        using var pillPath = CreateRoundedRectPath(pillX, pillY, pillW, pillH, Math.Max(2f, pillH * 0.28f));
        using (var pillBrush = new LinearGradientBrush(
            new PointF(pillX, pillY),
            new PointF(pillX + pillW, pillY + pillH),
            theme.BadgeStartColor,
            theme.BadgeEndColor))
        {
            g.FillPath(pillBrush, pillPath);
        }

        if (size >= 64)
        {
            using var badgeFont = new Font("Segoe UI", pillH * 0.58f, FontStyle.Bold, GraphicsUnit.Pixel);
            using var sf = new StringFormat(StringFormat.GenericTypographic)
            {
                Alignment = StringAlignment.Center,
                LineAlignment = StringAlignment.Center
            };
            g.DrawString(theme.BadgeText, badgeFont, Brushes.White, new RectangleF(pillX, pillY, pillW, pillH), sf);
        }

        if (size >= 80 && !string.IsNullOrEmpty(theme.HeaderGlyph))
        {
            using var glyphFont = new Font("Consolas", pillH * 0.58f, FontStyle.Bold, GraphicsUnit.Pixel);
            using var glyphBrush = new SolidBrush(theme.BracketColor);
            using var sf = new StringFormat { Alignment = StringAlignment.Far, LineAlignment = StringAlignment.Center };
            g.DrawString(theme.HeaderGlyph, glyphFont, glyphBrush,
                new RectangleF(cardX, cardY, cardW - cardW * 0.08f, headerH), sf);
        }
    }

    public static GraphicsPath CreateRoundedRectPath(float x, float y, float w, float h, float r)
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

    private static void DrawCompactSyntaxBars(
        Graphics g,
        CodeCardTheme theme,
        IReadOnlyList<XmlPreviewLine> lines,
        RectangleF bodyRect)
    {
        var count = Math.Clamp(lines.Count, 2, 4);
        var rowH = bodyRect.Height / count;
        var barH = Math.Max(2f, rowH * 0.45f);
        for (var i = 0; i < count; i++)
        {
            var line = i < lines.Count ? lines[i] : lines[^1];
            var indent = line.IndentLevel * (bodyRect.Width * 0.14f);
            var barW = Math.Max(bodyRect.Width * 0.28f, bodyRect.Width * (0.78f - line.IndentLevel * 0.14f));
            var y = bodyRect.Y + i * rowH + (rowH - barH) / 2f;
            var color = GetTagColor(theme, line);
            using var brush = new SolidBrush(color);
            using var barPath = CreateRoundedRectPath(bodyRect.X + indent, y, Math.Min(barW, bodyRect.Width - indent), barH, barH / 2f);
            g.FillPath(brush, barPath);
        }
    }

    private static void DrawBody(
        Graphics g,
        CodeCardTheme theme,
        IReadOnlyList<XmlPreviewLine> lines,
        bool isEmpty,
        string? headline,
        RectangleF bodyRect)
    {
        var codeRect = bodyRect;
        if (!string.IsNullOrWhiteSpace(headline))
        {
            var headlineH = Math.Min(bodyRect.Height * 0.24f, bodyRect.Width * 0.18f);
            var pillRect = new RectangleF(bodyRect.X, bodyRect.Y, bodyRect.Width, headlineH);
            using (var headlineBg = CreateRoundedRectPath(pillRect.X, pillRect.Y, pillRect.Width, pillRect.Height, Math.Max(3f, headlineH * 0.24f)))
            using (var bgBrush = new SolidBrush(Color.FromArgb(32, 255, 255, 255)))
            {
                g.FillPath(bgBrush, headlineBg);
            }

            using (var titleFont = CreateUiBoldFont(headlineH * 0.56f))
            using (var titleBrush = new SolidBrush(theme.HeadlineColor))
            using (var titleFormat = new StringFormat
            {
                Alignment = StringAlignment.Near,
                LineAlignment = StringAlignment.Center,
                Trimming = StringTrimming.EllipsisCharacter,
                FormatFlags = StringFormatFlags.NoWrap
            })
            {
                var padded = new RectangleF(pillRect.X + headlineH * 0.26f, pillRect.Y, pillRect.Width - headlineH * 0.52f, pillRect.Height);
                g.DrawString(headline, titleFont, titleBrush, padded, titleFormat);
            }

            var gap = headlineH * 0.22f;
            codeRect = new RectangleF(
                bodyRect.X,
                bodyRect.Y + headlineH + gap,
                bodyRect.Width,
                Math.Max(12f, bodyRect.Height - headlineH - gap));
        }

        var lineCount = lines.Count;
        var baseFontSize = Math.Min(
            codeRect.Height / (Math.Max(lineCount, 2.6f) * 1.45f),
            codeRect.Height * 0.26f);

        using var sf = new StringFormat(StringFormat.GenericTypographic)
        {
            FormatFlags = StringFormatFlags.MeasureTrailingSpaces | StringFormatFlags.NoWrap
        };

        var fontSize = FitFontSize(g, lines, codeRect.Width * 0.96f, baseFontSize, sf);
        using var font = CreateMonospaceFont(fontSize);

        var lineHeight = fontSize * 1.42f;
        var totalHeight = lineHeight * lineCount;
        var startY = codeRect.Y + Math.Max(0f, (codeRect.Height - totalHeight) / 2f);
        var indentUnit = g.MeasureString("  ", font, 1000, sf).Width;

        for (var i = 0; i < lineCount; i++)
        {
            var line = lines[i];
            var x = codeRect.X + line.IndentLevel * indentUnit;
            var y = startY + i * lineHeight;

            if (isEmpty && lineCount == 1)
            {
                var width = g.MeasureString(line.Text, font, 1000, sf).Width;
                x = codeRect.X + Math.Max(0f, (codeRect.Width - width) / 2f);
            }

            DrawHighlightedLine(g, theme, line, font, x, y, sf);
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
        CodeCardTheme theme,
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
                x = DrawSegment(g, "<", font, theme.BracketColor, x, y, sf);
                x = DrawSegment(g, line.Text, font, GetTagColor(theme, line), x, y, sf);
                DrawSegment(g, ">", font, theme.BracketColor, x, y, sf);
                break;

            case XmlPreviewLineKind.CloseTag:
                x = DrawSegment(g, "</", font, theme.BracketColor, x, y, sf);
                x = DrawSegment(g, line.Text, font, theme.CloseRootColor, x, y, sf);
                DrawSegment(g, ">", font, theme.BracketColor, x, y, sf);
                break;

            case XmlPreviewLineKind.SelfClosingTag:
                x = DrawSegment(g, "<", font, theme.BracketColor, x, y, sf);
                x = DrawSegment(g, line.Text, font, GetTagColor(theme, line), x, y, sf);
                DrawSegment(g, "/>", font, theme.BracketColor, x, y, sf);
                break;

            case XmlPreviewLineKind.Declaration:
                DrawSegment(g, line.Text, font, theme.DeclarationColor, x, y, sf);
                break;

            case XmlPreviewLineKind.Comment:
                DrawSegment(g, line.Text, font, theme.CommentColor, x, y, sf);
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

    private static Color GetTagColor(CodeCardTheme theme, XmlPreviewLine line)
    {
        if (line.Kind == XmlPreviewLineKind.Comment)
        {
            return theme.CommentColor;
        }

        if (line.Kind == XmlPreviewLineKind.Declaration)
        {
            return theme.DeclarationColor;
        }

        if (line.Kind == XmlPreviewLineKind.CloseTag)
        {
            return theme.CloseRootColor;
        }

        return theme.TagPalette[Math.Abs(line.ColorIndex) % theme.TagPalette.Length];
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

    private static Font CreateUiBoldFont(float pixelSize)
    {
        try
        {
            return new Font("Segoe UI", pixelSize, FontStyle.Bold, GraphicsUnit.Pixel);
        }
        catch
        {
            return new Font(FontFamily.GenericSansSerif, pixelSize, FontStyle.Bold, GraphicsUnit.Pixel);
        }
    }
}
