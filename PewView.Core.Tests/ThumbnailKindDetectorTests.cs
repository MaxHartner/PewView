using PewView.Core;
using System.Text;

namespace PewView.Core.Tests;

public sealed class ThumbnailKindDetectorTests
{
    [Fact]
    public void DetectSniffsPdfXmlHtmlAndImagesFromTempStreamFiles()
    {
        var directory = Directory.CreateTempSubdirectory("pewview-detect-tests");
        try
        {
            var pdfTemp = Path.Combine(directory.FullName, "pvw1.tmp");
            var xmlTemp = Path.Combine(directory.FullName, "pvw2.tmp");
            var htmlTemp = Path.Combine(directory.FullName, "pvw3.tmp");
            var svgTemp = Path.Combine(directory.FullName, "pvw4.tmp");
            var jxlTemp = Path.Combine(directory.FullName, "pvw5.tmp");
            var webpTemp = Path.Combine(directory.FullName, "pvw6.tmp");
            var avifTemp = Path.Combine(directory.FullName, "pvw7.tmp");
            var qoiTemp = Path.Combine(directory.FullName, "pvw8.tmp");
            var otherTemp = Path.Combine(directory.FullName, "pvw9.tmp");

            File.WriteAllText(pdfTemp, "%PDF-1.7\n");
            File.WriteAllText(xmlTemp, "<recipe><step>Mix</step></recipe>", new UTF8Encoding(encoderShouldEmitUTF8Identifier: true));
            File.WriteAllText(htmlTemp, "<!DOCTYPE html><html><title>Hi</title></html>");
            File.WriteAllText(svgTemp, "<svg xmlns=\"http://www.w3.org/2000/svg\"></svg>");
            File.WriteAllBytes(jxlTemp, [0x00, 0x00, 0x00, 0x0C, (byte)'J', (byte)'X', (byte)'L', (byte)' ', 0x0D, 0x0A, 0x87, 0x0A]);
            File.WriteAllBytes(webpTemp, [(byte)'R', (byte)'I', (byte)'F', (byte)'F', 0, 0, 0, 0, (byte)'W', (byte)'E', (byte)'B', (byte)'P']);
            File.WriteAllBytes(avifTemp, [0, 0, 0, 20, (byte)'f', (byte)'t', (byte)'y', (byte)'p', (byte)'a', (byte)'v', (byte)'i', (byte)'f']);
            File.WriteAllBytes(qoiTemp, [(byte)'q', (byte)'o', (byte)'i', (byte)'f', 0, 0, 0, 1]);
            File.WriteAllText(otherTemp, "plain text without tags");

            Assert.Equal(SupportedThumbnailKind.Pdf, ThumbnailKindDetector.Detect(pdfTemp));
            Assert.Equal(SupportedThumbnailKind.Xml, ThumbnailKindDetector.Detect(xmlTemp));
            Assert.Equal(SupportedThumbnailKind.Html, ThumbnailKindDetector.Detect(htmlTemp));
            Assert.Equal(SupportedThumbnailKind.Image, ThumbnailKindDetector.Detect(svgTemp));
            Assert.Equal(SupportedThumbnailKind.Image, ThumbnailKindDetector.Detect(jxlTemp));
            Assert.Equal(SupportedThumbnailKind.Image, ThumbnailKindDetector.Detect(webpTemp));
            Assert.Equal(SupportedThumbnailKind.Image, ThumbnailKindDetector.Detect(avifTemp));
            Assert.Equal(SupportedThumbnailKind.Image, ThumbnailKindDetector.Detect(qoiTemp));
            Assert.Equal(SupportedThumbnailKind.Unknown, ThumbnailKindDetector.Detect(otherTemp));

            foreach (var ext in new[] { ".webp", ".jxl", ".avif", ".heic", ".svg", ".psd", ".exr", ".hdr", ".qoi", ".tga" })
            {
                Assert.Equal(SupportedThumbnailKind.Image, ThumbnailKindDetector.Detect(Path.Combine(directory.FullName, $"sample{ext}")));
            }
        }
        finally
        {
            directory.Delete(recursive: true);
        }
    }
}
