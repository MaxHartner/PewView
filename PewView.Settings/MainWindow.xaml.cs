using Microsoft.Win32;
using PewView.Core;
using System.Diagnostics;
using System.IO;
using System.Net.Http;
using System.Runtime.InteropServices;
using System.Text.Json;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Interop;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace PewView.Settings;

/// <summary>
/// Interaction logic for MainWindow.xaml
/// </summary>
public partial class MainWindow : Window
{
    private sealed record HtmlPreviewModeOption(string DisplayName, HtmlPreviewMode Mode);
    private sealed record PdfBadgeStyleOption(string DisplayName, PdfBadgeStyle Style);
    private sealed record ContextMenuTargetOption(string DisplayName, string Key);

    private static readonly HtmlPreviewModeOption[] HtmlPreviewModes =
    [
        new("Code summary card (fast, ~1.7 ms, distinct HTML badge & tags)", HtmlPreviewMode.CodeSummary),
        new("Rendered page (live WebView2 snapshot, slower)", HtmlPreviewMode.RenderedPage)
    ];

    private static readonly PdfBadgeStyleOption[] PdfBadgeStyles =
    [
        new("Top-right PDF pill + crimson border (recommended)", PdfBadgeStyle.TopRightPill),
        new("Bottom-right PDF pill + crimson border", PdfBadgeStyle.BottomRightPill),
        new("Crimson border only (maximum page visibility)", PdfBadgeStyle.BorderOnly)
    ];

    private static readonly ContextMenuTargetOption[] ContextMenuTargets =
    [
        new("PDF (.pdf)", "pdf"),
        new("XML (.xml)", "xml"),
        new("HTML (.html, .htm)", "html"),
        new("Code & Docs (.json, .md, ...)", "code"),
        new("Raster Images (.png, .jpg, ...)", "image.raster"),
        new("Vector Graphics (.svg, .svgz)", "image.vector"),
        new("Web/Animated (.webp, .gif)", "image.web"),
        new("Modern/HDR (.jxl, .avif, ...)", "image.modern")
    ];

    private readonly IConfigurationStore _configurationStore = new JsonConfigurationStore();
    private readonly IViewerDiscovery _viewerDiscovery = new WindowsViewerDiscovery();
    private readonly Dictionary<string, string> _imageExtensionOverrides = new(StringComparer.OrdinalIgnoreCase);
    private readonly Dictionary<string, List<string>> _additionalViewers = new(StringComparer.OrdinalIgnoreCase);
    private HtmlPreviewMode _savedHtmlPreviewMode = HtmlPreviewMode.CodeSummary;
    private PdfBadgeStyle _savedPdfBadgeStyle = PdfBadgeStyle.TopRightPill;
    private string? _healthActionMode;

    public MainWindow()
    {
        InitializeComponent();
        ApplySystemTheme();
        LoadViewers();
        RunHealthCheck();
    }

    private void ApplySystemTheme()
    {
        try
        {
            using var key = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize");
            var light = key?.GetValue("AppsUseLightTheme") is int v ? v != 0 : true;
            if (!light)
            {
                Application.Current.Resources["PageBg"] = new SolidColorBrush(Color.FromRgb(15, 23, 42));
                Application.Current.Resources["CardBg"] = new SolidColorBrush(Color.FromRgb(30, 41, 59));
                Application.Current.Resources["CardBorder"] = new SolidColorBrush(Color.FromRgb(51, 65, 85));
                Application.Current.Resources["Ink"] = new SolidColorBrush(Color.FromRgb(241, 245, 249));
                Application.Current.Resources["Muted"] = new SolidColorBrush(Color.FromRgb(148, 163, 184));
                Application.Current.Resources["SecondaryBtnBg"] = new SolidColorBrush(Color.FromRgb(51, 65, 85));
                Application.Current.Resources["SecondaryBtnFg"] = new SolidColorBrush(Color.FromRgb(226, 232, 240));
            }
        }
        catch
        {
            // Keep default light palette
        }
    }

