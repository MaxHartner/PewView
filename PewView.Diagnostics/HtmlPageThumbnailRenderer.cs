using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.WinForms;
using PewView.Core;
using System.Collections.Concurrent;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;

namespace PewView.Diagnostics;

public sealed class HtmlPageThumbnailRenderer : IDisposable
{
    private const int ViewportWidth = 512;
    private const int ViewportHeight = 418;
    private const int NavigationTimeoutMs = 2000;

    private readonly HtmlCodeThumbnailRenderer _fallbackRenderer = new();
    private readonly BlockingCollection<RenderJob> _jobs = new();
    private Thread? _staThread;
    private readonly object _initLock = new();
    private bool _disposed;

    private sealed record RenderJob(string FilePath, int Size, TaskCompletionSource<Bitmap> Completion);

    public Bitmap Render(string filePath, int requestedSize)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(filePath);
        if (!File.Exists(filePath))
        {
            throw new FileNotFoundException("The HTML file could not be found.", filePath);
        }

        var size = Math.Clamp(requestedSize, 32, 1024);
        if (size < 64 || !HtmlPreviewBuilder.HasRenderableTags(filePath))
        {
            return _fallbackRenderer.Render(filePath, size);
        }

        try
        {
            EnsureStaWorker();
            var tcs = new TaskCompletionSource<Bitmap>(TaskCreationOptions.RunContinuationsAsynchronously);
            _jobs.Add(new RenderJob(filePath, size, tcs));
            if (tcs.Task.Wait(NavigationTimeoutMs + 2000))
            {
                return tcs.Task.Result;
            }
        }
        catch
        {
            // Fall back cleanly to stylized HTML code card when WebView2 cannot render.
        }

