// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 翻译故事命令、响应和面板的线协议。
// StoryWire 的编码和解析入口
// 与客户端编年史 UI 使用相同字节契约。
// 禁止改变字段布局、包长、编码和上限。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.Buffers.Binary;

/// <summary>Versioned duplex Season 6 wire. No extension traffic without an explicit reader request.</summary>
public static class StoryWire
{
    public const byte Code = 0xED, Version = 1, Request = 1, Page = 2, Cue = 3, Panel = 4;
    public const int Header = 13, PageBytes = 192, MaxPages = 48, MaxRequest = 768;
    private static readonly UTF8Encoding Strict = new(false, true);

    public static bool TryRequest(ReadOnlySpan<byte> b, out uint id, out string command)
    {
        id = 0; command = string.Empty;
        if (b.Length <= Header || b.Length > Header + MaxRequest || b[0] != 0xC2
            || BinaryPrimitives.ReadUInt16BigEndian(b[1..]) != b.Length ||
            b[3] != Code || b[4] != Version || b[5] != Request || b[10] != 0 || b[11] != 0 || b[12] != 1) return false;
        id = BinaryPrimitives.ReadUInt32LittleEndian(b[6..]);
        if (id == 0) return false;
        try { command = Strict.GetString(b[Header..]); return !command.Any(char.IsControl); }
        catch (DecoderFallbackException) { return false; }
    }

    // @language is an optional capability on the existing v1 request. Legacy callers always remain accepted.
    public static bool SplitLocale(string request, out string? language, out string command)
    {
        language = null; command = request;
        if (!request.StartsWith('@')) return true;
        var delimiter = request.IndexOf(' ');
        if (delimiter <= 1 || delimiter >= request.Length - 1 || !NarrativeLocale.TryCode(request[1..delimiter],
            out var code)) return false;
        language = code; command = request[(delimiter + 1)..];
        return true;
    }

    public static byte[] PanelFrame(uint id, ChroniclePanel panel)
    {
        string Field(string s) => NarrativeText.Limit(new string(s.Where(c => !char.IsControl(c)).ToArray()),240);
        var text = Field(panel.Title) + "\n" + Field(panel.World) + "\n" + Field(panel.Objective);
        var b = new byte[Header + Encoding.UTF8.GetByteCount(text)];
        b[0] = 0xC2; BinaryPrimitives.WriteUInt16BigEndian(b.AsSpan(1),(ushort)b.Length);
        b[3] = Code; b[4] = Version; b[5] = Panel; b[12] = 1;
        BinaryPrimitives.WriteUInt32LittleEndian(b.AsSpan(6),id);
        Encoding.UTF8.GetBytes(text,b.AsSpan(Header));
        return b;
    }

    public static IEnumerable<byte[]> Pages(uint id, string text, bool cue = false)
    {
        if (id == 0) throw new ArgumentOutOfRangeException(nameof(id));
        var left = NarrativeText.Limit(text, cue ? PageBytes : (PageBytes - 3) * MaxPages);
        ushort part = 0;
        do
        {
            var piece = NarrativeText.Limit(left, PageBytes);
            left = left[piece.Length..];
            var data = new byte[Header + Encoding.UTF8.GetByteCount(piece)];
            data[0] = 0xC2;
            BinaryPrimitives.WriteUInt16BigEndian(data.AsSpan(1), (ushort)data.Length);
            data[3] = Code; data[4] = Version; data[5] = cue ? Cue : Page;
            BinaryPrimitives.WriteUInt32LittleEndian(data.AsSpan(6), id);
            BinaryPrimitives.WriteUInt16LittleEndian(data.AsSpan(10), part++);
            data[12] = left.Length == 0 ? (byte)1 : (byte)0;
            Encoding.UTF8.GetBytes(piece, data.AsSpan(Header));
            yield return data;
        }
        while (left.Length != 0);
    }
}
