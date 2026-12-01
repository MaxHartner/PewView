namespace PewView.Core;

public sealed record ViewerCandidate(string DisplayName, string ExecutablePath);

public interface IViewerDiscovery
{
    IReadOnlyList<ViewerCandidate> FindInstalledViewers();
    IReadOnlyList<ViewerCandidate> FindInstalledXmlViewers();
    IReadOnlyList<ViewerCandidate> FindInstalledHtmlViewers();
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

    private static readonly (string Name, string RelativePath)[] KnownCodeEditors =
    [
        ("Visual Studio Code", @"Programs\Microsoft VS Code\Code.exe"),
        ("Visual Studio Code", @"Microsoft VS Code\Code.exe"),
        ("Notepad++", @"Notepad++\notepad++.exe")
    ];

    public IReadOnlyList<ViewerCandidate> FindInstalledViewers() =>
        ProbeKnownPaths(KnownBrowsers, GetStandardApplicationRoots());

    public IReadOnlyList<ViewerCandidate> FindInstalledXmlViewers() =>
        CombineUnique(
            ProbeKnownPaths(KnownCodeEditors, GetStandardApplicationRoots()),
            GetNotepadCandidate(),
            FindInstalledViewers());

    public IReadOnlyList<ViewerCandidate> FindInstalledHtmlViewers() =>
        CombineUnique(
            FindInstalledViewers(),
            ProbeKnownPaths(KnownCodeEditors, GetStandardApplicationRoots()),
            GetNotepadCandidate());

    private static IEnumerable<ViewerCandidate> GetNotepadCandidate()
    {
        var notepadPath = Path.Combine(Environment.SystemDirectory, "notepad.exe");
        return File.Exists(notepadPath)
            ? [new ViewerCandidate("Notepad", notepadPath)]
            : [];
    }

    private static ViewerCandidate[] CombineUnique(params IEnumerable<ViewerCandidate>[] groups) =>
        groups
            .SelectMany(group => group)
            .GroupBy(candidate => candidate.ExecutablePath, StringComparer.OrdinalIgnoreCase)
            .Select(group => group.First())
            .ToArray();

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
