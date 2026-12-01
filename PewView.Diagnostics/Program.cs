using PewView.Core;
using PewView.Diagnostics;
using System.Buffers.Binary;
using System.Diagnostics;
using System.Drawing;
using System.IO.Pipes;
using System.Text;

if (args.Length == 1 && string.Equals(args[0], "--server", StringComparison.OrdinalIgnoreCase))
{
    return await RunPipeServerAsync();
}

if (args.Length < 2)
{
    Console.Error.WriteLine("Usage: PewView.Diagnostics.exe <input> <output.png|--raw> [--size <pixels>] [--html-mode code|rendered]");
    return 2;
}

try
{
    var size = 512;
    var rawMode = string.Equals(args[1], "--raw", StringComparison.OrdinalIgnoreCase);
    HtmlPreviewMode? htmlModeOverride = null;

    for (var i = 2; i < args.Length; i++)
    {
        if (string.Equals(args[i], "--size", StringComparison.OrdinalIgnoreCase) && i + 1 < args.Length
            && int.TryParse(args[i + 1], out var parsedSize))
        {
            size = parsedSize;
            i++;
        }
        else if (string.Equals(args[i], "--html-mode", StringComparison.OrdinalIgnoreCase) && i + 1 < args.Length)
        {
            htmlModeOverride = string.Equals(args[i + 1], "rendered", StringComparison.OrdinalIgnoreCase)
                ? HtmlPreviewMode.RenderedPage
                : HtmlPreviewMode.CodeSummary;
            i++;
        }
    }

    var inputPath = args[0];
    var htmlMode = htmlModeOverride ?? new JsonConfigurationStore().Load().HtmlPreviewMode;
    using var htmlPageRenderer = new HtmlPageThumbnailRenderer();
    var pdfRenderer = new Lazy<PdfThumbnailRenderer>(() => new PdfThumbnailRenderer());
    var xmlRenderer = new Lazy<XmlThumbnailRenderer>(() => new XmlThumbnailRenderer());
    var htmlCodeRenderer = new Lazy<HtmlCodeThumbnailRenderer>(() => new HtmlCodeThumbnailRenderer());
    var imageRenderer = new Lazy<ImageThumbnailRenderer>(() => new ImageThumbnailRenderer());

    using var image = RenderThumbnail(
        inputPath,
        size,
        htmlMode,
        htmlPageRenderer,
        pdfRenderer,
        xmlRenderer,
        htmlCodeRenderer,
        imageRenderer,
        new object());

    if (rawMode)
    {
        using var stdout = Console.OpenStandardOutput();
        RawBitmapWriter.WriteFrame(image, stdout);
        stdout.Flush();
    }
    else
    {
        image.Save(args[1], System.Drawing.Imaging.ImageFormat.Png);
        Console.WriteLine($"Rendered thumbnail: {args[1]}");
    }

    return 0;
}
catch (Exception exception)
{
    Console.Error.WriteLine($"{exception.GetType().Name}: {exception.Message}");
    return 1;
}

static Bitmap RenderThumbnail(
    string inputPath,
    int size,
    HtmlPreviewMode htmlMode,
    HtmlPageThumbnailRenderer htmlPageRenderer,
    Lazy<PdfThumbnailRenderer> pdfRenderer,
    Lazy<XmlThumbnailRenderer> xmlRenderer,
    Lazy<HtmlCodeThumbnailRenderer> htmlCodeRenderer,
    Lazy<ImageThumbnailRenderer> imageRenderer,
    object pdfLock)
{
    var kind = ThumbnailKindDetector.Detect(inputPath);
    switch (kind)
    {
        case SupportedThumbnailKind.Pdf:
            lock (pdfLock)
            {
                return pdfRenderer.Value.Render(inputPath, size);
            }
        case SupportedThumbnailKind.Xml:
            return xmlRenderer.Value.Render(inputPath, size);
        case SupportedThumbnailKind.Html:
            return htmlMode == HtmlPreviewMode.RenderedPage
                ? htmlPageRenderer.Render(inputPath, size)
                : htmlCodeRenderer.Value.Render(inputPath, size);
        case SupportedThumbnailKind.Image:
            return imageRenderer.Value.Render(inputPath, size);
        default:
            throw new NotSupportedException($"Unsupported file type for thumbnail rendering: {Path.GetExtension(inputPath)}");
    }
}

