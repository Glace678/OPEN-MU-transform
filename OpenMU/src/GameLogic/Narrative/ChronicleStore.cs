// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameLogic.Narrative;

using System.IO;
using System.Text.Json;
using System.Threading;

/// <summary>Independent projections on a local durable volume. Interprocess lease + atomic rename protects CAS.</summary>
public sealed class ChronicleStore
{
    private const int MaxFile = 4 * 1024 * 1024;
    private readonly string _root;
    public ChronicleStore(string root) => this._root = Path.GetFullPath(root);

    public async Task<WorldChronicle?> ReadAsync(string id, CancellationToken token)
    {
        var path = this.PathFor(id);
        try
        {
            using var stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete, 8192, true);
            if (stream.Length > MaxFile) throw new InvalidDataException("Oversized chronicle.");
            return await JsonSerializer.DeserializeAsync<WorldChronicle>(stream, cancellationToken: token).ConfigureAwait(false)
                ?? throw new InvalidDataException("Empty chronicle.");
        }
        catch (FileNotFoundException) { return null; }
        catch (DirectoryNotFoundException) { return null; }
    }

    public async Task<bool> CommitAsync(string id, long expected, WorldChronicle next, CancellationToken token)
    {
        var path = this.PathFor(id);
        Directory.CreateDirectory(this._root);
        FileStream lease;
        try { lease = new FileStream(path + ".lock", FileMode.OpenOrCreate, FileAccess.Write, FileShare.None); }
        catch (IOException) { return false; }
        using (lease)
        {
            if ((await this.ReadAsync(id, token).ConfigureAwait(false))?.Revision is { } revision ? revision != expected : expected != 0) return false;
            next.Revision = checked(expected + 1);
            var temp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
            try
            {
                using (var stream = new FileStream(temp, FileMode.CreateNew, FileAccess.Write, FileShare.None, 8192, true))
                {
                    await JsonSerializer.SerializeAsync(stream, next, cancellationToken: token).ConfigureAwait(false);
                    if (stream.Length > MaxFile) throw new InvalidDataException("Chronicle capacity reached.");
                    await stream.FlushAsync(token).ConfigureAwait(false);
                    SyncToDisk(stream);
                }
                token.ThrowIfCancellationRequested();
                File.Move(temp, path, true);
                return true;
            }
            finally { File.Delete(temp); }
        }
    }

    // FileStream has no async fsync; this runs on a bounded chronicle worker, never the game or connection loop.
    private static void SyncToDisk(FileStream stream) => stream.Flush(true);

    private string PathFor(string id) => Path.Combine(this._root, NarrativeText.Digest(id) + ".json");
}
