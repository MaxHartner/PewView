using System.Text.Json;
using System.Text.Json.Serialization;

namespace PewView.Core;

[JsonConverter(typeof(JsonStringEnumConverter))]
public enum HtmlPreviewMode
{
    CodeSummary = 0,
    RenderedPage = 1
}

public sealed record ViewerConfiguration(
    string? ExecutablePath,
    string? XmlExecutablePath = null,
    string? HtmlExecutablePath = null,
    HtmlPreviewMode HtmlPreviewMode = HtmlPreviewMode.CodeSummary,
    string? ImageExecutablePath = null)
{
    public static ViewerConfiguration Empty { get; } = new(
        (string?)null,
        (string?)null,
        (string?)null,
        HtmlPreviewMode.CodeSummary,
        (string?)null);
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
