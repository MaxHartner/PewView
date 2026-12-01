using PewView.Core;
using PewView.Diagnostics;
using System.Drawing;

if (args.Length is < 2 or > 4)
{
    Console.Error.WriteLine("Usage: PewView.Diagnostics.exe <input.pdf|input.xml> <output.png> [--size <pixels>]");
    return 2;
}

try
{
    var size = 512;
    if (args.Length == 4 && string.Equals(args[2], "--size", StringComparison.OrdinalIgnoreCase)
        && int.TryParse(args[3], out var parsedSize))
    {
        size = parsedSize;
    }

    var inputPath = args[0];
    var kind = ThumbnailKindDetector.Detect(inputPath);
    using Bitmap image = kind switch
    {
        SupportedThumbnailKind.Pdf => new PdfThumbnailRenderer().Render(inputPath, size),
        SupportedThumbnailKind.Xml => new XmlThumbnailRenderer().Render(inputPath, size),
        _ => throw new NotSupportedException($"Unsupported file type for thumbnail rendering: {Path.GetExtension(inputPath)}")
    };

    image.Save(args[1], System.Drawing.Imaging.ImageFormat.Png);
    Console.WriteLine($"Rendered thumbnail: {args[1]}");
    return 0;
}
catch (Exception exception)
{
    Console.Error.WriteLine($"{exception.GetType().Name}: {exception.Message}");
    return 1;
}