    private void RunHealthCheck()
    {
        try
        {
            using var clsidKey = Registry.LocalMachine.OpenSubKey(@"Software\Classes\CLSID\{C7C68C10-7D4D-4DF2-9E6B-6AB2A0DC7A02}");
            var comRegistered = clsidKey is not null;

            var hasDefaultExt = false;
            foreach (var ext in new[] { ".pdf", ".xml", ".html", ".png", ".jpg", ".webp", ".jxl", ".json", ".md" })
            {
                using var uc = Registry.CurrentUser.OpenSubKey($@"Software\Microsoft\Windows\CurrentVersion\Explorer\FileExts\{ext}\UserChoice");
                var progId = uc?.GetValue("ProgId") as string;
                if (!string.IsNullOrEmpty(progId) && progId.StartsWith("PewView.", StringComparison.OrdinalIgnoreCase))
                {
                    hasDefaultExt = true;
                    break;
                }
            }

            if (!comRegistered)
            {
                HealthTitleText.Text = "Explorer integration needs registration";
                HealthDetailText.Text = "PewView.NativeShell.dll is not registered in HKLM. Click Repair to register thumbnails, icons, and context menu.";
                HealthActionButton.Content = "Repair";
                HealthActionButton.Visibility = Visibility.Visible;
                _healthActionMode = "register";
            }
            else if (!hasDefaultExt)
            {
                HealthTitleText.Text = "Thumbnails active • Set PewView as default for double-click & menu";
                HealthDetailText.Text = "COM handler is registered. Set PewView as your default app in Windows to enable custom icons, double-click routing, and multi-app context menu.";
                HealthActionButton.Content = "Default Apps...";
                HealthActionButton.Visibility = Visibility.Visible;
                _healthActionMode = "defaults";
            }
            else
            {
                HealthTitleText.Text = "Healthy • Explorer thumbnails, icons, and routing active";
                HealthDetailText.Text = "Native C++17 shell extension is registered and PewView is set as default for your selected types.";
                HealthActionButton.Visibility = Visibility.Collapsed;
                _healthActionMode = null;
            }
        }
        catch
        {
            HealthBanner.Visibility = Visibility.Collapsed;
        }
    }

    private void HealthAction_Click(object sender, RoutedEventArgs e)
    {
        if (_healthActionMode == "register")
        {
            var setup = Path.Combine(AppContext.BaseDirectory, "PewView.NativeSetup.exe");
            try
            {
                Process.Start(new ProcessStartInfo(setup, "--register") { UseShellExecute = true, Verb = "runas" })?.WaitForExit(15000);
                RunHealthCheck();
            }
            catch (Exception ex)
            {
                StatusTextBlock.Text = $"Repair failed: {ex.Message}";
            }
        }
        else if (_healthActionMode == "defaults")
        {
            SetDefaultApps_Click(sender, e);
        }
    }

