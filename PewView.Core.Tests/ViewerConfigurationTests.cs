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
}
