using System.Text.Json;
using System.Text.Json.Serialization;

namespace PewView.Core;

[JsonConverter(typeof(JsonStringEnumConverter))]
public enum HtmlPreviewMode
{
    CodeSummary = 0,
    RenderedPage = 1
}

[JsonConverter(typeof(JsonStringEnumConverter))]
public enum PdfBadgeStyle
{
    TopRightPill = 0,
    BottomRightPill = 1,
    BorderOnly = 2
}

public sealed record ViewerConfiguration(
    string? ExecutablePath,
    string? XmlExecutablePath = null,
    string? HtmlExecutablePath = null,
    HtmlPreviewMode HtmlPreviewMode = HtmlPreviewMode.CodeSummary,
    string? ImageExecutablePath = null,
    string? VectorImageExecutablePath = null,
    string? WebImageExecutablePath = null,
    string? ModernImageExecutablePath = null,
    Dictionary<string, string>? ImageExtensionViewers = null,
    string? CodeExecutablePath = null,
    PdfBadgeStyle PdfBadgeStyle = PdfBadgeStyle.TopRightPill,
    Dictionary<string, List<string>>? AdditionalViewers = null,
    bool EnablePdfThumbnails = true,
    bool EnableXmlThumbnails = true,
    bool EnableHtmlThumbnails = true,
    bool EnableCodeThumbnails = true,
    bool EnableImageThumbnails = true)
{
    public static ViewerConfiguration Empty { get; } = new(
        (string?)null,
        (string?)null,
        (string?)null,
        HtmlPreviewMode.CodeSummary,
        (string?)null);

    public string? ResolveImageViewer(string filePath)
    {
        var ext = Path.GetExtension(filePath);
        if (!string.IsNullOrWhiteSpace(ext) && ImageExtensionViewers is { Count: > 0 })
        {
            foreach (var pair in ImageExtensionViewers)
            {
                var key = pair.Key.StartsWith('.') ? pair.Key : "." + pair.Key;
                if (string.Equals(key, ext, StringComparison.OrdinalIgnoreCase)
                    && !string.IsNullOrWhiteSpace(pair.Value))
                {
                    return pair.Value;
                }
            }
        }

        var categoryViewer = ThumbnailKindDetector.DetectImageCategory(filePath) switch
        {
            ImageCategory.Vector => VectorImageExecutablePath,
            ImageCategory.WebAnimated => WebImageExecutablePath,
            ImageCategory.ModernHdr => ModernImageExecutablePath,
            _ => ImageExecutablePath
        };

        if (!string.IsNullOrWhiteSpace(categoryViewer))
        {
            return categoryViewer;
        }

        if (!string.IsNullOrWhiteSpace(ImageExecutablePath))
        {
            return ImageExecutablePath;
        }

        return ExecutablePath;
    }

    public IReadOnlyList<string> ResolveAllViewers(string filePath)
    {
        var list = new List<string>();
        void AddUnique(string? path)
        {
            if (!string.IsNullOrWhiteSpace(path)
                && !list.Any(existing => string.Equals(existing, path, StringComparison.OrdinalIgnoreCase)))
            {
                list.Add(path);
            }
        }

        var kind = ThumbnailKindDetector.Detect(filePath);
        string? primary = kind switch
        {
            SupportedThumbnailKind.Xml => XmlExecutablePath,
            SupportedThumbnailKind.Html => !string.IsNullOrWhiteSpace(HtmlExecutablePath) ? HtmlExecutablePath : ExecutablePath,
            SupportedThumbnailKind.Json or SupportedThumbnailKind.Yaml or SupportedThumbnailKind.Toml
                or SupportedThumbnailKind.Markdown or SupportedThumbnailKind.Css or SupportedThumbnailKind.JavaScript
                => !string.IsNullOrWhiteSpace(CodeExecutablePath) ? CodeExecutablePath : XmlExecutablePath,
            SupportedThumbnailKind.Image => ResolveImageViewer(filePath),
            _ => ExecutablePath
        };
        AddUnique(primary);

        if (AdditionalViewers is { Count: > 0 })
        {
            var ext = Path.GetExtension(filePath);
            if (!string.IsNullOrWhiteSpace(ext))
            {
                foreach (var pair in AdditionalViewers)
                {
                    if (string.Equals(pair.Key, ext, StringComparison.OrdinalIgnoreCase))
                    {
                        foreach (var p in pair.Value) AddUnique(p);
                    }
                }
            }

            var routingKey = ThumbnailKindDetector.GetRoutingKey(filePath);
            foreach (var pair in AdditionalViewers)
            {
                if (string.Equals(pair.Key, routingKey, StringComparison.OrdinalIgnoreCase))
                {
                    foreach (var p in pair.Value) AddUnique(p);
                }
            }
        }

        return list;
    }
}

public interface IConfigurationStore
{
    ViewerConfiguration Load();
    void Save(ViewerConfiguration configuration);
}

public sealed class JsonConfigurationStore : IConfigurationStore
{
    private readonly string _filePath;
    private readonly JsonSerializerOptions _serializerOptions = new() { WriteIndented = true };

    public JsonConfigurationStore(string? filePath = null)
    {
        _filePath = filePath ?? Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "PewView",
            "settings.json");
    }

    public ViewerConfiguration Load()
    {
        if (!File.Exists(_filePath))
        {
            return ViewerConfiguration.Empty;
        }

        var json = File.ReadAllText(_filePath);
        return JsonSerializer.Deserialize<ViewerConfiguration>(json, _serializerOptions)
            ?? ViewerConfiguration.Empty;
    }

    public void Save(ViewerConfiguration configuration)
    {
        ArgumentNullException.ThrowIfNull(configuration);

        var directory = Path.GetDirectoryName(_filePath);
        if (string.IsNullOrWhiteSpace(directory))
        {
            throw new InvalidOperationException("The configuration path has no parent directory.");
        }

        Directory.CreateDirectory(directory);
        File.WriteAllText(_filePath, JsonSerializer.Serialize(configuration, _serializerOptions));
    }
}
