namespace PewView.Core;

public enum SupportedThumbnailKind
{
    Unknown = 0,
    Pdf = 1,
    Xml = 2,
    Html = 3
}

public static class ThumbnailKindDetector
{
    public static SupportedThumbnailKind Detect(string filePath)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(filePath);

        var extension = Path.GetExtension(filePath);
        if (string.Equals(extension, ".pdf", StringComparison.OrdinalIgnoreCase))
        {
            return SupportedThumbnailKind.Pdf;
        }

        if (string.Equals(extension, ".xml", StringComparison.OrdinalIgnoreCase))
        {
            return SupportedThumbnailKind.Xml;
        }

        if (string.Equals(extension, ".html", StringComparison.OrdinalIgnoreCase)
            || string.Equals(extension, ".htm", StringComparison.OrdinalIgnoreCase))
        {
            return SupportedThumbnailKind.Html;
        }

        return DetectFromFileContent(filePath);
    }

    public static SupportedThumbnailKind DetectFromFileContent(string filePath)
    {
        if (!File.Exists(filePath))
        {
            return SupportedThumbnailKind.Unknown;
        }

        var buffer = new byte[512];
        int bytesRead;
        using (var stream = File.OpenRead(filePath))
        {
            bytesRead = stream.Read(buffer, 0, buffer.Length);
        }

        if (bytesRead == 0)
        {
            return SupportedThumbnailKind.Unknown;
        }

        // Check for "%PDF-" within the first few bytes
        var asciiPrefix = System.Text.Encoding.ASCII.GetString(buffer, 0, bytesRead);
        if (asciiPrefix.TrimStart().StartsWith("%PDF-", StringComparison.Ordinal))
        {
            return SupportedThumbnailKind.Pdf;
        }

        // Check for HTML or XML opening '<' after optional BOM/whitespace (UTF-8 or UTF-16)
        string textPrefix;
        if (bytesRead >= 2 && buffer[0] == 0xFF && buffer[1] == 0xFE)
        {
            textPrefix = System.Text.Encoding.Unicode.GetString(buffer, 2, bytesRead - 2);
        }
        else if (bytesRead >= 2 && buffer[0] == 0xFE && buffer[1] == 0xFF)
        {
            textPrefix = System.Text.Encoding.BigEndianUnicode.GetString(buffer, 2, bytesRead - 2);
        }
        else
        {
            var start = (bytesRead >= 3 && buffer[0] == 0xEF && buffer[1] == 0xBB && buffer[2] == 0xBF) ? 3 : 0;
            textPrefix = System.Text.Encoding.UTF8.GetString(buffer, start, bytesRead - start);
        }

        var trimmed = textPrefix.TrimStart();
        if (trimmed.StartsWith("<!doctype html", StringComparison.OrdinalIgnoreCase)
            || trimmed.StartsWith("<html", StringComparison.OrdinalIgnoreCase))
        {
            return SupportedThumbnailKind.Html;
        }

        if (trimmed.StartsWith("<?xml", StringComparison.OrdinalIgnoreCase)
            || trimmed.StartsWith('<'))
        {
            return SupportedThumbnailKind.Xml;
        }

        return SupportedThumbnailKind.Unknown;
    }
}