    private void LoadViewers()
    {
        var config = _configurationStore.Load();
        var pdfCandidates = _viewerDiscovery.FindInstalledViewers();
        var xmlCandidates = _viewerDiscovery.FindInstalledXmlViewers();
        var htmlCandidates = _viewerDiscovery.FindInstalledHtmlViewers();
        var imageCandidates = _viewerDiscovery.FindInstalledImageViewers();
        var vectorCandidates = _viewerDiscovery.FindInstalledVectorViewers();

        PopulateViewerBox(ViewerComboBox, pdfCandidates, config.ExecutablePath);
        PopulateViewerBox(XmlViewerComboBox, xmlCandidates, config.XmlExecutablePath, selectFirstIfUnset: true);
        PopulateViewerBox(HtmlViewerComboBox, htmlCandidates, config.HtmlExecutablePath, selectFirstIfUnset: true);
        PopulateViewerBox(CodeViewerComboBox, xmlCandidates, config.CodeExecutablePath ?? config.XmlExecutablePath, selectFirstIfUnset: true);
        PopulateViewerBox(ImageViewerComboBox, imageCandidates, config.ImageExecutablePath, selectFirstIfUnset: true);
        PopulateViewerBox(VectorImageViewerComboBox, vectorCandidates, config.VectorImageExecutablePath ?? config.ImageExecutablePath, selectFirstIfUnset: true);
        PopulateViewerBox(WebImageViewerComboBox, imageCandidates, config.WebImageExecutablePath ?? config.ImageExecutablePath, selectFirstIfUnset: true);
        PopulateViewerBox(ModernImageViewerComboBox, imageCandidates, config.ModernImageExecutablePath ?? config.ImageExecutablePath, selectFirstIfUnset: true);

        _additionalViewers.Clear();
        if (config.AdditionalViewers is not null)
        {
            foreach (var pair in config.AdditionalViewers)
            {
                if (pair.Value is { Count: > 0 })
                {
                    _additionalViewers[pair.Key] = [.. pair.Value];
                }
            }
        }
        ContextMenuTargetComboBox.ItemsSource = ContextMenuTargets;
        ContextMenuTargetComboBox.SelectedIndex = 0;
        RefreshContextMenuAppsList();

        OverrideExtensionComboBox.ItemsSource = new[]
        {
            ".jxl", ".webp", ".gif", ".svg", ".avif", ".heic", ".psd", ".png", ".jpg", ".exr", ".hdr", ".qoi"
        };

        _imageExtensionOverrides.Clear();
        if (config.ImageExtensionViewers is not null)
        {
            foreach (var pair in config.ImageExtensionViewers)
            {
                if (!string.IsNullOrWhiteSpace(pair.Key) && !string.IsNullOrWhiteSpace(pair.Value))
                {
                    var key = pair.Key.StartsWith('.') ? pair.Key.ToLowerInvariant() : "." + pair.Key.ToLowerInvariant();
                    _imageExtensionOverrides[key] = pair.Value;
                }
            }
        }
        RefreshOverrideList();

        _savedHtmlPreviewMode = config.HtmlPreviewMode;
        HtmlPreviewModeComboBox.ItemsSource = HtmlPreviewModes;
        HtmlPreviewModeComboBox.SelectedValue = config.HtmlPreviewMode;

        _savedPdfBadgeStyle = config.PdfBadgeStyle;
        PdfBadgeStyleComboBox.ItemsSource = PdfBadgeStyles;
        PdfBadgeStyleComboBox.SelectedValue = config.PdfBadgeStyle;

        EnablePdfThumbnailsCheckBox.IsChecked = config.EnablePdfThumbnails;
        EnableXmlThumbnailsCheckBox.IsChecked = config.EnableXmlThumbnails;
        EnableHtmlThumbnailsCheckBox.IsChecked = config.EnableHtmlThumbnails;
        EnableCodeThumbnailsCheckBox.IsChecked = config.EnableCodeThumbnails;
        EnableImageThumbnailsCheckBox.IsChecked = config.EnableImageThumbnails;

        StatusTextBlock.Text = pdfCandidates.Count == 0
            ? "No supported PDF viewers were detected. Use Browse to choose an executable."
            : "PewView renders Explorer thumbnails, shows custom file icons, and forwards opens to your selected apps.";
    }

    private void RefreshOverrideList()
    {
        ExtensionOverridesListBox.ItemsSource = _imageExtensionOverrides
            .OrderBy(p => p.Key, StringComparer.OrdinalIgnoreCase)
            .Select(p => $"{p.Key}  ->  {Path.GetFileName(p.Value)} ({p.Value})")
            .ToArray();
    }

