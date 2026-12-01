using System.Diagnostics;

namespace PewView.Core;

public sealed class FileOpenService
{
    private readonly PdfOpenService _pdfOpenService = new();

    public void Open(string filePath, ViewerConfiguration configuration)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(filePath);
        ArgumentNullException.ThrowIfNull(configuration);

        if (!File.Exists(filePath))
        {
            throw new FileNotFoundException("The file could not be found.", filePath);
        }

        switch (ThumbnailKindDetector.Detect(filePath))
        {
            case SupportedThumbnailKind.Xml:
                OpenWithFallback(filePath, configuration.XmlExecutablePath, "XML");
                break;
            case SupportedThumbnailKind.Html:
                OpenWithFallback(
                    filePath,
                    !string.IsNullOrWhiteSpace(configuration.HtmlExecutablePath)
                        ? configuration.HtmlExecutablePath
                        : configuration.ExecutablePath,
                    "HTML");
                break;
            default:
                _pdfOpenService.Open(filePath, configuration);
                break;
        }
    }

    private static void OpenWithFallback(string filePath, string? configuredExecutable, string label)
    {
        var target = configuredExecutable;
        if (string.IsNullOrWhiteSpace(target))
        {
            target = Path.Combine(Environment.SystemDirectory, "notepad.exe");
        }

        if (!File.Exists(target))
        {
            throw new FileNotFoundException($"The configured {label} viewer could not be found.", target);
        }

        Process.Start(new ProcessStartInfo
        {
            FileName = target,
            UseShellExecute = false,
            ArgumentList = { filePath }
        });
    }
}
