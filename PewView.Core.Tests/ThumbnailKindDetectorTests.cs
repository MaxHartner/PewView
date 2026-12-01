using PewView.Core;
using System.Text;

namespace PewView.Core.Tests;

public sealed class ThumbnailKindDetectorTests
{
    [Fact]
    public void DetectSniffsPdfXmlAndHtmlFromTempStreamFiles()
    {
        var directory = Directory.CreateTempSubdirectory("pewview-detect-tests");
        try
        {
            var pdfTemp = Path.Combine(directory.FullName, "pvw1.tmp");
            var xmlTemp = Path.Combine(directory.FullName, "pvw2.tmp");
            var htmlTemp = Path.Combine(directory.FullName, "pvw3.tmp");
            var htmFile = Path.Combine(directory.FullName, "page.htm");
            var otherTemp = Path.Combine(directory.FullName, "pvw4.tmp");

            File.WriteAllText(pdfTemp, "%PDF-1.7\n");
            File.WriteAllText(xmlTemp, "<recipe><step>Mix</step></recipe>", new UTF8Encoding(encoderShouldEmitUTF8Identifier: true));
            File.WriteAllText(htmlTemp, "<!DOCTYPE html><html><title>Hi</title></html>");
            File.WriteAllText(htmFile, "");
            File.WriteAllText(otherTemp, "plain text without tags");

            Assert.Equal(SupportedThumbnailKind.Pdf, ThumbnailKindDetector.Detect(pdfTemp));
            Assert.Equal(SupportedThumbnailKind.Xml, ThumbnailKindDetector.Detect(xmlTemp));
            Assert.Equal(SupportedThumbnailKind.Html, ThumbnailKindDetector.Detect(htmlTemp));
            Assert.Equal(SupportedThumbnailKind.Html, ThumbnailKindDetector.Detect(htmFile));
            Assert.Equal(SupportedThumbnailKind.Unknown, ThumbnailKindDetector.Detect(otherTemp));
        }
        finally
        {
            directory.Delete(recursive: true);
        }
    }
}
