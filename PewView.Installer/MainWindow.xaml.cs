using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.IO.Compression;
using System.Windows;
using Microsoft.Win32;

namespace PewView.Installer;

public partial class MainWindow : Window
{
    private static readonly string InstallDirectory = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "PewView");

    public MainWindow() => InitializeComponent();

    private void Configure_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            var settings = Path.Combine(InstallDirectory, "PewView.Settings.exe");
            if (!File.Exists(settings))
            {
                StatusText.Text = "Install PewView first, then configure your viewer.";
                return;
            }
            Process.Start(new ProcessStartInfo(settings) { UseShellExecute = true });
        }
        catch (Exception exception)
        {
            StatusText.Text = $"Could not open configuration: {exception.Message}";
        }
    }

    private void Install_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            using var resource = Assembly.GetExecutingAssembly().GetManifestResourceStream("PewViewPayload.zip")
                ?? throw new InvalidOperationException("The installer payload is missing.");
            Directory.CreateDirectory(InstallDirectory);
            var installedSetup = Path.Combine(InstallDirectory, "PewView-Setup.exe");
            if (!string.Equals(Environment.ProcessPath, installedSetup, StringComparison.OrdinalIgnoreCase))
            {
                File.Copy(Environment.ProcessPath!, installedSetup, true);
            }
            using var archive = new ZipArchive(resource, ZipArchiveMode.Read);
            foreach (var entry in archive.Entries)
            {
                var destination = Path.GetFullPath(Path.Combine(InstallDirectory, entry.FullName));
                if (!destination.StartsWith(Path.GetFullPath(InstallDirectory) + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase))
                    throw new InvalidDataException("The installer payload contains an invalid path.");
                if (string.IsNullOrEmpty(entry.Name))
                {
                    Directory.CreateDirectory(destination);
                    continue;
                }
                Directory.CreateDirectory(Path.GetDirectoryName(destination)!);
                entry.ExtractToFile(destination, true);
            }
            var setup = Path.Combine(InstallDirectory, "PewView.NativeSetup.exe");
            using var setupProcess = Process.Start(new ProcessStartInfo(setup)
            {
                UseShellExecute = true,
                Verb = "runas"
            });
            setupProcess?.WaitForExit();
            if (setupProcess is null || setupProcess.ExitCode != 0)
            {
                throw new InvalidOperationException("PewView could not complete Explorer registration.");
            }
            CreateStartMenuShortcut(installedSetup);
            using (var uninstall = Registry.CurrentUser.CreateSubKey(
                @"Software\Microsoft\Windows\CurrentVersion\Uninstall\PewView"))
            {
                uninstall!.SetValue("DisplayName", "PewView");
                uninstall.SetValue("DisplayVersion", "1.0.0");
                uninstall.SetValue("Publisher", "PewView");
                uninstall.SetValue("InstallLocation", InstallDirectory);
                uninstall.SetValue("DisplayIcon", installedSetup);
                uninstall.SetValue("UninstallString", $"\"{installedSetup}\" --uninstall");
                uninstall.SetValue("NoModify", 1, RegistryValueKind.DWord);
                uninstall.SetValue("NoRepair", 1, RegistryValueKind.DWord);
            }
            StatusText.Text = "PewView is installed. You can now configure your PDF viewer.";
            Process.Start(new ProcessStartInfo(Path.Combine(InstallDirectory, "PewView.Settings.exe")) { UseShellExecute = true });
        }
        catch (Exception exception)
        {
            StatusText.Text = $"Installation failed: {exception.Message}";
        }
    }

    private static void CreateStartMenuShortcut(string installedSetup)
    {
        var settings = Path.Combine(InstallDirectory, "PewView.Settings.exe");
        var programsDirectory = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.StartMenu),
            "Programs",
            "PewView");
        Directory.CreateDirectory(programsDirectory);

        var shortcutPath = Path.Combine(programsDirectory, "PewView.lnk");
        var shellType = Type.GetTypeFromProgID("WScript.Shell")
            ?? throw new InvalidOperationException("Windows could not create the PewView Start Menu shortcut.");
        dynamic shell = Activator.CreateInstance(shellType)
            ?? throw new InvalidOperationException("Windows could not create the PewView Start Menu shortcut.");
        dynamic shortcut = shell.CreateShortcut(shortcutPath);
        shortcut.TargetPath = settings;
        shortcut.WorkingDirectory = InstallDirectory;
        shortcut.Description = "Configure PewView PDF thumbnails and viewer forwarding";
        shortcut.IconLocation = $"{installedSetup},0";
        shortcut.Save();
    }
}
