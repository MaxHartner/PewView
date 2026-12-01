using Microsoft.Win32;
using PewView.Core;
using System.IO;
using System.Windows;
using System.Diagnostics;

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
        var candidates = _viewerDiscovery.FindInstalledViewers();
        ViewerComboBox.ItemsSource = candidates;

        var configuredPath = _configurationStore.Load().ExecutablePath;
        ViewerComboBox.SelectedValue = configuredPath;
        StatusTextBlock.Text = candidates.Count == 0
            ? "No supported viewers were detected. Use Browse to choose an executable."
            : "PewView will forward PDFs to the selected viewer.";
    }

    private void BrowseButton_Click(object sender, RoutedEventArgs e)
    {
        var dialog = new OpenFileDialog
        {
            Title = "Choose a PDF viewer",
            Filter = "Applications (*.exe)|*.exe",
            CheckFileExists = true,
            Multiselect = false
        };

        if (dialog.ShowDialog(this) == true)
        {
            var candidate = new ViewerCandidate("Custom viewer", dialog.FileName);
            ViewerComboBox.Items.Add(candidate);
            ViewerComboBox.SelectedItem = candidate;
        }
    }

    private void SaveButton_Click(object sender, RoutedEventArgs e)
    {
        if (ViewerComboBox.SelectedItem is not ViewerCandidate viewer)
        {
            StatusTextBlock.Text = "Choose a PDF viewer before saving.";
            return;
        }

        try
        {
            _configurationStore.Save(new ViewerConfiguration(viewer.ExecutablePath));
            StatusTextBlock.Text = $"Saved. PDFs will open with {viewer.DisplayName}.";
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
            MessageBox.Show(this, "PewView 1.0\nPDF thumbnails with forwarding to your selected viewer.",
                "About PewView", MessageBoxButton.OK, MessageBoxImage.Information);
        }
}