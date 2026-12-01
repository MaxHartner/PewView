using Microsoft.Win32;
using System.Diagnostics;
using System.IO;
using System.Windows;

namespace PewView.Installer;

public partial class App : Application
{
    protected override void OnStartup(StartupEventArgs e)
    {
        if (e.Args.Any(a => string.Equals(a, "--uninstall", StringComparison.OrdinalIgnoreCase)))
        {
            Uninstall();
            Shutdown();
            return;
        }

        base.OnStartup(e);
    }

    private static void Uninstall()
    {
        var installDirectory = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "PewView");
        var setup = Path.Combine(installDirectory, "PewView.NativeSetup.exe");
        if (File.Exists(setup))
        {
            using var process = Process.Start(new ProcessStartInfo(setup, "--uninstall")
            {
                UseShellExecute = true,
                Verb = "runas"
            });
            process?.WaitForExit();
        }

        using (var uninstallKey = Registry.CurrentUser.OpenSubKey(
            @"Software\Microsoft\Windows\CurrentVersion\Uninstall\PewView", writable: true))
        {
            uninstallKey?.Dispose();
        }
        Registry.CurrentUser.DeleteSubKeyTree(
            @"Software\Microsoft\Windows\CurrentVersion\Uninstall\PewView", throwOnMissingSubKey: false);

        var shortcutDirectory = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.StartMenu),
            "Programs",
            "PewView");
        if (Directory.Exists(shortcutDirectory))
        {
            Directory.Delete(shortcutDirectory, recursive: true);
        }

        var currentProcess = Environment.ProcessPath;
        if (string.IsNullOrWhiteSpace(currentProcess)) return;
        var command = $"/c timeout /t 2 /nobreak >nul & rmdir /s /q \"{installDirectory}\"";
        Process.Start(new ProcessStartInfo("cmd.exe", command)
        {
            UseShellExecute = false,
            CreateNoWindow = true
        });
    }
}
