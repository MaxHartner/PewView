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

        if (ThumbnailKindDetector.Detect(filePath) == SupportedThumbnailKind.Xml)
        {
            OpenXml(filePath, configuration.XmlExecutablePath);
            return;
        }

        _pdfOpenService.Open(filePath, configuration);
    }

    private static void OpenXml(string filePath, string? configuredExecutable)
    {
        var target = configuredExecutable;
        if (string.IsNullOrWhiteSpace(target))
        {
            target = Path.Combine(Environment.SystemDirectory, "notepad.exe");
        }

        if (!File.Exists(target))
        {
            throw new FileNotFoundException("The configured XML viewer could not be found.", target);
        }

        Process.Start(new ProcessStartInfo
        {
            FileName = target,
            UseShellExecute = false,
            ArgumentList = { filePath }
        });
    }
}
