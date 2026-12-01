namespace PewView.Core;

public sealed record ViewerCandidate(string DisplayName, string ExecutablePath);

public interface IViewerDiscovery
{
    IReadOnlyList<ViewerCandidate> FindInstalledViewers();
    IReadOnlyList<ViewerCandidate> FindInstalledXmlViewers();
}

public sealed class WindowsViewerDiscovery : IViewerDiscovery
{
    private static readonly (string Name, string RelativePath)[] KnownBrowsers =
    [
        ("Brave", @"BraveSoftware\Brave-Browser\Application\brave.exe"),
        ("Microsoft Edge", @"Microsoft\Edge\Application\msedge.exe"),
        ("Google Chrome", @"Google\Chrome\Application\chrome.exe"),
        ("Mozilla Firefox", @"Mozilla Firefox\firefox.exe")
    ];

    private static readonly (string Name, string RelativePath)[] KnownXmlEditors =
    [
        ("Visual Studio Code", @"Programs\Microsoft VS Code\Code.exe"),
        ("Visual Studio Code", @"Microsoft VS Code\Code.exe"),
        ("Notepad++", @"Notepad++\notepad++.exe")
    ];

    public IReadOnlyList<ViewerCandidate> FindInstalledViewers() =>
        ProbeKnownPaths(KnownBrowsers, GetStandardApplicationRoots());

    public IReadOnlyList<ViewerCandidate> FindInstalledXmlViewers()
    {
        var results = new List<ViewerCandidate>();
        results.AddRange(ProbeKnownPaths(KnownXmlEditors, GetStandardApplicationRoots()));

        var notepadPath = Path.Combine(Environment.SystemDirectory, "notepad.exe");
        if (File.Exists(notepadPath))
        {
            results.Add(new ViewerCandidate("Notepad", notepadPath));
        }

        results.AddRange(FindInstalledViewers());

        return results
            .GroupBy(candidate => candidate.ExecutablePath, StringComparer.OrdinalIgnoreCase)
            .Select(group => group.First())
            .ToArray();
    }

    private static string[] GetStandardApplicationRoots() =>
    [
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),
        Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86)
    ];

    private static ViewerCandidate[] ProbeKnownPaths(
        (string Name, string RelativePath)[] entries,
        string[] roots) =>
        entries
            .SelectMany(entry => roots
                .Where(root => !string.IsNullOrWhiteSpace(root))
                .Select(root => new { entry.Name, Path = Path.Combine(root, entry.RelativePath) }))
            .Where(candidate => File.Exists(candidate.Path))
            .GroupBy(candidate => candidate.Path, StringComparer.OrdinalIgnoreCase)
            .Select(group => new ViewerCandidate(group.First().Name, group.Key))
            .ToArray();
}
