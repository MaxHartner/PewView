using System.Diagnostics;

namespace PewView.Core;

public sealed class PdfOpenService
{
    public void Open(string pdfPath, ViewerConfiguration configuration)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(pdfPath);
        ArgumentNullException.ThrowIfNull(configuration);

        if (!File.Exists(pdfPath))
        {
            throw new FileNotFoundException("The PDF file could not be found.", pdfPath);
        }

        if (string.IsNullOrWhiteSpace(configuration.ExecutablePath))
        {
            throw new InvalidOperationException("No PDF viewer has been configured.");
        }

        if (!File.Exists(configuration.ExecutablePath))
        {
            throw new FileNotFoundException("The configured PDF viewer could not be found.", configuration.ExecutablePath);
        }

        Process.Start(new ProcessStartInfo
        {
            FileName = configuration.ExecutablePath,
            UseShellExecute = false,
            ArgumentList = { pdfPath }
        });
    }
}