    private static void PopulateViewerBox(
        ComboBox comboBox,
        IReadOnlyList<ViewerCandidate> candidates,
        string? configuredPath,
        bool selectFirstIfUnset = false)
    {
        comboBox.Items.Clear();
        foreach (var candidate in candidates)
        {
            comboBox.Items.Add(candidate);
        }

        if (!string.IsNullOrWhiteSpace(configuredPath))
        {
            var match = candidates.FirstOrDefault(c =>
                string.Equals(c.ExecutablePath, configuredPath, StringComparison.OrdinalIgnoreCase));
            if (match is null)
            {
                match = new ViewerCandidate(Path.GetFileNameWithoutExtension(configuredPath), configuredPath);
                comboBox.Items.Add(match);
            }

            comboBox.SelectedItem = match;
        }
        else if (selectFirstIfUnset && comboBox.Items.Count > 0)
        {
            comboBox.SelectedIndex = 0;
        }
    }

    private void BrowseButton_Click(object sender, RoutedEventArgs e) =>
        BrowseForExecutable(ViewerComboBox, "Choose a PDF viewer");

    private void BrowseXmlButton_Click(object sender, RoutedEventArgs e) =>
        BrowseForExecutable(XmlViewerComboBox, "Choose an XML viewer or editor");

    private void BrowseHtmlButton_Click(object sender, RoutedEventArgs e) =>
        BrowseForExecutable(HtmlViewerComboBox, "Choose an HTML viewer or editor");

    private void BrowseCodeButton_Click(object sender, RoutedEventArgs e) =>
        BrowseForExecutable(CodeViewerComboBox, "Choose a code / Markdown editor");

    private void BrowseImageButton_Click(object sender, RoutedEventArgs e) =>
        BrowseForExecutable(ImageViewerComboBox, "Choose a raster/pixel image viewer");

    private void BrowseVectorImageButton_Click(object sender, RoutedEventArgs e) =>
        BrowseForExecutable(VectorImageViewerComboBox, "Choose a vector graphics viewer or editor");

    private void BrowseWebImageButton_Click(object sender, RoutedEventArgs e) =>
        BrowseForExecutable(WebImageViewerComboBox, "Choose a web/animated image viewer");

    private void BrowseModernImageButton_Click(object sender, RoutedEventArgs e) =>
        BrowseForExecutable(ModernImageViewerComboBox, "Choose a modern/HDR image viewer");

    private void AddExtensionOverride_Click(object sender, RoutedEventArgs e)
    {
        var ext = OverrideExtensionComboBox.Text.Trim();
        if (string.IsNullOrWhiteSpace(ext))
        {
            StatusTextBlock.Text = "Enter a file extension (e.g. .jxl or .psd) first.";
            return;
        }
        if (!ext.StartsWith('.'))
        {
            ext = "." + ext;
        }
        ext = ext.ToLowerInvariant();

        var exePath = OverrideExecutableTextBox.Text.Trim();
        if (string.IsNullOrWhiteSpace(exePath) || !File.Exists(exePath))
        {
            var dialog = new OpenFileDialog
            {
                Title = $"Choose an application for {ext} files",
                Filter = "Applications (*.exe)|*.exe",
                CheckFileExists = true,
                Multiselect = false
            };
            if (dialog.ShowDialog(this) != true)
            {
                return;
            }
            exePath = dialog.FileName;
            OverrideExecutableTextBox.Text = exePath;
        }

        _imageExtensionOverrides[ext] = exePath;
        RefreshOverrideList();
        StatusTextBlock.Text = $"Added override: {ext} -> {Path.GetFileName(exePath)} (click Save settings to apply).";
    }

    private void RemoveExtensionOverride_Click(object sender, RoutedEventArgs e)
    {
        if (ExtensionOverridesListBox.SelectedItem is not string selected)
        {
            return;
        }
        var spaceIndex = selected.IndexOf(' ');
        var key = spaceIndex > 0 ? selected[..spaceIndex] : selected;
        if (_imageExtensionOverrides.Remove(key))
        {
            RefreshOverrideList();
            StatusTextBlock.Text = $"Removed override for {key} (click Save settings to apply).";
        }
    }