static async Task<int> RunPipeServerAsync()
{
    var sessionId = Process.GetCurrentProcess().SessionId;
    using var singleInstance = new Mutex(initiallyOwned: true, $"Local\\PewViewRendererServer_{sessionId}", out var createdNew);
    if (!createdNew)
    {
        return 0;
    }

    var pipeName = $"PewViewRendererV1_{sessionId}";
    var configStore = new JsonConfigurationStore();
    var settingsPath = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        "PewView",
        "settings.json");

    var configLock = new object();
    var cachedConfig = configStore.Load();
    var cachedWriteTime = File.Exists(settingsPath) ? File.GetLastWriteTimeUtc(settingsPath) : DateTime.MinValue;

    HtmlPreviewMode GetHtmlMode()
    {
        lock (configLock)
        {
            var currentWriteTime = File.Exists(settingsPath) ? File.GetLastWriteTimeUtc(settingsPath) : DateTime.MinValue;
            if (currentWriteTime != cachedWriteTime)
            {
                cachedWriteTime = currentWriteTime;
                cachedConfig = configStore.Load();
            }

            return cachedConfig.HtmlPreviewMode;
        }
    }

    using var htmlPageRenderer = new HtmlPageThumbnailRenderer();
    var pdfRenderer = new Lazy<PdfThumbnailRenderer>(() => new PdfThumbnailRenderer());
    var xmlRenderer = new Lazy<XmlThumbnailRenderer>(() => new XmlThumbnailRenderer());
    var htmlCodeRenderer = new Lazy<HtmlCodeThumbnailRenderer>(() => new HtmlCodeThumbnailRenderer());
    var imageRenderer = new Lazy<ImageThumbnailRenderer>(() => new ImageThumbnailRenderer());
    var pdfLock = new object();

    const long idleTimeoutTicks = 15_000L * TimeSpan.TicksPerMillisecond;
    var lastActivityTicks = DateTime.UtcNow.Ticks;
    var activeRequests = 0;
    var completedCount = 0;

    while (true)
    {
        if (Volatile.Read(ref activeRequests) == 0
            && DateTime.UtcNow.Ticks - Volatile.Read(ref lastActivityTicks) > idleTimeoutTicks)
        {
            break;
        }

        var server = new NamedPipeServerStream(
            pipeName,
            PipeDirection.InOut,
            16,
            PipeTransmissionMode.Byte,
            PipeOptions.Asynchronous);

        try
        {
            using var acceptCts = new CancellationTokenSource(TimeSpan.FromSeconds(2));
            await server.WaitForConnectionAsync(acceptCts.Token).ConfigureAwait(false);
        }
        catch (OperationCanceledException)
        {
            await server.DisposeAsync().ConfigureAwait(false);
            continue;
        }
        catch
        {
            await server.DisposeAsync().ConfigureAwait(false);
            break;
        }

        Interlocked.Exchange(ref lastActivityTicks, DateTime.UtcNow.Ticks);
        Interlocked.Increment(ref activeRequests);

        _ = Task.Run(async () =>
        {
            try
            {
                await using (server)
                {
                    var reqHeader = new byte[8];
                    if (!await ReadExactAsync(server, reqHeader).ConfigureAwait(false))
                    {
                        return;
                    }

                    var size = BinaryPrimitives.ReadInt32LittleEndian(reqHeader.AsSpan(0, 4));
                    var pathLen = BinaryPrimitives.ReadInt32LittleEndian(reqHeader.AsSpan(4, 4));
                    if (pathLen <= 0 || pathLen > 32768)
                    {
                        RawBitmapWriter.WriteError(server, 2);
                        return;
                    }

                    var pathBytes = new byte[pathLen];
                    if (!await ReadExactAsync(server, pathBytes).ConfigureAwait(false))
                    {
                        return;
                    }

                    var filePath = Encoding.UTF8.GetString(pathBytes);
                    try
                    {
                        using var image = RenderThumbnail(
                            filePath,
                            size,
                            GetHtmlMode(),
                            htmlPageRenderer,
                            pdfRenderer,
                            xmlRenderer,
                            htmlCodeRenderer,
                            imageRenderer,
                            pdfLock);
                        using var buffer = new MemoryStream((image.Width * image.Height * 4) + 12);
                        RawBitmapWriter.WriteFrame(image, buffer);
                        buffer.Position = 0;
                        await buffer.CopyToAsync(server).ConfigureAwait(false);
                        await server.FlushAsync().ConfigureAwait(false);
                    }
                    catch
                    {
                        RawBitmapWriter.WriteError(server, 1);
                        await server.FlushAsync().ConfigureAwait(false);
                    }
                }
            }
            catch
            {
                // Ignore broken client pipes.
            }
            finally
            {
                if (Interlocked.Increment(ref completedCount) % 16 == 0)
                {
                    GC.Collect(1, GCCollectionMode.Optimized, blocking: false);
                }
                Interlocked.Exchange(ref lastActivityTicks, DateTime.UtcNow.Ticks);
                Interlocked.Decrement(ref activeRequests);
            }
        });
    }

    return 0;
}

static async Task<bool> ReadExactAsync(Stream stream, byte[] buffer)
{
    var offset = 0;
    while (offset < buffer.Length)
    {
        var read = await stream.ReadAsync(buffer.AsMemory(offset, buffer.Length - offset)).ConfigureAwait(false);
        if (read == 0)
        {
            return false;
        }

        offset += read;
    }

    return true;
}
