using PewView.Diagnostics;

if (args.Length is < 2 or > 4)
{
    Console.Error.WriteLine("Usage: PewView.Diagnostics.exe <input.pdf> <output.png> [--size <pixels>]");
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

    using var image = new PdfThumbnailRenderer().Render(args[0], size);
    image.Save(args[1], System.Drawing.Imaging.ImageFormat.Png);

    Console.WriteLine($"Rendered thumbnail: {args[1]}");
    return 0;
}
catch (Exception exception)
{
    Console.Error.WriteLine($"{exception.GetType().Name}: {exception.Message}");
    return 1;
}