    private void BrowseForExecutable(ComboBox targetBox, string title)
    {
        var dialog = new OpenFileDialog
        {
            Title = title,
            Filter = "Applications (*.exe)|*.exe",
            CheckFileExists = true,
            Multiselect = false
        };

        if (dialog.ShowDialog(this) == true)
        {
            var candidate = new ViewerCandidate(Path.GetFileNameWithoutExtension(dialog.FileName), dialog.FileName);
            targetBox.Items.Add(candidate);
            targetBox.SelectedItem = candidate;
        }
    }

    private void SaveButton_Click(object sender, RoutedEventArgs e)
    {
        if (ViewerComboBox.SelectedItem is not ViewerCandidate pdfViewer)
        {
            StatusTextBlock.Text = "Choose a PDF viewer before saving.";
            return;
        }

        var xmlViewer = XmlViewerComboBox.SelectedItem as ViewerCandidate;
        var htmlViewer = HtmlViewerComboBox.SelectedItem as ViewerCandidate;
        var codeViewer = CodeViewerComboBox.SelectedItem as ViewerCandidate;
        var imageViewer = ImageViewerComboBox.SelectedItem as ViewerCandidate;
        var vectorImageViewer = VectorImageViewerComboBox.SelectedItem as ViewerCandidate;
        var webImageViewer = WebImageViewerComboBox.SelectedItem as ViewerCandidate;
        var modernImageViewer = ModernImageViewerComboBox.SelectedItem as ViewerCandidate;
        var htmlMode = HtmlPreviewModeComboBox.SelectedValue is HtmlPreviewMode mode
            ? mode
            : HtmlPreviewMode.CodeSummary;
        var pdfBadgeStyle = PdfBadgeStyleComboBox.SelectedValue is PdfBadgeStyle badge
            ? badge
            : PdfBadgeStyle.TopRightPill;

        try
        {
            var previewModeChanged = htmlMode != _savedHtmlPreviewMode || pdfBadgeStyle != _savedPdfBadgeStyle;
            _configurationStore.Save(new ViewerConfiguration(
                pdfViewer.ExecutablePath,
                xmlViewer?.ExecutablePath,
                htmlViewer?.ExecutablePath,
                htmlMode,
                imageViewer?.ExecutablePath,
                vectorImageViewer?.ExecutablePath,
                webImageViewer?.ExecutablePath,
                modernImageViewer?.ExecutablePath,
                _imageExtensionOverrides.Count > 0
                    ? new Dictionary<string, string>(_imageExtensionOverrides, StringComparer.OrdinalIgnoreCase)
                    : null,
                codeViewer?.ExecutablePath,
                pdfBadgeStyle,
                _additionalViewers.Count > 0
                    ? _additionalViewers.ToDictionary(p => p.Key, p => new List<string>(p.Value), StringComparer.OrdinalIgnoreCase)
                    : null,
                EnablePdfThumbnailsCheckBox.IsChecked != false,
                EnableXmlThumbnailsCheckBox.IsChecked != false,
                EnableHtmlThumbnailsCheckBox.IsChecked != false,
                EnableCodeThumbnailsCheckBox.IsChecked != false,
                EnableImageThumbnailsCheckBox.IsChecked != false));
            _savedHtmlPreviewMode = htmlMode;
            _savedPdfBadgeStyle = pdfBadgeStyle;

            SHChangeNotify(0x08000000, 0x0000, IntPtr.Zero, IntPtr.Zero);
            StatusTextBlock.Text = $"Saved. PDF -> {pdfViewer.DisplayName} ({pdfBadgeStyle}), XML -> {xmlViewer?.DisplayName ?? "Notepad"}, HTML -> {htmlViewer?.DisplayName ?? pdfViewer.DisplayName}, Code -> {codeViewer?.DisplayName ?? "Notepad"}, Raster -> {imageViewer?.DisplayName ?? "Paint"}.";

            if (previewModeChanged)
            {
                var answer = MessageBox.Show(
                    this,
                    "HTML preview style changed. Refresh Windows Explorer's thumbnail cache now so existing HTML thumbnails update immediately?",
                    "Refresh Explorer Thumbnails",
                    MessageBoxButton.YesNo,
                    MessageBoxImage.Question);
                if (answer == MessageBoxResult.Yes)
                {
                    StartThumbnailRefresh();
                }
            }
        }
        catch (IOException exception)
        {
            StatusTextBlock.Text = $"Could not save settings: {exception.Message}";
        }
        catch (UnauthorizedAccessException exception)
        {
            StatusTextBlock.Text = $"Could not save settings: {exception.Message}";
        }
    }

