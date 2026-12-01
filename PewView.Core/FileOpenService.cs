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
                OpenWithFallback(filePath, configuration.XmlExecutablePath, "notepad.exe", "XML");
                break;
            case SupportedThumbnailKind.Html:
                OpenWithFallback(
                    filePath,
                    !string.IsNullOrWhiteSpace(configuration.HtmlExecutablePath)
                        ? configuration.HtmlExecutablePath
                        : configuration.ExecutablePath,
                    "notepad.exe",
                    "HTML");
                break;
            case SupportedThumbnailKind.Json:
            case SupportedThumbnailKind.Yaml:
            case SupportedThumbnailKind.Toml:
            case SupportedThumbnailKind.Markdown:
            case SupportedThumbnailKind.Css:
            case SupportedThumbnailKind.JavaScript:
                OpenWithFallback(
                    filePath,
                    !string.IsNullOrWhiteSpace(configuration.CodeExecutablePath)
                        ? configuration.CodeExecutablePath
                        : configuration.XmlExecutablePath,
                    "notepad.exe",
                    "code/document");
                break;
            case SupportedThumbnailKind.Image:
                OpenWithFallback(
                    filePath,
                    configuration.ResolveImageViewer(filePath),
                    "mspaint.exe",
                    "image");
                break;
            default:
                _pdfOpenService.Open(filePath, configuration);
                break;
        }
    }

    private static void OpenWithFallback(
        string filePath,
        string? configuredExecutable,
        string systemFallbackExe,
        string label)
    {
        var target = configuredExecutable;
        if (string.IsNullOrWhiteSpace(target))
        {
            target = Path.Combine(Environment.SystemDirectory, systemFallbackExe);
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
