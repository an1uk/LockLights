using System;
using System.Buffers.Binary;
using System.IO;
using System.IO.Compression;

namespace LockLightsDock;

/// <summary>Makes a small PNG of a round indicator: a filled dot in the
/// lock's colour when on, a grey ring when off. Written by hand (a few
/// dozen lines) so the add-on needs no imaging library.</summary>
internal static class DotIcon
{
    private const int Size = 32;

    public static byte[] Png(uint rgb, bool on)
    {
        // RGBA rows, each preceded by PNG filter byte 0.
        var raw = new byte[Size * ((Size * 4) + 1)];
        float c = (Size - 1) / 2f, outer = (Size / 2f) - 3f, inner = outer - 3f;
        byte r = (byte)(rgb >> 16), g = (byte)(rgb >> 8), b = (byte)rgb;
        for (int y = 0; y < Size; y++)
        {
            int row = y * ((Size * 4) + 1);
            for (int x = 0; x < Size; x++)
            {
                float d = MathF.Sqrt(((x - c) * (x - c)) + ((y - c) * (y - c)));
                float a = Math.Clamp(outer + 0.5f - d, 0, 1);       // anti-aliased edge
                if (!on)
                {
                    a *= Math.Clamp(d - inner + 0.5f, 0, 1);        // hollow: a ring
                }

                int i = row + 1 + (x * 4);
                raw[i] = r;
                raw[i + 1] = g;
                raw[i + 2] = b;
                raw[i + 3] = (byte)(a * 255);
            }
        }

        using var png = new MemoryStream();
        png.Write([0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A]);
        var ihdr = new byte[13];
        BinaryPrimitives.WriteInt32BigEndian(ihdr, Size);
        BinaryPrimitives.WriteInt32BigEndian(ihdr.AsSpan(4), Size);
        ihdr[8] = 8;  // bit depth
        ihdr[9] = 6;  // RGBA
        Chunk(png, "IHDR", ihdr);
        using (var z = new MemoryStream())
        {
            using (var zs = new ZLibStream(z, CompressionLevel.SmallestSize, true))
            {
                zs.Write(raw);
            }

            Chunk(png, "IDAT", z.ToArray());
        }

        Chunk(png, "IEND", []);
        return png.ToArray();
    }

    private static void Chunk(Stream s, string type, byte[] data)
    {
        Span<byte> head = stackalloc byte[8];
        BinaryPrimitives.WriteInt32BigEndian(head, data.Length);
        for (int k = 0; k < 4; k++)
        {
            head[4 + k] = (byte)type[k];
        }

        s.Write(head);
        s.Write(data);
        uint crc = Crc(Crc(0xFFFFFFFF, head[4..]), data) ^ 0xFFFFFFFF;
        Span<byte> tail = stackalloc byte[4];
        BinaryPrimitives.WriteUInt32BigEndian(tail, crc);
        s.Write(tail);
    }

    private static uint Crc(uint crc, ReadOnlySpan<byte> data)
    {
        foreach (byte v in data)
        {
            crc ^= v;
            for (int k = 0; k < 8; k++)
            {
                crc = (crc & 1) != 0 ? 0xEDB88320 ^ (crc >> 1) : crc >> 1;
            }
        }

        return crc;
    }
}