    private void RefreshThumbnails_Click(object sender, RoutedEventArgs e) =>
        StartThumbnailRefresh();

    private void StartThumbnailRefresh()
    {
        var setup = Path.Combine(AppContext.BaseDirectory, "PewView.NativeSetup.exe");
        try
        {
            Process.Start(new ProcessStartInfo(setup, "--refresh-thumbnails")
            {
                UseShellExecute = true,
                Verb = "runas"
            });
            StatusTextBlock.Text = "Explorer thumbnail cache refresh started.";
        }
        catch (Exception exception)
        {
            StatusTextBlock.Text = $"Could not refresh thumbnails: {exception.Message}";
        }
    }

    private void OpenInstallFolder_Click(object sender, RoutedEventArgs e)
    {
        Process.Start(new ProcessStartInfo("explorer.exe", AppContext.BaseDirectory)
        {
            UseShellExecute = true
        });
    }

    private void Uninstall_Click(object sender, RoutedEventArgs e)
    {
        if (MessageBox.Show(this, "Remove PewView and its Explorer integration?", "Uninstall PewView",
            MessageBoxButton.YesNo, MessageBoxImage.Question) != MessageBoxResult.Yes)
        {
            return;
        }

        var installer = Path.Combine(AppContext.BaseDirectory, "PewView-Setup.exe");
        Process.Start(new ProcessStartInfo(installer, "--uninstall")
        {
            UseShellExecute = true,
            Verb = "runas"
        });
        Close();
    }

