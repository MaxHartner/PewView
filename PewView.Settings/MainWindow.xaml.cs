using Microsoft.Win32;
using PewView.Core;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Controls;

namespace PewView.Settings;

/// <summary>
/// Interaction logic for MainWindow.xaml
/// </summary>
public partial class MainWindow : Window
{
    private sealed record HtmlPreviewModeOption(string DisplayName, HtmlPreviewMode Mode);

    private static readonly HtmlPreviewModeOption[] HtmlPreviewModes =
    [
        new("Code summary card (fast, ~4 ms, distinct HTML badge & tags)", HtmlPreviewMode.CodeSummary),
        new("Rendered page (live WebView2 snapshot, slower)", HtmlPreviewMode.RenderedPage)
    ];

    private readonly IConfigurationStore _configurationStore = new JsonConfigurationStore();
    private readonly IViewerDiscovery _viewerDiscovery = new WindowsViewerDiscovery();
    private HtmlPreviewMode _savedHtmlPreviewMode = HtmlPreviewMode.CodeSummary;

    public MainWindow()
    {
        InitializeComponent();
        LoadViewers();
    }

    private void LoadViewers()
    {
        var config = _configurationStore.Load();
        var pdfCandidates = _viewerDiscovery.FindInstalledViewers();
        var xmlCandidates = _viewerDiscovery.FindInstalledXmlViewers();
        var htmlCandidates = _viewerDiscovery.FindInstalledHtmlViewers();
        var imageCandidates = _viewerDiscovery.FindInstalledImageViewers();

        PopulateViewerBox(ViewerComboBox, pdfCandidates, config.ExecutablePath);
        PopulateViewerBox(XmlViewerComboBox, xmlCandidates, config.XmlExecutablePath, selectFirstIfUnset: true);
        PopulateViewerBox(HtmlViewerComboBox, htmlCandidates, config.HtmlExecutablePath, selectFirstIfUnset: true);
        PopulateViewerBox(ImageViewerComboBox, imageCandidates, config.ImageExecutablePath, selectFirstIfUnset: true);

        _savedHtmlPreviewMode = config.HtmlPreviewMode;
        HtmlPreviewModeComboBox.ItemsSource = HtmlPreviewModes;
        HtmlPreviewModeComboBox.SelectedValue = config.HtmlPreviewMode;

        StatusTextBlock.Text = pdfCandidates.Count == 0
            ? "No supported PDF viewers were detected. Use Browse to choose an executable."
            : "PewView renders Explorer thumbnails, shows custom file icons, and forwards opens to your selected apps.";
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

    private void BrowseImageButton_Click(object sender, RoutedEventArgs e) =>
        BrowseForExecutable(ImageViewerComboBox, "Choose an image viewer");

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
        var imageViewer = ImageViewerComboBox.SelectedItem as ViewerCandidate;
        var htmlMode = HtmlPreviewModeComboBox.SelectedValue is HtmlPreviewMode mode
            ? mode
            : HtmlPreviewMode.CodeSummary;

        try
        {
            var previewModeChanged = htmlMode != _savedHtmlPreviewMode;
            _configurationStore.Save(new ViewerConfiguration(
                pdfViewer.ExecutablePath,
                xmlViewer?.ExecutablePath,
                htmlViewer?.ExecutablePath,
                htmlMode,
                imageViewer?.ExecutablePath));
            _savedHtmlPreviewMode = htmlMode;

            SHChangeNotify(0x08000000, 0x0000, IntPtr.Zero, IntPtr.Zero);
            StatusTextBlock.Text = $"Saved. PDF -> {pdfViewer.DisplayName}, XML -> {xmlViewer?.DisplayName ?? "Notepad"}, HTML -> {htmlViewer?.DisplayName ?? pdfViewer.DisplayName} ({(htmlMode == HtmlPreviewMode.RenderedPage ? "Rendered" : "Code summary")}), Images -> {imageViewer?.DisplayName ?? "Paint"}.";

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

    private void About_Click(object sender, RoutedEventArgs e)
    {
        MessageBox.Show(this, "PewView 1.3\nPDF, XML, HTML & image Explorer thumbnails, custom file icons, and viewer forwarding.",
            "About PewView", MessageBoxButton.OK, MessageBoxImage.Information);
    }

    [DllImport("shell32.dll")]
    private static extern void SHChangeNotify(int wEventId, int uFlags, IntPtr dwItem1, IntPtr dwItem2);
}
