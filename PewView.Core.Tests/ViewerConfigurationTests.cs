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
            var expected = new ViewerConfiguration(@"C:\Program Files\BraveSoftware\Brave-Browser\Application\brave.exe");

            store.Save(expected);

            Assert.Equal(expected, store.Load());
        }
        finally
        {
            directory.Delete(recursive: true);
        }
    }
}
