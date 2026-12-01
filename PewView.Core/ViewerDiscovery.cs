namespace PewView.Core;

public sealed record ViewerCandidate(string DisplayName, string ExecutablePath);

public interface IViewerDiscovery
{
    IReadOnlyList<ViewerCandidate> FindInstalledViewers();
}

public sealed class WindowsViewerDiscovery : IViewerDiscovery
{
    private static readonly (string Name, string RelativePath)[] KnownViewers =
    [
        ("Brave", @"BraveSoftware\Brave-Browser\Application\brave.exe"),
        ("Microsoft Edge", @"Microsoft\Edge\Application\msedge.exe"),
        ("Google Chrome", @"Google\Chrome\Application\chrome.exe"),
        ("Mozilla Firefox", @"Mozilla Firefox\firefox.exe")
    ];

    public IReadOnlyList<ViewerCandidate> FindInstalledViewers()
    {
        var roots = new[]
        {
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),
            Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86)
        };

        return KnownViewers
            .SelectMany(viewer => roots.Select(root => new { viewer.Name, Path = Path.Combine(root, viewer.RelativePath) }))
            .Where(candidate => File.Exists(candidate.Path))
            .GroupBy(candidate => candidate.Path, StringComparer.OrdinalIgnoreCase)
            .Select(group => new ViewerCandidate(group.First().Name, group.Key))
            .ToArray();
    }
}
