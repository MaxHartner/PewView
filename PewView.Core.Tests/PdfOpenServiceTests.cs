using PewView.Core;

namespace PewView.Core.Tests;

public sealed class PdfOpenServiceTests
{
    [Fact]
    public void OpenRejectsMissingViewer()
    {
        var pdfPath = Path.GetTempFileName();

        try
        {
            var exception = Assert.Throws<InvalidOperationException>(() =>
                new PdfOpenService().Open(pdfPath, ViewerConfiguration.Empty));

            Assert.Equal("No PDF viewer has been configured.", exception.Message);
        }
        finally
        {
            File.Delete(pdfPath);
        }
    }
}
