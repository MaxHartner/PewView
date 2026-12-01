using System.Text;

namespace PewView.Core;

public enum SupportedThumbnailKind
{
    Unknown = 0,
    Pdf = 1,
    Xml = 2,
    Html = 3,
    Image = 4,
    Json = 5,
    Yaml = 6,
    Toml = 7,
    Markdown = 8,
    Css = 9,
    JavaScript = 10
}

public enum ImageCategory
{
    Raster = 0,
    Vector = 1,
    WebAnimated = 2,
    ModernHdr = 3
}

public static class ThumbnailKindDetector
{
    public static readonly IReadOnlySet<string> VectorImageExtensions = new HashSet<string>(StringComparer.OrdinalIgnoreCase)
    {
        ".svg", ".svgz"
    };

    public static readonly IReadOnlySet<string> WebAnimatedImageExtensions = new HashSet<string>(StringComparer.OrdinalIgnoreCase)
    {
        ".webp", ".gif"
    };

    public static readonly IReadOnlySet<string> ModernHdrImageExtensions = new HashSet<string>(StringComparer.OrdinalIgnoreCase)
    {
        ".jxl", ".avif", ".heic", ".heif", ".exr", ".hdr", ".dds"
    };

    public static ImageCategory DetectImageCategory(string filePath)
    {
        var extension = Path.GetExtension(filePath);
        if (string.IsNullOrEmpty(extension))
        {
            return ImageCategory.Raster;
        }

        if (VectorImageExtensions.Contains(extension))
        {
            return ImageCategory.Vector;
        }

        if (WebAnimatedImageExtensions.Contains(extension))
        {
            return ImageCategory.WebAnimated;
        }

        if (ModernHdrImageExtensions.Contains(extension))
        {
            return ImageCategory.ModernHdr;
        }

        return ImageCategory.Raster;
    }
    public static readonly IReadOnlySet<string> SupportedImageExtensions = new HashSet<string>(StringComparer.OrdinalIgnoreCase)
    {
        ".png", ".jpg", ".jpeg", ".jpe", ".jfif",
        ".webp", ".jxl", ".avif", ".heic", ".heif",
        ".svg", ".svgz", ".gif", ".bmp", ".dib",
        ".tif", ".tiff", ".ico", ".cur", ".tga",
        ".psd", ".dds", ".exr", ".hdr", ".qoi",
        ".ppm", ".pgm", ".pbm", ".pnm", ".pcx",
        ".xbm", ".xpm", ".wbmp"
    };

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

        if (string.Equals(extension, ".json", StringComparison.OrdinalIgnoreCase)
            || string.Equals(extension, ".jsonc", StringComparison.OrdinalIgnoreCase))
        {
            return SupportedThumbnailKind.Json;
        }

        if (string.Equals(extension, ".yaml", StringComparison.OrdinalIgnoreCase)
            || string.Equals(extension, ".yml", StringComparison.OrdinalIgnoreCase))
        {
            return SupportedThumbnailKind.Yaml;
        }

        if (string.Equals(extension, ".toml", StringComparison.OrdinalIgnoreCase))
        {
            return SupportedThumbnailKind.Toml;
        }

        if (string.Equals(extension, ".md", StringComparison.OrdinalIgnoreCase)
            || string.Equals(extension, ".markdown", StringComparison.OrdinalIgnoreCase))
        {
            return SupportedThumbnailKind.Markdown;
        }

        if (string.Equals(extension, ".css", StringComparison.OrdinalIgnoreCase))
        {
            return SupportedThumbnailKind.Css;
        }

        if (string.Equals(extension, ".js", StringComparison.OrdinalIgnoreCase)
            || string.Equals(extension, ".mjs", StringComparison.OrdinalIgnoreCase)
            || string.Equals(extension, ".cjs", StringComparison.OrdinalIgnoreCase))
        {
            return SupportedThumbnailKind.JavaScript;
        }

        if (!string.IsNullOrEmpty(extension) && SupportedImageExtensions.Contains(extension))
        {
            return SupportedThumbnailKind.Image;
        }

