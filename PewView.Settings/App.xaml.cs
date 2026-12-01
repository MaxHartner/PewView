using PewView.Core;
using System.IO;
using System.Windows;

namespace PewView.Settings;

/// <summary>
/// Interaction logic for App.xaml
/// </summary>
public partial class App : Application
{
    protected override void OnStartup(StartupEventArgs e)
    {
        if (e.Args.Length > 0)
        {
            try
            {
                new FileOpenService().Open(e.Args[0], new JsonConfigurationStore().Load());
            }
            catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or InvalidOperationException or FileNotFoundException)
            {
                MessageBox.Show(exception.Message, "PewView", MessageBoxButton.OK, MessageBoxImage.Error);
            }

            Shutdown();
            return;
        }

        base.OnStartup(e);
    }
}
