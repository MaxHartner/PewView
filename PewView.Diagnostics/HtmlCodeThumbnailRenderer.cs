using PewView.Core;
using System.Drawing;

namespace PewView.Diagnostics;

public sealed class HtmlCodeThumbnailRenderer
{
    public static readonly CodeCardTheme HtmlTheme = new(
        BadgeText: "HTML",
        HeaderGlyph: "< >",
        CardTopColor: Color.FromArgb(35, 29, 54),
        CardBottomColor: Color.FromArgb(19, 17, 34),
        CardBorderColor: Color.FromArgb(88, 76, 122),
        HeaderFillColor: Color.FromArgb(44, 36, 68),
        BadgeStartColor: Color.FromArgb(227, 79, 38),
        BadgeEndColor: Color.FromArgb(220, 38, 38),
        BracketColor: Color.FromArgb(156, 146, 184),
        CommentColor: Color.FromArgb(167, 159, 194),
        DeclarationColor: Color.FromArgb(244, 114, 182),
        CloseRootColor: Color.FromArgb(239, 108, 87),
        HeadlineColor: Color.FromArgb(248, 250, 252),
        TagPalette:
        [
            Color.FromArgb(248, 113, 113), // 0: Root <html> - coral red
            Color.FromArgb(56, 189, 248),  // 1: Child 1 - sky cyan
            Color.FromArgb(251, 191, 36),  // 2: Child 2 - warm amber
            Color.FromArgb(74, 222, 128)   // 3: Child 3 - mint green
        ]);

    public Bitmap Render(string filePath, int requestedSize)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(filePath);
        if (!File.Exists(filePath))
        {
            throw new FileNotFoundException("The HTML file could not be found.", filePath);
        }

        var size = Math.Clamp(requestedSize, 32, 1024);
        var maxInnerTags = size < 110 ? 2 : 3;
        var model = HtmlPreviewBuilder.BuildFromFile(filePath, maxInnerTags);
        return CodeCardThumbnailRenderer.Render(HtmlTheme, model.Lines, model.IsEmpty, model.PageTitle, size);
    }
}
