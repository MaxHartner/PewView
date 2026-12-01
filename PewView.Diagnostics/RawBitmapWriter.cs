using System.Buffers.Binary;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

namespace PewView.Diagnostics;

public static class RawBitmapWriter
{
    public static void WriteFrame(Bitmap source, Stream destination)
    {
        using var pargb = source.PixelFormat == PixelFormat.Format32bppPArgb
            ? null
            : ConvertToPremultipliedArgb(source);
        var target = pargb ?? source;

        var rect = new Rectangle(0, 0, target.Width, target.Height);
        var data = target.LockBits(rect, ImageLockMode.ReadOnly, PixelFormat.Format32bppPArgb);
        try
        {
            var header = new byte[12];
            BinaryPrimitives.WriteInt32LittleEndian(header.AsSpan(0, 4), 0); // status = OK
            BinaryPrimitives.WriteInt32LittleEndian(header.AsSpan(4, 4), target.Width);
            BinaryPrimitives.WriteInt32LittleEndian(header.AsSpan(8, 4), target.Height);
            destination.Write(header, 0, header.Length);

            var rowBytes = target.Width * 4;
            var rowBuffer = new byte[rowBytes];
            for (var y = 0; y < target.Height; y++)
            {
                var rowPtr = IntPtr.Add(data.Scan0, y * data.Stride);
                Marshal.Copy(rowPtr, rowBuffer, 0, rowBytes);
                destination.Write(rowBuffer, 0, rowBytes);
            }
        }
        finally
        {
            target.UnlockBits(data);
        }
    }

    public static void WriteError(Stream destination, int statusCode = 1)
    {
        var header = new byte[12];
        BinaryPrimitives.WriteInt32LittleEndian(header.AsSpan(0, 4), statusCode);
        destination.Write(header, 0, header.Length);
    }

    private static Bitmap ConvertToPremultipliedArgb(Bitmap source)
    {
        var converted = new Bitmap(source.Width, source.Height, PixelFormat.Format32bppPArgb);
        using var g = Graphics.FromImage(converted);
        g.DrawImageUnscaled(source, 0, 0);
        return converted;
    }
}
