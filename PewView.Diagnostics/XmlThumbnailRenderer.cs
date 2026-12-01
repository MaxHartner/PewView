using PewView.Core;
using System.Drawing;

namespace PewView.Diagnostics;

public sealed class XmlThumbnailRenderer
{
    private static readonly CodeCardTheme XmlTheme = new(
        BadgeText: "XML",
        HeaderGlyph: "</>",
        CardTopColor: Color.FromArgb(24, 32, 48),
        CardBottomColor: Color.FromArgb(15, 23, 42),
        CardBorderColor: Color.FromArgb(51, 65, 85),
        HeaderFillColor: Color.FromArgb(30, 41, 59),
        BadgeStartColor: Color.FromArgb(249, 115, 22),
        BadgeEndColor: Color.FromArgb(234, 88, 12),
        BracketColor: Color.FromArgb(124, 142, 166),
        CommentColor: Color.FromArgb(148, 163, 184),
        DeclarationColor: Color.FromArgb(192, 132, 252),
        CloseRootColor: Color.FromArgb(217, 155, 38),
        HeadlineColor: Color.FromArgb(241, 245, 249),
        TagPalette:
        [
            Color.FromArgb(251, 191, 36), // 0: Root - amber gold
            Color.FromArgb(56, 189, 248), // 1: Child 1 - sky cyan
            Color.FromArgb(52, 211, 153), // 2: Child 2 - emerald mint
            Color.FromArgb(251, 113, 133) // 3: Child 3 - coral rose
        ]);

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
        return CodeCardThumbnailRenderer.Render(XmlTheme, model.Lines, model.IsEmpty, headline: null, size);
    }
}
