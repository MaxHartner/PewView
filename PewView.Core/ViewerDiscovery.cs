namespace PewView.Core;

public sealed record ViewerCandidate(string DisplayName, string ExecutablePath);

public interface IViewerDiscovery
{
    IReadOnlyList<ViewerCandidate> FindInstalledViewers();
    IReadOnlyList<ViewerCandidate> FindInstalledXmlViewers();
    IReadOnlyList<ViewerCandidate> FindInstalledHtmlViewers();
    IReadOnlyList<ViewerCandidate> FindInstalledImageViewers();
    IReadOnlyList<ViewerCandidate> FindInstalledVectorViewers();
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

    private static readonly (string Name, string RelativePath)[] KnownImageViewers =
    [
        ("Paint.NET", @"paint.net\PaintDotNet.exe"),
        ("IrfanView", @"IrfanView\i_view64.exe"),
        ("IrfanView", @"IrfanView\i_view32.exe"),
        ("XnViewMP", @"XnViewMP\xnviewmp.exe"),
        ("Honeyview", @"Honeyview\Honeyview.exe"),
        ("ImageGlass", @"ImageGlass\ImageGlass.exe"),
        ("GIMP", @"GIMP 2\bin\gimp-2.10.exe")
    ];

    private static readonly (string Name, string RelativePath)[] KnownVectorEditors =
    [
        ("Inkscape", @"Inkscape\bin\inkscape.exe"),
        ("Inkscape", @"Inkscape\inkscape.exe")
    ];

    public IReadOnlyList<ViewerCandidate> FindInstalledViewers() =>
        ProbeKnownPaths(KnownBrowsers, GetStandardApplicationRoots());

    public IReadOnlyList<ViewerCandidate> FindInstalledXmlViewers() =>
        CombineUnique(
            ProbeKnownPaths(KnownCodeEditors, GetStandardApplicationRoots()),
            GetSystemCandidate("Notepad", "notepad.exe"),
            FindInstalledViewers());

    public IReadOnlyList<ViewerCandidate> FindInstalledHtmlViewers() =>
        CombineUnique(
            FindInstalledViewers(),
            ProbeKnownPaths(KnownCodeEditors, GetStandardApplicationRoots()),
            GetSystemCandidate("Notepad", "notepad.exe"));

    public IReadOnlyList<ViewerCandidate> FindInstalledImageViewers() =>
        CombineUnique(
            ProbeKnownPaths(KnownImageViewers, GetStandardApplicationRoots()),
            GetSystemCandidate("Paint", "mspaint.exe"),
            FindInstalledViewers());

    public IReadOnlyList<ViewerCandidate> FindInstalledVectorViewers() =>
        CombineUnique(
            ProbeKnownPaths(KnownVectorEditors, GetStandardApplicationRoots()),
            FindInstalledViewers(),
            FindInstalledXmlViewers());

    private static IEnumerable<ViewerCandidate> GetSystemCandidate(string name, string exeName)
    {
        var path = Path.Combine(Environment.SystemDirectory, exeName);
        return File.Exists(path)
            ? [new ViewerCandidate(name, path)]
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
