// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 编年史快照持久化与版本提交。
// UpdateAsync
// StoryHost 在该存储的版本协定上提交指令。
// 版本、文件锁及临时文件发布顺序不可改变。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.IO;
using System.Text.Json;
using System.Threading;

/// <summary>Per-timeline asynchronous queue, shared in-process revision cache, and cross-process atomic local-volume persistence.</summary>
public sealed class ChronicleStore
{
    private const int MaxFile = 4 * 1024 * 1024;
    private static readonly object Registry = new();
    private static readonly Dictionary<string, Gate> Gates = new(OperatingSystem.IsWindows()
        ? StringComparer.OrdinalIgnoreCase : StringComparer.Ordinal);
    private readonly string _root;
    public ChronicleStore(string root) => this._root = Path.GetFullPath(root);

    /// <summary>Do not retain the borrowed state. When Save is null, the callback promises it did not mutate that state.</summary>
    public sealed record Change<T>(T Value, WorldChronicle? Save = null, bool Retain = true);
    public Task<WorldChronicle?> ReadAsync(string id, CancellationToken token) => LoadAsync(this.PathFor(id), token);
    public Task<bool> CommitAsync(string id, long expected, WorldChronicle next, CancellationToken token) =>
        this.UpdateAsync(id, old => ValueTask.FromResult((old?.Revision ?? 0) == expected ? new Change<bool>(true, next,
            Retain:false) : new Change<bool>(false)), token);

    /// <summary>Apply once to the latest revision. Do not await inference, sends or unrelated IO in the callback.</summary>
    public async Task<T> UpdateAsync<T>(string id, Func<WorldChronicle?, ValueTask<Change<T>>> change,
        CancellationToken token)
    {
        var path = this.PathFor(id); Gate gate;
        List<Gate>? evicted = null;
        lock (Registry)
        {
            if (!Gates.TryGetValue(path, out gate!))
            {
                var cutoff = Environment.TickCount64 - 120_000;
                foreach (var expired in Gates.Where(x => x.Value.Users == 0 && x.Value.LastUse < cutoff).ToArray())
                {
                    if (Gates.Remove(expired.Key)) (evicted ??= []).Add(expired.Value);
                }
                if (Gates.Count >= 96)
                {
                    var idle = Gates.Where(x => x.Value.Users == 0).OrderBy(x => x.Value.LastUse).FirstOrDefault();
                    if (idle.Key != null && Gates.Remove(idle.Key)) (evicted ??= []).Add(idle.Value);
                }
                Gates[path] = gate = new();
            }
            gate.Users++;
        }
        if (evicted != null) foreach (var old in evicted) old.Queue.Dispose();

        try
        {
            await gate.Queue.WaitAsync(token).ConfigureAwait(false);
            try
            {
                Directory.CreateDirectory(this._root);
                await using var lease = await OpenLeaseAsync(path, token).ConfigureAwait(false);
                Sweep(path, gate);
                var current = await LoadAsync(path, token, gate).ConfigureAwait(false);
                var version = current?.Revision ?? 0;
                var result = await change(current).ConfigureAwait(false);
                if (result.Save is { } next)
                {
                    next.Revision = checked(version + 1);
                    await SaveAsync(path, next, token).ConfigureAwait(false);
                    gate.Latest = result.Retain ? next : null; gate.Stamp = FileStamp.At(path);
                }
                else
                {
                    gate.Latest = current; gate.Stamp = current == null ? default : FileStamp.At(path);
                }

                return result.Value;
            }
            catch { gate.Latest = null; throw; }
            finally { gate.Queue.Release(); }
        }
        finally
        {
            lock (Registry) { gate.Users--; gate.LastUse = Environment.TickCount64; }
        }
    }

    private static async Task<WorldChronicle?> LoadAsync(string path, CancellationToken token, Gate? gate = null)
    {
        try
        {
            await using var stream = new FileStream(path, FileMode.Open, FileAccess.Read,
                FileShare.Read | FileShare.Delete, 8192, true);
            if (stream.Length > MaxFile) throw new InvalidDataException("Oversized chronicle.");
            if (gate?.Latest is { } c && gate.Stamp == FileStamp.At(path))
            {
                var header = new byte[96];
                var size = await stream.ReadAtLeastAsync(header.AsMemory(), header.Length, false, token).ConfigureAwait(
                    false);
                if (Revision(header.AsSpan(0,size)) == c.Revision) return c;
                stream.Position = 0;
            }

            return await JsonSerializer.DeserializeAsync<WorldChronicle>(stream,cancellationToken:token).ConfigureAwait(
                false)
                ?? throw new InvalidDataException("Empty chronicle.");
        }
        catch (FileNotFoundException) { return null; }
        catch (DirectoryNotFoundException) { return null; }
    }

    private static long? Revision(ReadOnlySpan<byte> head)
    {
        var r = new Utf8JsonReader(head, isFinalBlock:false, state:default);
        return r.Read() && r.TokenType == JsonTokenType.StartObject && r.Read()
            && r.TokenType == JsonTokenType.PropertyName &&
            r.ValueTextEquals("Revision"u8) && r.Read() && r.TokenType == JsonTokenType.Number && r.TryGetInt64(
                out var n) ? n : null;
    }

    private static async Task<FileStream> OpenLeaseAsync(string path, CancellationToken token)
    {
        // This lock inode must stay stable. Deleting it while another process may have opened it permits two writers.
        for (var i = 0; ; i++)
        {
            token.ThrowIfCancellationRequested();
            try { return new(path+".lock",FileMode.OpenOrCreate,FileAccess.Write,FileShare.None); }
            catch (IOException) when (i < 36)
            { await Task.Delay(Math.Min(120,8+7*i)+Random.Shared.Next(3,20),token).ConfigureAwait(false); }
        }
    }

    private static void Sweep(string path, Gate gate)
    {
        var now = Environment.TickCount64;
        if (gate.Swept != 0 && now-gate.Swept < 600_000) return;
        gate.Swept = now;
        foreach (var p in Directory.EnumerateFiles(Path.GetDirectoryName(path)!,Path.GetFileName(path)+".*.tmp").Take(
            32))
            if (File.GetLastWriteTimeUtc(p) < DateTime.UtcNow.AddHours(-1)) File.Delete(p);
    }

    private static async Task SaveAsync(string path,WorldChronicle next,CancellationToken ct)
    {
        var temp = path+"."+Guid.NewGuid().ToString("N")+".tmp";
        try
        {
            await using (var s = new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.None,8192,true))
            {
                await JsonSerializer.SerializeAsync(s,next,cancellationToken:ct).ConfigureAwait(false);
                if (s.Length > MaxFile) throw new InvalidDataException("Chronicle capacity reached.");
                await s.FlushAsync(ct).ConfigureAwait(false);
                Sync(s);
            }
            ct.ThrowIfCancellationRequested();
            File.Move(temp,path,true);
        }
        finally { File.Delete(temp); }
    }

    // Durable fsync occurs only on a narrative worker.
    private static void Sync(FileStream f) => f.Flush(true);
    private string PathFor(string id) => Path.Combine(this._root,NarrativeText.Digest(id)+".json");
    private sealed class Gate
    {
        internal readonly SemaphoreSlim Queue = new(1);
        internal int Users;
        internal long LastUse,Swept;
        internal FileStamp Stamp;
        internal WorldChronicle? Latest;
    }
    private readonly record struct FileStamp(long Size,long Modified)
    {
        internal static FileStamp At(string p) { var f = new FileInfo(p); return new(f.Length,
            f.LastWriteTimeUtc.Ticks); }
    }
}