        return DetectFromFileContent(filePath);
    }

    public static string GetRoutingKey(string filePath)
    {
        return Detect(filePath) switch
        {
            SupportedThumbnailKind.Pdf => "pdf",
            SupportedThumbnailKind.Xml => "xml",
            SupportedThumbnailKind.Html => "html",
            SupportedThumbnailKind.Json or SupportedThumbnailKind.Yaml or SupportedThumbnailKind.Toml
                or SupportedThumbnailKind.Markdown or SupportedThumbnailKind.Css or SupportedThumbnailKind.JavaScript => "code",
            SupportedThumbnailKind.Image => DetectImageCategory(filePath) switch
            {
                ImageCategory.Vector => "image.vector",
                ImageCategory.WebAnimated => "image.web",
                ImageCategory.ModernHdr => "image.modern",
                _ => "image.raster"
            },
            _ => "pdf"
        };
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

        var span = buffer.AsSpan(0, bytesRead);
        if (LooksLikeBinaryImage(span))
        {
            return SupportedThumbnailKind.Image;
        }

        var asciiPrefix = Encoding.ASCII.GetString(buffer, 0, bytesRead);
        if (asciiPrefix.TrimStart().StartsWith("%PDF-", StringComparison.Ordinal))
        {
            return SupportedThumbnailKind.Pdf;
        }

        string textPrefix;
        if (bytesRead >= 2 && buffer[0] == 0xFF && buffer[1] == 0xFE)
        {
            textPrefix = Encoding.Unicode.GetString(buffer, 2, bytesRead - 2);
        }
        else if (bytesRead >= 2 && buffer[0] == 0xFE && buffer[1] == 0xFF)
        {
            textPrefix = Encoding.BigEndianUnicode.GetString(buffer, 2, bytesRead - 2);
        }
        else
        {
            var start = (bytesRead >= 3 && buffer[0] == 0xEF && buffer[1] == 0xBB && buffer[2] == 0xBF) ? 3 : 0;
            textPrefix = Encoding.UTF8.GetString(buffer, start, bytesRead - start);
        }

        var trimmed = textPrefix.TrimStart();
        if (trimmed.StartsWith("<svg", StringComparison.OrdinalIgnoreCase)
            || (trimmed.StartsWith("<?xml", StringComparison.OrdinalIgnoreCase)
                && trimmed.Contains("<svg", StringComparison.OrdinalIgnoreCase)))
        {
            return SupportedThumbnailKind.Image;
        }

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

    private static bool LooksLikeBinaryImage(ReadOnlySpan<byte> b)
    {
        if (b.Length >= 8 && b[0] == 0x89 && b[1] == 0x50 && b[2] == 0x4E && b[3] == 0x47) return true; // PNG
        if (b.Length >= 3 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) return true; // JPEG
        if (b.Length >= 4 && b[0] == 0x47 && b[1] == 0x49 && b[2] == 0x46 && b[3] == 0x38) return true; // GIF
        if (b.Length >= 2 && b[0] == 0x42 && b[1] == 0x4D) return true; // BMP
        if (b.Length >= 12 && b[0] == 'R' && b[1] == 'I' && b[2] == 'F' && b[3] == 'F'
            && b[8] == 'W' && b[9] == 'E' && b[10] == 'B' && b[11] == 'P') return true; // WEBP
        if (b.Length >= 2 && b[0] == 0xFF && b[1] == 0x0A) return true; // JXL codestream
        if (b.Length >= 12 && b[0] == 0x00 && b[1] == 0x00 && b[2] == 0x00 && b[3] == 0x0C
            && b[4] == 'J' && b[5] == 'X' && b[6] == 'L' && b[7] == ' ') return true; // JXL container
        if (b.Length >= 12 && b[4] == 'f' && b[5] == 't' && b[6] == 'y' && b[7] == 'p')
        {
            var brand = Encoding.ASCII.GetString(b.Slice(8, 4));
            if (brand is "avif" or "avis" or "heic" or "heix" or "hevc" or "hevx" or "mif1" or "msf1")
                return true;
        }
        if (b.Length >= 4 && ((b[0] == 'I' && b[1] == 'I' && b[2] == 42 && b[3] == 0)
            || (b[0] == 'M' && b[1] == 'M' && b[2] == 0 && b[3] == 42))) return true; // TIFF
        if (b.Length >= 4 && b[0] == 'q' && b[1] == 'o' && b[2] == 'i' && b[3] == 'f') return true; // QOI
        if (b.Length >= 4 && b[0] == '8' && b[1] == 'B' && b[2] == 'P' && b[3] == 'S') return true; // PSD
        if (b.Length >= 4 && b[0] == 'D' && b[1] == 'D' && b[2] == 'S' && b[3] == ' ') return true; // DDS
        if (b.Length >= 4 && b[0] == 0x76 && b[1] == 0x2F && b[2] == 0x31 && b[3] == 0x01) return true; // EXR
        if (b.Length >= 4 && b[0] == 0x00 && b[1] == 0x00 && (b[2] == 0x01 || b[2] == 0x02) && b[3] == 0x00) return true; // ICO/CUR
        return false;
    }
}