        return _fallbackRenderer.Render(filePath, size);
    }

    private void EnsureStaWorker()
    {
        if (_staThread is not null)
        {
            return;
        }

        lock (_initLock)
        {
            if (_staThread is not null)
            {
                return;
            }

            using var ready = new ManualResetEventSlim(false);
            _staThread = new Thread(() => RunStaLoop(ready))
            {
                IsBackground = true,
                Name = "PewView.WebView2.STA"
            };
            _staThread.SetApartmentState(ApartmentState.STA);
            _staThread.Start();
            ready.Wait();
        }
    }

    private void RunStaLoop(ManualResetEventSlim ready)
    {
        using var hostForm = new HiddenCaptureForm();
        using var webView = new WebView2
        {
            Dock = DockStyle.Fill
        };
        hostForm.Controls.Add(webView);
        hostForm.Show();
        ready.Set();

        var context = SynchronizationContext.Current ?? new WindowsFormsSynchronizationContext();
        SynchronizationContext.SetSynchronizationContext(context);

        _ = ProcessQueueAsync(hostForm, webView);
        Application.Run(hostForm);
    }

    private async Task ProcessQueueAsync(Form hostForm, WebView2 webView)
    {
        bool initialized = false;
        while (!_disposed)
        {
            RenderJob job;
            try
            {
                job = await Task.Run(() => _jobs.Take()).ConfigureAwait(true);
            }
            catch (InvalidOperationException)
            {
                break;
            }

            try
            {
                if (!initialized)
                {
                    var userData = Path.Combine(Path.GetTempPath(), "PewView-WebView2");
                    var env = await CoreWebView2Environment.CreateAsync(null, userData).ConfigureAwait(true);
                    await webView.EnsureCoreWebView2Async(env).ConfigureAwait(true);
                    ConfigureSandboxedWebView(webView.CoreWebView2);
                    initialized = true;
                }

                var bitmap = await CapturePageAsync(webView.CoreWebView2, job.FilePath, job.Size).ConfigureAwait(true);
                job.Completion.TrySetResult(bitmap);
            }
            catch (Exception ex)
            {
                job.Completion.TrySetException(ex);
            }
        }

        if (!hostForm.IsDisposed)
        {
            hostForm.Close();
        }
    }

    private static void ConfigureSandboxedWebView(CoreWebView2 core)
    {
        core.Settings.IsScriptEnabled = false;
        core.Settings.AreDefaultScriptDialogsEnabled = false;
        core.Settings.IsWebMessageEnabled = false;
        core.Settings.AreDevToolsEnabled = false;
        core.Settings.IsStatusBarEnabled = false;

        core.AddWebResourceRequestedFilter("*", CoreWebView2WebResourceContext.All);
        core.WebResourceRequested += (_, args) =>
        {
            if (Uri.TryCreate(args.Request.Uri, UriKind.Absolute, out var uri)
                && (uri.IsFile
                    || string.Equals(uri.Scheme, "data", StringComparison.OrdinalIgnoreCase)
                    || string.Equals(uri.Scheme, "about", StringComparison.OrdinalIgnoreCase)))
            {
                return;
            }

            args.Response = core.Environment.CreateWebResourceResponse(null, 403, "Blocked", string.Empty);
        };
    }

    private static async Task<Bitmap> CapturePageAsync(CoreWebView2 core, string filePath, int size)
    {
        var navTcs = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
        void OnCompleted(object? s, CoreWebView2NavigationCompletedEventArgs e)
        {
            navTcs.TrySetResult(e.IsSuccess);
        }

        core.NavigationCompleted += OnCompleted;
        try
        {
            var ext = Path.GetExtension(filePath);
            if (string.Equals(ext, ".html", StringComparison.OrdinalIgnoreCase)
                || string.Equals(ext, ".htm", StringComparison.OrdinalIgnoreCase))
            {
                var targetUri = new Uri(Path.GetFullPath(filePath)).AbsoluteUri;
                if (string.Equals(core.Source, targetUri, StringComparison.OrdinalIgnoreCase))
                {
                    core.Reload();
                }
                else
                {
                    core.Navigate(targetUri);
                }
            }
            else
            {
                core.NavigateToString(File.ReadAllText(filePath));
            }

            var completed = await Task.WhenAny(navTcs.Task, Task.Delay(NavigationTimeoutMs)).ConfigureAwait(true);
            if (completed != navTcs.Task)
            {
                core.Stop();
            }

            await Task.Delay(15).ConfigureAwait(true);

            using var shotStream = new MemoryStream();
            await core.CapturePreviewAsync(CoreWebView2CapturePreviewImageFormat.Png, shotStream).ConfigureAwait(true);
            shotStream.Position = 0;
            using var pageShot = Image.FromStream(shotStream);
            return ComposeFramedPreview(pageShot, size);
        }
        finally
        {
            core.NavigationCompleted -= OnCompleted;
        }
    }

    private static Bitmap ComposeFramedPreview(Image pageShot, int size)
    {
        var theme = HtmlCodeThumbnailRenderer.HtmlTheme;
        var result = new Bitmap(size, size, PixelFormat.Format32bppPArgb);
        using var g = Graphics.FromImage(result);
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.InterpolationMode = InterpolationMode.HighQualityBicubic;
        g.PixelOffsetMode = PixelOffsetMode.HighQuality;
        g.Clear(Color.Transparent);

        var cardW = size * 0.90f;
        var cardH = size * 0.92f;
        var cardX = (size - cardW) / 2f;
        var cardY = (size - cardH) / 2f;
        var radius = Math.Max(3f, size * 0.08f);
        var headerH = cardH * 0.20f;

        using var cardPath = CodeCardThumbnailRenderer.CreateRoundedRectPath(cardX, cardY, cardW, cardH, radius);
        using (var bgBrush = new SolidBrush(Color.White))
        {
            g.FillPath(bgBrush, cardPath);
        }

        var state = g.Save();
        g.SetClip(cardPath);
        var viewportRect = new RectangleF(cardX, cardY + headerH, cardW, cardH - headerH);
        g.DrawImage(pageShot, viewportRect);
        g.Restore(state);

        CodeCardThumbnailRenderer.DrawHeader(g, theme, cardPath, cardX, cardY, cardW, headerH, size);

        using (var borderPen = new Pen(theme.CardBorderColor, Math.Max(1f, size * 0.014f)))
        {
            g.DrawPath(borderPen, cardPath);
        }

        return result;
    }

    public void Dispose()
    {
        if (_disposed)
        {
            return;
        }

        _disposed = true;
        _jobs.CompleteAdding();
    }

    private sealed class HiddenCaptureForm : Form
    {
        public HiddenCaptureForm()
        {
            ShowInTaskbar = false;
            FormBorderStyle = FormBorderStyle.None;
            StartPosition = FormStartPosition.Manual;
            Location = new Point(-32000, -32000);
            Size = new Size(ViewportWidth, ViewportHeight);
            ClientSize = new Size(ViewportWidth, ViewportHeight);
            Opacity = 0;
        }

        protected override CreateParams CreateParams
        {
            get
            {
                var cp = base.CreateParams;
                cp.ExStyle |= 0x00000080 | 0x08000000; // WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE
                return cp;
            }
        }
    }
}
