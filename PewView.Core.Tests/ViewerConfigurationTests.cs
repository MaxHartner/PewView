using PewView.Core;

namespace PewView.Core.Tests;

public sealed class ViewerConfigurationTests
{
    [Fact]
    public void SaveAndLoadRoundTripsConfiguration()
    {
        var directory = Directory.CreateTempSubdirectory("pewview-tests");
        try
        {
            var path = Path.Combine(directory.FullName, "settings.json");
            var store = new JsonConfigurationStore(path);
            var expected = new ViewerConfiguration(
                @"C:\Program Files\BraveSoftware\Brave-Browser\Application\brave.exe",
                @"C:\Windows\System32\notepad.exe",
                @"C:\Program Files\BraveSoftware\Brave-Browser\Application\brave.exe",
                HtmlPreviewMode.RenderedPage,
                @"C:\Windows\System32\mspaint.exe");

            store.Save(expected);

            Assert.Equal(expected, store.Load());
        }
        finally
        {
            directory.Delete(recursive: true);
        }
    }

    [Fact]
    public void LoadRemainsCompatibleWithLegacyPdfOnlySettings()
    {
        var directory = Directory.CreateTempSubdirectory("pewview-legacy-tests");
        try
        {
            var path = Path.Combine(directory.FullName, "settings.json");
            File.WriteAllText(path, """{ "ExecutablePath": "C:\\Apps\\brave.exe" }""");

            var loaded = new JsonConfigurationStore(path).Load();

            Assert.Equal(@"C:\Apps\brave.exe", loaded.ExecutablePath);
            Assert.Null(loaded.XmlExecutablePath);
            Assert.Null(loaded.HtmlExecutablePath);
            Assert.Equal(HtmlPreviewMode.CodeSummary, loaded.HtmlPreviewMode);
            Assert.Null(loaded.ImageExecutablePath);
        }
        finally
        {
            directory.Delete(recursive: true);
        }
    }

    [Fact]
    public void ResolveImageViewerPrioritizesExtensionOverrideThenCategoryThenDefault()
    {
        var config = new ViewerConfiguration(
            @"C:\Apps\pdf.exe",
            ImageExecutablePath: @"C:\Apps\raster.exe",
            VectorImageExecutablePath: @"C:\Apps\inkscape.exe",
            WebImageExecutablePath: @"C:\Apps\brave.exe",
            ModernImageExecutablePath: @"C:\Apps\imageglass.exe",
            ImageExtensionViewers: new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase)
            {
                [".psd"] = @"C:\Apps\photoshop.exe"
            });

        Assert.Equal(@"C:\Apps\photoshop.exe", config.ResolveImageViewer(@"C:\art\banner.psd"));
        Assert.Equal(@"C:\Apps\raster.exe", config.ResolveImageViewer(@"C:\art\photo.png"));
        Assert.Equal(@"C:\Apps\inkscape.exe", config.ResolveImageViewer(@"C:\art\logo.svg"));
        Assert.Equal(@"C:\Apps\brave.exe", config.ResolveImageViewer(@"C:\art\anim.webp"));
        Assert.Equal(@"C:\Apps\brave.exe", config.ResolveImageViewer(@"C:\art\clip.gif"));
        Assert.Equal(@"C:\Apps\imageglass.exe", config.ResolveImageViewer(@"C:\art\hdr.jxl"));
    }

    [Fact]
    public void ResolveAllViewersIncludesPrimaryAndAdditionalAppsWithoutDuplicates()
    {
        var config = new ViewerConfiguration(
            @"C:\Apps\brave.exe",
            AdditionalViewers: new Dictionary<string, List<string>>(StringComparer.OrdinalIgnoreCase)
            {
                ["pdf"] = [@"C:\Apps\brave.exe", @"C:\Apps\sumatra.exe", @"C:\Apps\edge.exe"]
            });

        var viewers = config.ResolveAllViewers(@"C:\docs\manual.pdf");

        Assert.Equal(3, viewers.Count);
        Assert.Equal(@"C:\Apps\brave.exe", viewers[0]);
        Assert.Equal(@"C:\Apps\sumatra.exe", viewers[1]);
        Assert.Equal(@"C:\Apps\edge.exe", viewers[2]);
    }
}
