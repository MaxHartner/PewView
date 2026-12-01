using Microsoft.Win32;
using PewView.Core;
using System.Diagnostics;
using System.IO;
using System.Windows;
using System.Windows.Controls;

namespace PewView.Settings;

/// <summary>
/// Interaction logic for MainWindow.xaml
/// </summary>
public partial class MainWindow : Window
{
    private readonly IConfigurationStore _configurationStore = new JsonConfigurationStore();
    private readonly IViewerDiscovery _viewerDiscovery = new WindowsViewerDiscovery();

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

        PopulateViewerBox(ViewerComboBox, pdfCandidates, config.ExecutablePath);
        PopulateViewerBox(XmlViewerComboBox, xmlCandidates, config.XmlExecutablePath, selectFirstIfUnset: true);

        StatusTextBlock.Text = pdfCandidates.Count == 0
            ? "No supported PDF viewers were detected. Use Browse to choose an executable."
            : "PewView will render Explorer thumbnails, show custom file icons, and forward opens to your selected apps.";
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

        try
        {
            _configurationStore.Save(new ViewerConfiguration(
                pdfViewer.ExecutablePath,
                xmlViewer?.ExecutablePath));
            StatusTextBlock.Text = xmlViewer is not null
                ? $"Saved. PDFs open with {pdfViewer.DisplayName} and XML files open with {xmlViewer.DisplayName}."
                : $"Saved. PDFs will open with {pdfViewer.DisplayName}.";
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

    private void RefreshThumbnails_Click(object sender, RoutedEventArgs e)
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
        MessageBox.Show(this, "PewView 1.1\nPDF & XML Explorer thumbnails, custom file icons, and viewer forwarding.",
            "About PewView", MessageBoxButton.OK, MessageBoxImage.Information);
    }
}
