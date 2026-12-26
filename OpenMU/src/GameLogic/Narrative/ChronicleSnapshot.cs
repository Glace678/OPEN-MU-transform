// <copyright file="ChronicleSnapshot.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Threading;

/// <summary>A verified world revision, independent of the process locking protocol.</summary>
internal sealed record ChronicleSnapshot(byte[] Payload, string Hash, WorldChronicle World)
{
    private const int MaxFile = 4 * 1024 * 1024;

    /// <summary>Writes the checked payload and digest as one versioned envelope.</summary>
    /// <returns>The exportable envelope.</returns>
    internal byte[] Encode()
    {
        using var buffer = new MemoryStream();
        using (var writer = new Utf8JsonWriter(buffer))
        {
            writer.WriteStartObject();
            writer.WriteNumber("format", 1);
            writer.WriteString("sha256", this.Hash);
            writer.WritePropertyName("world");
            writer.WriteRawValue(this.Payload);
            writer.WriteEndObject();
        }

        return buffer.ToArray();
    }

    /// <summary>Reads the current version, or its last fully verified predecessor.</summary>
    /// <param name="path">The current timeline file.</param>
    /// <param name="token">The cancellation token.</param>
    /// <param name="verifiedHash">A digest already verified by this gate.</param>
    /// <param name="verifiedWorld">The exact state corresponding to the cached digest.</param>
    /// <returns>The selected version or null when neither file exists.</returns>
    internal static async Task<ChronicleSnapshot?> LoadAsync(
        string path,
        CancellationToken token,
        string? verifiedHash = null,
        WorldChronicle? verifiedWorld = null)
    {
        try
        {
            return await ReadOneAsync(path, token, verifiedHash, verifiedWorld).ConfigureAwait(false)
                ?? await ReadOneAsync(path + ".previous", token, verifiedHash, verifiedWorld).ConfigureAwait(false);
        }
        catch (Exception error) when (error is JsonException or InvalidDataException)
        {
            var previous = await ReadOneAsync(path + ".previous", token, verifiedHash, verifiedWorld)
                .ConfigureAwait(false);
            return previous ?? throw new InvalidDataException("No valid previous chronicle.", error);
        }
    }

    /// <summary>Flushes and replaces the next revision, preserving the last valid predecessor.</summary>
    /// <param name="path">The timeline file.</param>
    /// <param name="world">The new revision.</param>
    /// <param name="token">The cancellation token.</param>
    /// <returns>The new payload digest.</returns>
    internal static async Task<string> PublishAsync(string path, WorldChronicle world, CancellationToken token)
    {
        var payload = JsonSerializer.SerializeToUtf8Bytes(world);
        var next = new ChronicleSnapshot(payload, Convert.ToHexString(SHA256.HashData(payload)), world);
        var bytes = next.Encode();
        if (bytes.Length > MaxFile)
        {
            throw new InvalidDataException("Chronicle capacity reached.");
        }

        var previous = await LoadAsync(path, token).ConfigureAwait(false);
        if (previous is not null)
        {
            await AtomicWriteAsync(path + ".previous", previous.Encode(), token).ConfigureAwait(false);
        }

        await AtomicWriteAsync(path, bytes, token).ConfigureAwait(false);
        return next.Hash;
    }

    private static async Task<ChronicleSnapshot?> ReadOneAsync(
        string path,
        CancellationToken token,
        string? verifiedHash,
        WorldChronicle? verifiedWorld)
    {
        try
        {
            await using var input = new FileStream(
                path,
                FileMode.Open,
                FileAccess.Read,
                FileShare.Read | FileShare.Delete,
                8192,
                true);
            if (input.Length is <= 0 or > MaxFile)
            {
                throw new InvalidDataException("Invalid chronicle size.");
            }

            var bytes = new byte[checked((int)input.Length)];
            await input.ReadExactlyAsync(bytes, token).ConfigureAwait(false);
            return Decode(bytes, verifiedHash, verifiedWorld);
        }
        catch (FileNotFoundException)
        {
            return null;
        }
        catch (DirectoryNotFoundException)
        {
            return null;
        }
        catch (EndOfStreamException e)
        {
            throw new InvalidDataException("Incomplete chronicle.", e);
        }
    }

