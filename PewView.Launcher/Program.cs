using PewView.Core;
using System.IO;
using System.Windows;

if (args.Length != 1)
{
    MessageBox.Show("PewView Launcher expects one PDF file path.", "PewView", MessageBoxButton.OK, MessageBoxImage.Error);
    return 2;
}

try
{
    new PdfOpenService().Open(args[0], new JsonConfigurationStore().Load());
    return 0;
}
catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or InvalidOperationException or FileNotFoundException)
{
    MessageBox.Show(exception.Message, "PewView", MessageBoxButton.OK, MessageBoxImage.Error);
    return 1;
}
