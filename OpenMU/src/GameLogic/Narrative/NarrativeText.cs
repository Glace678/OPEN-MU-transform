// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 限制叙事文本并派生不透明的摘要标识。
// Limit、Digest
// 模型提示、持久化键及线上命令都用这些约束。
// 保持 UTF-8 边界与摘要字节一致。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.Security.Cryptography;

/// <summary>All size limits are on complete scalar values encoded as UTF-8, not UTF-16 code units.</summary>
public static class NarrativeText
{
    public static string Limit(string value, int bytes)
    {
        var used = 0;
        var chars = 0;
        foreach (var rune in value.EnumerateRunes())
        {
            if (used + rune.Utf8SequenceLength > bytes) break;
            used += rune.Utf8SequenceLength;
            chars += rune.Utf16SequenceLength;
        }
        return value[..chars];
    }

    public static string Digest(string text) => Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes(text)));
}