    private static ChronicleSnapshot Decode(byte[] bytes, string? verifiedHash, WorldChronicle? verifiedWorld)
    {
        if (bytes.AsSpan().StartsWith(Encoding.UTF8.Preamble))
        {
            bytes = bytes[Encoding.UTF8.Preamble.Length..];
        }

        using var document = JsonDocument.Parse(bytes);
        var root = document.RootElement;
        if (root.ValueKind != JsonValueKind.Object)
        {
            throw new InvalidDataException("Invalid chronicle root.");
        }

        string? expected = null;
        if (root.TryGetProperty("format", out var format))
        {
            if (format.ValueKind != JsonValueKind.Number || !format.TryGetInt32(out var version) || version != 1 ||
                !root.TryGetProperty("sha256", out var sum) || sum.ValueKind != JsonValueKind.String ||
                !root.TryGetProperty("world", out root) || root.ValueKind != JsonValueKind.Object)
            {
                throw new InvalidDataException("Invalid snapshot envelope.");
            }

            expected = sum.GetString();
        }

        // Normalize unwrapped legacy files too so a leading UTF-8 BOM never enters re-encoded envelopes.
        bytes = Encoding.UTF8.GetBytes(root.GetRawText());

        if (!root.TryGetProperty("Revision", out var revision) || revision.ValueKind != JsonValueKind.Number ||
            !revision.TryGetInt64(out var number) || number < 0)
        {
            throw new InvalidDataException("Invalid world revision.");
        }

        var actual = Convert.ToHexString(SHA256.HashData(bytes));
        if (expected is not null && !string.Equals(actual, expected, StringComparison.Ordinal))
        {
            throw new InvalidDataException("Chronicle checksum mismatch.");
        }

        // A valid hash, or an old unwrapped file, does not establish type validity.
        var world = verifiedWorld is not null && verifiedHash == actual
            ? verifiedWorld
            : JsonSerializer.Deserialize<WorldChronicle>(bytes);
        return new(bytes, actual, ValidateWorld(world));
    }

    private static WorldChronicle ValidateWorld(WorldChronicle? world)
    {
        if (world is null || world.Lore is null || world.Genre is null || world.GenreName is null ||
            world.Heroes is null || world.Legacies is null || world.Witnesses is null || world.Archives is null)
        {
            throw new InvalidDataException("Invalid world state.");
        }

        if (world.Archives.Any(archive => archive is null) || world.Legacies.Values.Any(legacy => legacy is null))
        {
            throw new InvalidDataException("Invalid world collections.");
        }

        ValidateHeroes(world.Heroes);
        ValidateWitnesses(world.Witnesses);
        return world;
    }

    private static void ValidateHeroes(Dictionary<Guid, WorldChronicle.HeroArc> heroes)
    {
        foreach (var hero in heroes.Values)
        {
            if (hero is null || hero.Anchor is null || hero.Nemeses is null || hero.Observed is null ||
                hero.Consulted is null || hero.WitnessStances is null || hero.Chapter is < 0 or > 4 ||
                hero.Nemeses.Values.Any(nemesis => nemesis is null))
            {
                throw new InvalidDataException("Invalid hero chronicle state.");
            }
        }
    }

    private static void ValidateWitnesses(WitnessNetwork witnesses)
    {
        if (witnesses.Nodes is null || witnesses.Reports is null || witnesses.Post is null ||
            witnesses.Letters is null || witnesses.Digests is null)
        {
            throw new InvalidDataException("Invalid witness network.");
        }

        if (witnesses.Post.Any(delivery => delivery is null) || witnesses.Letters.Any(letter => letter is null))
        {
            throw new InvalidDataException("Invalid witness correspondence.");
        }

        foreach (var node in witnesses.Nodes.Values)
        {
            if (node is null || node.Links is null || node.Roads is null ||
                node.Links.Values.Any(link => link is null))
            {
                throw new InvalidDataException("Invalid witness node.");
            }
        }

        foreach (var report in witnesses.Reports)
        {
            if (report is null || report.Audience is null || report.Audience.Values.Any(hearing => hearing is null))
            {
                throw new InvalidDataException("Invalid witness report.");
            }
        }

        foreach (var history in witnesses.Digests.Values)
        {
            if (history is null || history.Any(digest => digest is null || digest.Facts is null))
            {
                throw new InvalidDataException("Invalid witness digest.");
            }
        }
    }

    private static async Task AtomicWriteAsync(string path, byte[] bytes, CancellationToken token)
    {
        var temp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try
        {
            await using (var stream = new FileStream(
                temp,
                FileMode.CreateNew,
                FileAccess.Write,
                FileShare.None,
                8192,
                true))
            {
                await stream.WriteAsync(bytes, token).ConfigureAwait(false);
                await stream.FlushAsync(token).ConfigureAwait(false);
                RandomAccess.FlushToDisk(stream.SafeFileHandle);
            }

            token.ThrowIfCancellationRequested();
            File.Move(temp, path, overwrite: true);
        }
        finally
        {
            File.Delete(temp);
        }
    }
}
