using PewView.Core;
using System.Text;

namespace PewView.Core.Tests;

public sealed class ThumbnailKindDetectorTests
{
    [Fact]
    public void DetectSniffsPdfAndXmlFromTempStreamFiles()
    {
        var directory = Directory.CreateTempSubdirectory("pewview-detect-tests");
        try
        {
            var pdfTemp = Path.Combine(directory.FullName, "pvw1.tmp");
            var xmlTemp = Path.Combine(directory.FullName, "pvw2.tmp");
            var otherTemp = Path.Combine(directory.FullName, "pvw3.tmp");

            File.WriteAllText(pdfTemp, "%PDF-1.7\n");
            File.WriteAllText(xmlTemp, "<recipe><step>Mix</step></recipe>", new UTF8Encoding(encoderShouldEmitUTF8Identifier: true));
            File.WriteAllText(otherTemp, "plain text without tags");

            Assert.Equal(SupportedThumbnailKind.Pdf, ThumbnailKindDetector.Detect(pdfTemp));
            Assert.Equal(SupportedThumbnailKind.Xml, ThumbnailKindDetector.Detect(xmlTemp));
            Assert.Equal(SupportedThumbnailKind.Unknown, ThumbnailKindDetector.Detect(otherTemp));
        }
        finally
        {
            directory.Delete(recursive: true);
        }
    }
}