    private void SetDefaultApps_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            var uiType = Type.GetTypeFromCLSID(new Guid("1968106d-f3b5-44cf-890e-116fcb9ecef1"), throwOnError: true)!;
            var ui = (IApplicationAssociationRegistrationUI)Activator.CreateInstance(uiType)!;
            ui.LaunchAdvancedAssociationUI("PewView");
            StatusTextBlock.Text = "Opened Windows Default Apps for PewView. Select PewView for all supported extensions or click Set default.";
        }
        catch
        {
            try
            {
                Process.Start(new ProcessStartInfo("ms-settings:defaultapps") { UseShellExecute = true });
                StatusTextBlock.Text = "Opened Windows Default Apps settings. Search for PewView to set it as default.";
            }
            catch (Exception ex)
            {
                StatusTextBlock.Text = $"Could not open Windows Default Apps: {ex.Message}";
            }
        }
    }

    private void ContextMenuTargetComboBox_SelectionChanged(object sender, SelectionChangedEventArgs e) =>
        RefreshContextMenuAppsList();

    private void RefreshContextMenuAppsList()
    {
        if (ContextMenuTargetComboBox.SelectedValue is not string key)
        {
            ContextMenuAppsListBox.ItemsSource = null;
            return;
        }
        ContextMenuAppsListBox.ItemsSource = _additionalViewers.TryGetValue(key, out var list)
            ? list.Select(p => $"{Path.GetFileNameWithoutExtension(p)} ({p})").ToArray()
            : Array.Empty<string>();
    }

    private void AddContextMenuApp_Click(object sender, RoutedEventArgs e)
    {
        if (ContextMenuTargetComboBox.SelectedValue is not string key) return;
        var exePath = ContextMenuExeTextBox.Text.Trim();
        if (string.IsNullOrWhiteSpace(exePath) || !File.Exists(exePath))
        {
            var dialog = new OpenFileDialog
            {
                Title = $"Add context-menu application for {key}",
                Filter = "Applications (*.exe)|*.exe",
                CheckFileExists = true,
                Multiselect = false
            };
            if (dialog.ShowDialog(this) != true) return;
            exePath = dialog.FileName;
            ContextMenuExeTextBox.Text = exePath;
        }
        if (!_additionalViewers.TryGetValue(key, out var list))
        {
            list = [];
            _additionalViewers[key] = list;
        }
        if (!list.Any(existing => string.Equals(existing, exePath, StringComparison.OrdinalIgnoreCase)))
        {
            list.Add(exePath);
        }
        RefreshContextMenuAppsList();
        StatusTextBlock.Text = $"Added {Path.GetFileName(exePath)} to '{key}' context menu (click Save settings to apply).";
    }

    private void RemoveContextMenuApp_Click(object sender, RoutedEventArgs e)
    {
        if (ContextMenuTargetComboBox.SelectedValue is not string key || ContextMenuAppsListBox.SelectedIndex < 0) return;
        if (_additionalViewers.TryGetValue(key, out var list) && ContextMenuAppsListBox.SelectedIndex < list.Count)
        {
            list.RemoveAt(ContextMenuAppsListBox.SelectedIndex);
            if (list.Count == 0) _additionalViewers.Remove(key);
            RefreshContextMenuAppsList();
            StatusTextBlock.Text = $"Removed extra context-menu app for '{key}' (click Save settings to apply).";
        }
    }

    private void PreviewTest_DragOver(object sender, DragEventArgs e)
    {
        e.Effects = e.Data.GetDataPresent(DataFormats.FileDrop) ? DragDropEffects.Copy : DragDropEffects.None;
        e.Handled = true;
    }

    private void PreviewTest_Drop(object sender, DragEventArgs e)
    {
        if (e.Data.GetData(DataFormats.FileDrop) is string[] files && files.Length > 0 && File.Exists(files[0]))
        {
            RunPreviewTest(files[0]);
        }
    }

    private void TestPreviewFile_Click(object sender, RoutedEventArgs e)
    {
        var dialog = new OpenFileDialog
        {
            Title = "Choose a file to test PewView thumbnail rendering",
            Filter = "Supported files|*.pdf;*.xml;*.html;*.htm;*.json;*.yaml;*.yml;*.toml;*.md;*.css;*.js;*.png;*.jpg;*.jpeg;*.webp;*.jxl;*.avif;*.heic;*.svg;*.gif;*.bmp;*.qoi;*.psd|All files|*.*",
            CheckFileExists = true
        };
        if (dialog.ShowDialog(this) == true)
        {
            RunPreviewTest(dialog.FileName);
        }
    }

    private void RunPreviewTest(string filePath)
    {
        try
        {
            var sw = Stopwatch.StartNew();
            var comType = Type.GetTypeFromCLSID(new Guid("c7c68c10-7d4d-4df2-9e6b-6ab2a0dc7a02"), throwOnError: true)!;
            var provider = Activator.CreateInstance(comType)!;
            ((IInitializeWithFile)provider).Initialize(filePath, 0);
            ((IThumbnailProvider)provider).GetThumbnail(256, out var hBitmap, out _);
            sw.Stop();
            try
            {
                var source = Imaging.CreateBitmapSourceFromHBitmap(hBitmap, IntPtr.Zero, Int32Rect.Empty, BitmapSizeOptions.FromEmptyOptions());
                source.Freeze();
                PreviewTestImage.Source = source;
                PreviewTestStatusText.Text = $"{Path.GetFileName(filePath)} • {source.PixelWidth}×{source.PixelHeight} • {sw.Elapsed.TotalMilliseconds:F1} ms";
            }
            finally
            {
                DeleteObject(hBitmap);
                Marshal.ReleaseComObject(provider);
            }
        }
        catch (Exception ex)
        {
            PreviewTestStatusText.Text = $"Preview failed: {ex.Message}";
        }
    }

    private async void CheckUpdates_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            StatusTextBlock.Text = "Checking GitHub for updates...";
            using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(8) };
            http.DefaultRequestHeaders.UserAgent.ParseAdd("PewView/1.4.0");
            var json = await http.GetStringAsync("https://api.github.com/repos/MaxHartner/PewView/releases/latest");
            using var doc = JsonDocument.Parse(json);
            var tag = doc.RootElement.TryGetProperty("tag_name", out var tagProp) ? tagProp.GetString() : null;
            var url = doc.RootElement.TryGetProperty("html_url", out var urlProp) ? urlProp.GetString() : "https://github.com/MaxHartner/PewView/releases";
            if (!string.IsNullOrWhiteSpace(tag) && !string.Equals(tag, "v1.4.0", StringComparison.OrdinalIgnoreCase))
            {
                if (MessageBox.Show(this, $"A newer release ({tag}) is available on GitHub.\n\nOpen the release page?",
                    "PewView Update", MessageBoxButton.YesNo, MessageBoxImage.Information) == MessageBoxResult.Yes)
                {
                    Process.Start(new ProcessStartInfo(url!) { UseShellExecute = true });
                }
                StatusTextBlock.Text = $"Latest release on GitHub: {tag}";
            }
            else
            {
                MessageBox.Show(this, "You are running the latest version (v1.4.0).", "PewView Update", MessageBoxButton.OK, MessageBoxImage.Information);
                StatusTextBlock.Text = "PewView is up to date (v1.4.0).";
            }
        }
        catch (Exception ex)
        {
            StatusTextBlock.Text = $"Could not check for updates: {ex.Message}";
        }
    }

    private void ResetDefaults_Click(object sender, RoutedEventArgs e)
    {
        if (MessageBox.Show(this, "Reset all PewView viewer choices, overrides, and context-menu apps to defaults?",
            "Reset PewView Settings", MessageBoxButton.YesNo, MessageBoxImage.Question) != MessageBoxResult.Yes)
        {
            return;
        }
        _configurationStore.Save(ViewerConfiguration.Empty);
        LoadViewers();
        SHChangeNotify(0x08000000, 0x0000, IntPtr.Zero, IntPtr.Zero);
        StatusTextBlock.Text = "Reset to defaults. Review auto-detected viewers and click Save settings when ready.";
    }

    private void About_Click(object sender, RoutedEventArgs e)
    {
        MessageBox.Show(this, "PewView 1.4\nPDF, XML, HTML, Code & image Explorer thumbnails, custom file icons, InfoTip details, and multi-app routing.",
            "About PewView", MessageBoxButton.OK, MessageBoxImage.Information);
    }

    [ComImport]
    [Guid("b7d14566-0509-4cce-a71f-0a554233bd9b")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IInitializeWithFile
    {
        void Initialize([MarshalAs(UnmanagedType.LPWStr)] string pszFilePath, uint grfMode);
    }

    [ComImport]
    [Guid("e357fccd-a995-4576-b01f-234630154e96")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IThumbnailProvider
    {
        void GetThumbnail(uint cx, out IntPtr phbmp, out uint pdwAlpha);
    }

    [DllImport("gdi32.dll")]
    private static extern bool DeleteObject(IntPtr hObject);

    [ComImport]
    [Guid("1f76a169-f994-40ac-8fc8-0959e8874710")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IApplicationAssociationRegistrationUI
    {
        [PreserveSig]
        int LaunchAdvancedAssociationUI([MarshalAs(UnmanagedType.LPWStr)] string pszAppRegistryName);
    }

    [DllImport("shell32.dll")]
    private static extern void SHChangeNotify(int wEventId, int uFlags, IntPtr dwItem1, IntPtr dwItem2);
}
